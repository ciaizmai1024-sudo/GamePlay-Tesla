#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../src/launcher/steam_acf.h"

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

static void write_file(const char *path, const char *body) {
    FILE *fp = fopen(path, "w");
    if (!fp) abort();
    fputs(body, fp);
    fclose(fp);
}

int main(void) {
    // Normal display names, path sizing and numeric data accuracy.
    char label[5];
    gpt_copy_display_name(label, sizeof(label), "甲乙");
    CHECK(strcmp(label, "甲") == 0);
    char decoded[5];
    CHECK(gpt_wine_to_unix_path("Z:/abc", decoded, sizeof(decoded)) == 1);
    CHECK(strcmp(decoded, "/abc") == 0);
    CHECK(gpt_wine_to_unix_path("Z:/abcdef", decoded, sizeof(decoded)) == 0);
    uint64_t numeric = 0;
    CHECK(gpt_parse_uint64("48318382080", &numeric) && numeric == 48318382080ULL);
    CHECK(gpt_parse_uint64("0", &numeric) && numeric == 0);
    CHECK(!gpt_parse_uint64("18446744073709551616", &numeric));
    CHECK(!gpt_parse_uint64("unknown", &numeric));
    char key[16], val[5];
    CHECK(!gpt_extract_kv("\"name\" \"abcdef\"", key, sizeof(key), val, sizeof(val)));
    // Safety checks for installdir
    CHECK(gpt_is_safe_installdir("ItTakesTwo") == 1);
    CHECK(gpt_is_safe_installdir("Portal 2") == 1);
    CHECK(gpt_is_safe_installdir("../escape") == 0);
    CHECK(gpt_is_safe_installdir("/etc/passwd") == 0);
    CHECK(gpt_is_safe_installdir("sub/dir") == 0);
    CHECK(gpt_is_safe_installdir("") == 0);

    char tmpl[] = "/tmp/gpt_acf_test_XXXXXX";
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);

    char p1[256], p2[256];
    snprintf(p1, sizeof(p1), "%s/appmanifest_1426210.acf", dir);
    snprintf(p2, sizeof(p2), "%s/appmanifest_999.acf", dir);

    write_file(p1,
        "\"AppState\"\n{\n"
        "  \"appid\" \"1426210\"\n"
        "  \"name\" \"It Takes Two\"\n"
        "  \"installdir\" \"ItTakesTwo\"\n"
        "  \"SizeOnDisk\" \"48318382080\"\n"
        "}\n");
    write_file(p2,
        "\"AppState\"\n{\n"
        "  \"appid\" \"999\"\n"
        "  \"name\" \"Evil\"\n"
        "  \"installdir\" \"../../etc\"\n"
        "  \"SizeOnDisk\" \"123\"\n"
        "}\n");

    char tmpl2[] = "/tmp/gpt_acf_lib2_XXXXXX";
    char *lib2 = mkdtemp(tmpl2);
    CHECK(lib2 != NULL);
    char lib2_sa[256], p_redist[512], p_ext[512], p_vdf[512];
    snprintf(lib2_sa, sizeof(lib2_sa), "%s/steamapps", lib2);
    CHECK(mkdir(lib2_sa, 0755) == 0);
    snprintf(p_redist, sizeof(p_redist), "%s/appmanifest_228980.acf", dir);
    snprintf(p_ext, sizeof(p_ext), "%s/appmanifest_620.acf", lib2_sa);
    snprintf(p_vdf, sizeof(p_vdf), "%s/libraryfolders.vdf", dir);

    write_file(p_redist,
        "\"AppState\"\n{\n"
        "  \"appid\" \"228980\"\n"
        "  \"name\" \"Steamworks Common Redistributables\"\n"
        "  \"installdir\" \"Steamworks Shared\"\n"
        "  \"SizeOnDisk\" \"132143724\"\n"
        "}\n");
    write_file(p_ext,
        "\"AppState\"\n{\n"
        "  \"appid\" \"620\"\n"
        "  \"name\" \"Portal 2\"\n"
        "  \"installdir\" \"Portal 2\"\n"
        "  \"SizeOnDisk\" \"12000000000\"\n"
        "}\n");
    char vdf_body[512];
    snprintf(vdf_body, sizeof(vdf_body),
        "\"libraryfolders\"\n{\n  \"1\"\n  {\n    \"path\" \"Z:%s\"\n  }\n}\n", lib2);
    write_file(p_vdf, vdf_body);

    gpt_game_entry_t games[8];
    int n = gpt_scan_steamapps(dir, games, 8);
    CHECK(n == 2);
    CHECK(strcmp(games[0].name, "It Takes Two") == 0);
    CHECK(strcmp(games[1].name, "Portal 2") == 0);
    CHECK(games[0].size_bytes == 48318382080ULL);
    CHECK(games[1].size_bytes == 12000000000ULL);
    CHECK(gpt_scan_steamapps(dir, games, 1) == 1);
    CHECK(gpt_scan_steamapps(dir, games, 0) == 0);

    unlink(p1);
    unlink(p2);
    unlink(p_redist);
    unlink(p_vdf);
    unlink(p_ext);
    rmdir(lib2_sa);
    rmdir(lib2);
    rmdir(dir);
    printf("test_steam_acf: ALL PASS\n");
    return 0;
}
