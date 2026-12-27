#pragma once
#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Safe parser for Steam appmanifest_*.acf & libraryfolders.vdf text files (no external deps).
#define GPT_MAX_GAMES 64

typedef struct {
    uint64_t appid;
    char name[128];
    char installdir[128];
    char steamapps_path[256];
    uint64_t size_bytes;
} gpt_game_entry_t;

static inline int gpt_is_safe_installdir(const char *s) {
    if (!s || !s[0] || s[0] == '/' || s[0] == '\\') return 0;
    if (strstr(s, "..") != NULL) return 0;
    if (strchr(s, '/') != NULL || strchr(s, '\\') != NULL) return 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        if (*p < 0x20 || *p == 0x7f) return 0;
    }
    return 1;
}

static inline int gpt_extract_kv(const char *line, char *key, size_t ksz, char *val, size_t vsz) {
    const char *p = line;
    while (*p && isspace((unsigned char)*p)) ++p;
    if (*p != '"') return 0;
    ++p;
    size_t ki = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) ++p;
        if (ki + 1 < ksz) key[ki++] = *p;
        ++p;
    }
    if (*p != '"') return 0;
    key[ki] = '\0';
    ++p;
    while (*p && isspace((unsigned char)*p)) ++p;
    if (*p != '"') return 0;
    ++p;
    size_t vi = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) ++p;
        if (vi + 1 < vsz) val[vi++] = *p;
        ++p;
    }
    if (*p != '"') return 0;
    val[vi] = '\0';
    return 1;
}

static inline int gpt_wine_to_unix_path(const char *in, char *out, size_t sz) {
    if (!in || !out || sz < 2) return 0;
    const char *p = in;
    if ((p[0] == 'Z' || p[0] == 'z') && p[1] == ':' && (p[2] == '\\' || p[2] == '/')) {
        p += 2;
    } else if (p[0] != '/') {
        return 0;
    }
    size_t oi = 0;
    while (*p && oi + 1 < sz) {
        char c = (*p == '\\') ? '/' : *p;
        if (c == '/' && oi > 0 && out[oi - 1] == '/') {
            ++p;
            continue;
        }
        out[oi++] = c;
        ++p;
    }
    while (oi > 1 && out[oi - 1] == '/') --oi;
    out[oi] = '\0';
    return oi > 0;
}

static inline int gpt_parse_acf_file(const char *path, gpt_game_entry_t *out) {
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    memset(out, 0, sizeof(*out));
    char line[512], key[64], val[256];
    while (fgets(line, sizeof(line), fp)) {
        if (!gpt_extract_kv(line, key, sizeof(key), val, sizeof(val))) continue;
        if (strcmp(key, "appid") == 0) {
            char *end = NULL;
            unsigned long long v = strtoull(val, &end, 10);
            if (end && *end == '\0' && v > 0) out->appid = (uint64_t)v;
        } else if (strcmp(key, "name") == 0) {
            snprintf(out->name, sizeof(out->name), "%.127s", val);
        } else if (strcmp(key, "installdir") == 0) {
            snprintf(out->installdir, sizeof(out->installdir), "%.127s", val);
        } else if (strcmp(key, "SizeOnDisk") == 0) {
            char *end = NULL;
            unsigned long long v = strtoull(val, &end, 10);
            if (end && *end == '\0') out->size_bytes = (uint64_t)v;
        }
    }
    fclose(fp);
    if (out->appid == 0 || !gpt_is_safe_installdir(out->installdir)) return 0;
    if (!out->name[0]) snprintf(out->name, sizeof(out->name), "App %llu", (unsigned long long)out->appid);
    return 1;
}

static inline int gpt_scan_single_steamapps(const char *steamapps_dir, gpt_game_entry_t *out,
                                            int count, int max_games) {
    if (strlen(steamapps_dir) >= sizeof(out[0].steamapps_path)) return count;
    DIR *dir = opendir(steamapps_dir);
    if (!dir) return count;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL && count < max_games) {
        if (strncmp(de->d_name, "appmanifest_", 12) != 0) continue;
        size_t len = strlen(de->d_name);
        if (len < 17 || strcmp(de->d_name + len - 4, ".acf") != 0) continue;
        char full[512];
        int n = snprintf(full, sizeof(full), "%s/%s", steamapps_dir, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(full)) continue;
        gpt_game_entry_t entry;
        if (!gpt_parse_acf_file(full, &entry)) continue;
        // Skip internal Steamworks Common Redistributables package.
        if (entry.appid == 228980ULL) continue;
        int dup = 0;
        for (int i = 0; i < count; ++i) {
            if (out[i].appid == entry.appid) { dup = 1; break; }
        }
        if (dup) continue;
        snprintf(entry.steamapps_path, sizeof(entry.steamapps_path), "%s", steamapps_dir);
        out[count++] = entry;
    }
    closedir(dir);
    return count;
}

static inline int gpt_scan_libraries(const char *steamapps_dir, gpt_game_entry_t *out,
                                     int count, int max_games) {
    count = gpt_scan_single_steamapps(steamapps_dir, out, count, max_games);

    // Follow libraryfolders.vdf so games on mounted persistent libraries
    // (e.g. Z:\mnt\steam\itt_exec\SteamLibrary or /mnt/gameplay-games) are listed too.
    char vdf_path[512];
    int vn = snprintf(vdf_path, sizeof(vdf_path), "%s/libraryfolders.vdf", steamapps_dir);
    if (vn > 0 && (size_t)vn < sizeof(vdf_path)) {
        FILE *fp = fopen(vdf_path, "r");
        if (fp) {
            char line[512], key[64], val[256], unix_root[256], sub_steamapps[512];
            while (fgets(line, sizeof(line), fp) && count < max_games) {
                if (!gpt_extract_kv(line, key, sizeof(key), val, sizeof(val))) continue;
                if (strcmp(key, "path") != 0) continue;
                if (!gpt_wine_to_unix_path(val, unix_root, sizeof(unix_root))) continue;
                int sn = snprintf(sub_steamapps, sizeof(sub_steamapps), "%s/steamapps", unix_root);
                if (sn <= 0 || (size_t)sn >= sizeof(sub_steamapps)) continue;
                if (strcmp(sub_steamapps, steamapps_dir) == 0) continue;
                count = gpt_scan_single_steamapps(sub_steamapps, out, count, max_games);
            }
            fclose(fp);
        }
    }
    return count;
}

static inline int gpt_scan_steamapps(const char *steamapps_dir, gpt_game_entry_t *out, int max_games) {
    if (!steamapps_dir || !out || max_games <= 0) return 0;
    return gpt_scan_libraries(steamapps_dir, out, 0, max_games);
}
