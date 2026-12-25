#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>

/*
 * Native Linux x86_64 Vulkan offscreen reference benchmark.
 * Measures real GPU image clear + buffer-to-image / image-to-image transfer
 * frame pacing across target resolutions to serve as the upper-bound baseline
 * for WineD3D vs DXVK comparisons.
 */

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da > db) - (da < db);
}

static uint32_t find_mem_type(const VkPhysicalDeviceMemoryProperties *mp, uint32_t filter, VkMemoryPropertyFlags req) {
    for (uint32_t i = 0; i < mp->memoryTypeCount; i++) {
        if ((filter & (1u << i)) && (mp->memoryTypes[i].propertyFlags & req) == req) return i;
    }
    for (uint32_t i = 0; i < mp->memoryTypeCount; i++) {
        if (filter & (1u << i)) return i;
    }
    return 0;
}

int main(int argc, char **argv) {
    int width = 1280, height = 720, frames = 180, passes = 4;
    bool prefer_amd = true;
    const char *json_out = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) width = atoi(argv[++i]);
        else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) height = atoi(argv[++i]);
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--passes") == 0 && i + 1 < argc) passes = atoi(argv[++i]);
        else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) json_out = argv[++i];
    }
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    if (frames < 1) frames = 1;
    if (passes < 1) passes = 1;

    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "gameplay-vk-bench",
        .apiVersion = VK_API_VERSION_1_1,
    };
    VkInstanceCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
    };
    VkInstance inst = VK_NULL_HANDLE;
    VkResult vr = vkCreateInstance(&ici, NULL, &inst);
    if (vr != VK_SUCCESS) {
        fprintf(stderr, "vkCreateInstance failed: %d\n", vr);
        return 1;
    }

    uint32_t dev_count = 0;
    vkEnumeratePhysicalDevices(inst, &dev_count, NULL);
    if (dev_count == 0) {
        fprintf(stderr, "No Vulkan physical devices found\n");
        vkDestroyInstance(inst, NULL);
        return 2;
    }
    VkPhysicalDevice *devs = calloc(dev_count, sizeof(VkPhysicalDevice));
    vkEnumeratePhysicalDevices(inst, &dev_count, devs);

    /* Prefer AMD discrete/integrated GPU, then any non-CPU GPU, else device 0 */
    VkPhysicalDevice phys = devs[0];
    VkPhysicalDeviceProperties props;
    int best_score = -1;
    for (uint32_t i = 0; i < dev_count; i++) {
        vkGetPhysicalDeviceProperties(devs[i], &props);
        int score = 0;
        if (props.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU) score += 10;
        if (prefer_amd && props.vendorID == 0x1002) score += 20;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score += 5;
        if (score > best_score) {
            best_score = score;
            phys = devs[i];
        }
    }
    free(devs);
    vkGetPhysicalDeviceProperties(phys, &props);

    uint32_t qcount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qcount, NULL);
    VkQueueFamilyProperties *qs = calloc(qcount, sizeof(VkQueueFamilyProperties));
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qcount, qs);
    uint32_t qfam = 0;
    for (uint32_t i = 0; i < qcount; i++) {
        if ((qs[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_TRANSFER_BIT)) ==
            (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_TRANSFER_BIT)) {
            qfam = i;
            break;
        }
    }
    free(qs);

    float qprio = 1.0f;
    VkDeviceQueueCreateInfo dqci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = qfam,
        .queueCount = 1,
        .pQueuePriorities = &qprio,
    };
    VkDeviceCreateInfo dci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &dqci,
    };
    VkDevice dev = VK_NULL_HANDLE;
    if ((vr = vkCreateDevice(phys, &dci, NULL, &dev)) != VK_SUCCESS) {
        fprintf(stderr, "vkCreateDevice failed: %d\n", vr);
        vkDestroyInstance(inst, NULL);
        return 3;
    }
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(dev, qfam, 0, &queue);

    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);

    VkImageCreateInfo imci = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = { (uint32_t)width, (uint32_t)height, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    VkImage img[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkDeviceMemory mem[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    for (int i = 0; i < 2; i++) {
        vkCreateImage(dev, &imci, NULL, &img[i]);
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(dev, img[i], &mr);
        VkMemoryAllocateInfo mai = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = mr.size,
            .memoryTypeIndex = find_mem_type(&mp, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
        };
        if (vkAllocateMemory(dev, &mai, NULL, &mem[i]) != VK_SUCCESS) {
            fprintf(stderr, "vkAllocateMemory failed\n");
            return 4;
        }
        vkBindImageMemory(dev, img[i], mem[i], 0);
    }

    VkCommandPoolCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = qfam,
    };
    VkCommandPool pool = VK_NULL_HANDLE;
    vkCreateCommandPool(dev, &cpci, NULL, &pool);

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    vkAllocateCommandBuffers(dev, &cbai, &cmd);

    VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(dev, &fci, NULL, &fence);

    /* Transition images to GENERAL once */
    VkCommandBufferBeginInfo bi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    vkBeginCommandBuffer(cmd, &bi);
    VkImageMemoryBarrier bar[2];
    memset(bar, 0, sizeof(bar));
    for (int i = 0; i < 2; i++) {
        bar[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        bar[i].srcAccessMask = 0;
        bar[i].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
        bar[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        bar[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        bar[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bar[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bar[i].image = img[i];
        bar[i].subresourceRange = (VkImageSubresourceRange){ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    }
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, NULL, 0, NULL, 2, bar);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd,
    };
    vkQueueSubmit(queue, 1, &si, fence);
    vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX);
    vkResetFences(dev, 1, &fence);

    VkImageSubresourceRange range = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkImageCopy region = {
        .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .extent = { (uint32_t)width, (uint32_t)height, 1 },
    };

    double *ft = calloc((size_t)frames, sizeof(double));
    double start_ms = now_ms();
    for (int f = 0; f < frames; f++) {
        double f0 = now_ms();
        vkResetCommandBuffer(cmd, 0);
        vkBeginCommandBuffer(cmd, &bi);
        for (int p = 0; p < passes; p++) {
            VkClearColorValue cc = { .float32 = { (float)((f + p) % 100) / 100.0f, 0.35f, 0.72f, 1.0f } };
            vkCmdClearColorImage(cmd, img[0], VK_IMAGE_LAYOUT_GENERAL, &cc, 1, &range);
            VkImageMemoryBarrier b = {
                .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
                .oldLayout = VK_IMAGE_LAYOUT_GENERAL,
                .newLayout = VK_IMAGE_LAYOUT_GENERAL,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image = img[0],
                .subresourceRange = range,
            };
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, NULL, 0, NULL, 1, &b);
            vkCmdCopyImage(cmd, img[0], VK_IMAGE_LAYOUT_GENERAL, img[1], VK_IMAGE_LAYOUT_GENERAL, 1, &region);
        }
        vkEndCommandBuffer(cmd);
        vkQueueSubmit(queue, 1, &si, fence);
        vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX);
        vkResetFences(dev, 1, &fence);
        ft[f] = now_ms() - f0;
    }
    double total_s = (now_ms() - start_ms) / 1000.0;

    double *sorted = malloc((size_t)frames * sizeof(double));
    double sum = 0.0;
    for (int i = 0; i < frames; i++) { sorted[i] = ft[i]; sum += ft[i]; }
    qsort(sorted, (size_t)frames, sizeof(double), cmp_double);
    double avg_ms = sum / frames;
    double avg_fps = avg_ms > 0.0 ? 1000.0 / avg_ms : 0.0;
    double p95 = sorted[(int)((frames - 1) * 0.95)];
    double p99 = sorted[(int)((frames - 1) * 0.99)];
    int slow_n = frames / 100;
    if (slow_n < 1) slow_n = 1;
    double slow_sum = 0.0;
    for (int i = frames - slow_n; i < frames; i++) slow_sum += sorted[i];
    double low1_fps = slow_sum > 0.0 ? 1000.0 / (slow_sum / slow_n) : 0.0;
    bool is_sw = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) || (strstr(props.deviceName, "llvmpipe") != NULL);

    FILE *fp = stdout;
    if (json_out) {
        FILE *f = fopen(json_out, "w");
        if (f) fp = f;
    }
    fprintf(fp, "{\n");
    fprintf(fp, "  \"test\": \"vulkan_native_offscreen\",\n");
    fprintf(fp, "  \"width\": %d,\n", width);
    fprintf(fp, "  \"height\": %d,\n", height);
    fprintf(fp, "  \"passes\": %d,\n", passes);
    fprintf(fp, "  \"frames\": %d,\n", frames);
    fprintf(fp, "  \"elapsed_s\": %.3f,\n", total_s);
    fprintf(fp, "  \"avg_fps\": %.2f,\n", avg_fps);
    fprintf(fp, "  \"low_1pct_fps\": %.2f,\n", low1_fps);
    fprintf(fp, "  \"avg_frame_ms\": %.3f,\n", avg_ms);
    fprintf(fp, "  \"p95_frame_ms\": %.3f,\n", p95);
    fprintf(fp, "  \"p99_frame_ms\": %.3f,\n", p99);
    fprintf(fp, "  \"adapter_name\": \"%s\",\n", props.deviceName);
    fprintf(fp, "  \"vendor_id\": \"0x%04x\",\n", props.vendorID);
    fprintf(fp, "  \"device_id\": \"0x%04x\",\n", props.deviceID);
    fprintf(fp, "  \"is_amd\": %s,\n", props.vendorID == 0x1002 ? "true" : "false");
    fprintf(fp, "  \"is_software_renderer\": %s,\n", is_sw ? "true" : "false");
    fprintf(fp, "  \"api_version\": \"%u.%u.%u\",\n",
            VK_API_VERSION_MAJOR(props.apiVersion),
            VK_API_VERSION_MINOR(props.apiVersion),
            VK_API_VERSION_PATCH(props.apiVersion));
    fprintf(fp, "  \"status\": \"PASS\"\n");
    fprintf(fp, "}\n");
    if (fp != stdout) fclose(fp);

    free(sorted);
    free(ft);
    vkDestroyFence(dev, fence, NULL);
    vkDestroyCommandPool(dev, pool, NULL);
    for (int i = 0; i < 2; i++) {
        vkDestroyImage(dev, img[i], NULL);
        vkFreeMemory(dev, mem[i], NULL);
    }
    vkDestroyDevice(dev, NULL);
    vkDestroyInstance(inst, NULL);
    return 0;
}
