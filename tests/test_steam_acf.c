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

    gpt_game_entry_t games[8];
    int n = gpt_scan_steamapps(dir, games, 8);
    if (n != 1 || games[0].appid != 1426210ULL ||
        strcmp(games[0].name, "It Takes Two") != 0 ||
        strcmp(games[0].installdir, "ItTakesTwo") != 0 ||
        games[0].size_bytes != 48318382080ULL) {
        unlink(p1);
        unlink(p2);
        rmdir(dir);
        return 1;
    }

    unlink(p1);
    unlink(p2);
    rmdir(dir);
    printf("test_steam_acf: ALL PASS\n");
    return 0;
}
