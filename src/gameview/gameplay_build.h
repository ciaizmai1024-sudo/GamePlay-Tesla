#pragma once
#include <cstddef>
#include <cstring>
#include <link.h>

namespace gameplay {

// Verify loaded host library GNU Build IDs before allocating any host UI object.
#if !defined(GPT_QTCAR_GUI_BUILD_ID) || \
    !defined(GPT_QTCAR_FRAMEWORK_BUILD_ID) || \
    !defined(GPT_QTCAR_QTCORE_BUILD_ID)
#error "Missing GPT_QTCAR_*_BUILD_ID (see cmake/gameview/qtcar.buildids)"
#endif

constexpr char kGuiBuildId[] = GPT_QTCAR_GUI_BUILD_ID;
constexpr char kFrameworkBuildId[] = GPT_QTCAR_FRAMEWORK_BUILD_ID;
constexpr char kQtCoreBuildId[] = GPT_QTCAR_QTCORE_BUILD_ID;
constexpr std::size_t kBuildIdBytes = 20;

static_assert(sizeof(kGuiBuildId) == kBuildIdBytes * 2 + 1, "Invalid GUI Build ID length");
static_assert(sizeof(kFrameworkBuildId) == kBuildIdBytes * 2 + 1, "Invalid framework Build ID length");
static_assert(sizeof(kQtCoreBuildId) == kBuildIdBytes * 2 + 1, "Invalid QtCore Build ID length");

inline bool matches_build_id(const unsigned char *id, std::size_t len, const char *expected) {
    if (len != kBuildIdBytes) return false;
    static constexpr char kHex[] = "0123456789abcdef";
    for (std::size_t i = 0; i < len; ++i) {
        if (kHex[id[i] >> 4] != expected[i * 2] ||
            kHex[id[i] & 0x0f] != expected[i * 2 + 1]) {
            return false;
        }
    }
    return true;
}

struct HostLibraries {
    bool framework = false;
    bool qtcore = false;
    ElfW(Addr) gui = 0;
};

inline int check_host_build(dl_phdr_info *lib, std::size_t, void *arg) {
    auto &found = *static_cast<HostLibraries *>(arg);
    for (int i = 0; i < lib->dlpi_phnum; ++i) {
        const auto &ph = lib->dlpi_phdr[i];
        if (ph.p_type != PT_NOTE) continue;
        auto p = reinterpret_cast<const unsigned char *>(lib->dlpi_addr + ph.p_vaddr);
        auto end = p + ph.p_filesz;
        while (static_cast<std::size_t>(end - p) >= sizeof(Elf64_Nhdr)) {
            Elf64_Nhdr note;
            std::memcpy(&note, p, sizeof(note));
            p += sizeof(note);
            std::size_t name_sz = (static_cast<std::size_t>(note.n_namesz) + 3) & ~std::size_t(3);
            std::size_t desc_sz = (static_cast<std::size_t>(note.n_descsz) + 3) & ~std::size_t(3);
            if (name_sz + desc_sz > static_cast<std::size_t>(end - p)) break;
            if (note.n_type == NT_GNU_BUILD_ID && note.n_namesz == 4 &&
                std::memcmp(p, "GNU", 4) == 0) {
                const unsigned char *id = p + name_sz;
                if (matches_build_id(id, note.n_descsz, kGuiBuildId)) found.gui = lib->dlpi_addr;
                found.framework |= matches_build_id(id, note.n_descsz, kFrameworkBuildId);
                found.qtcore |= matches_build_id(id, note.n_descsz, kQtCoreBuildId);
            }
            p += name_sz + desc_sz;
        }
    }
    return (found.gui && found.framework && found.qtcore) ? 1 : 0;
}

} // namespace gameplay
