#pragma once
#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Safe parser for Steam appmanifest_*.acf VDF text files (no external deps).
#define GPT_MAX_GAMES 64

typedef struct {
    uint64_t appid;
    char name[128];
    char installdir[128];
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

static inline int gpt_parse_acf_file(const char *path, gpt_game_entry_t *out) {
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    memset(out, 0, sizeof(*out));
    char line[512], key[64], val[128];
    while (fgets(line, sizeof(line), fp)) {
        if (!gpt_extract_kv(line, key, sizeof(key), val, sizeof(val))) continue;
        if (strcmp(key, "appid") == 0) {
            char *end = NULL;
            unsigned long long v = strtoull(val, &end, 10);
            if (end && *end == '\0' && v > 0) out->appid = (uint64_t)v;
        } else if (strcmp(key, "name") == 0) {
            snprintf(out->name, sizeof(out->name), "%s", val);
        } else if (strcmp(key, "installdir") == 0) {
            snprintf(out->installdir, sizeof(out->installdir), "%s", val);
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

static inline int gpt_scan_steamapps(const char *steamapps_dir, gpt_game_entry_t *out, int max_games) {
    if (!steamapps_dir || !out || max_games <= 0) return 0;
    DIR *dir = opendir(steamapps_dir);
    if (!dir) return 0;
    int count = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL && count < max_games) {
        if (strncmp(de->d_name, "appmanifest_", 12) != 0) continue;
        size_t len = strlen(de->d_name);
        if (len < 17 || strcmp(de->d_name + len - 4, ".acf") != 0) continue;
        char full[512];
        int n = snprintf(full, sizeof(full), "%s/%s", steamapps_dir, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(full)) continue;
        if (gpt_parse_acf_file(full, &out[count])) {
            ++count;
        }
    }
    closedir(dir);
    return count;
}
