// Which update and add-on content the game loader finds for a game (runtime/nsp.c), on the pretend card of menu/tools/make_nsp_card.py
// after menu/preview/nsp_scan_test.cpp has run on it (it writes each game's beside.txt). `make nspscantest` in menu/ runs both.
//   gcc -I../runtime -I. -DNX2_BESIDE_ROOT='"<card>/nx2-flow"' -o nsp_beside_test nsp_beside_test.c && ./nsp_beside_test <card>
#define NX2_NSP_PC
#include "../runtime/nsp.c"

static int failed;
static void check(int ok, const char *what, const char *of) {
    if (!ok) failed++, printf("FAILED: %s: %s\n", of, what);
}
static void game_is(const char *card, const char *name, u64 title, const char *update_name, u32 version, u32 addons) {
    char path[1024], at[1024] = "";
    static Opened o, u;
    snprintf(path, sizeof path, "%s/nx2-flow/games/%s", card, name);
    memset(aocs, 0, sizeof aocs), naocs = 0, nfiles_open = 1;
    check(!file_open(&files[0], path) && !nsp_open(&files[0], &o, 0, 0) && o.title == title, "its own title", name);
    beside_listed(path, title);
    const int found = !find_update(title, at, sizeof at, &u);
    check(found == (update_name != NULL), "an update, or none", name);
    if (found && update_name) check(!strcmp(base_name(at), update_name) && u.version == version, "the newest update", name);
    find_addons(title);
    check(naocs == addons, "its add-on content", name);
}
// An unpacked game: the packages its table has (the game, then its update's folder), and which of them have their files loose
static int loose_dlc;  // (whether the next game's add-on content is loose)
static void folder_is(const char *card, const char *name, u32 packages, u32 addons, int code, int loose0, int loose1) {
    char path[1024];
    u8 *toc = NULL;
    u64 toc_size = 0, size = 0;
    u32 n = 0;
    // (a path with a device in it, as the console's have: one without is taken for the SD card's)
    snprintf(path, sizeof path, "%s/sdmc:", card), mkdir(path, 0777);
    snprintf(path, sizeof path, "%s/sdmc:/../nx2-flow/games/%s", card, name);
    memset(&t, 0, sizeof t), facts_len = 0, nstreams = 1;
    check(!nx2_folder_build(path, &toc, &toc_size, &n, &size), "it is read", name);
    if (!toc) return;
    check(n == packages + addons, "the game, its update and its add-on content", name);
    u32 seen = 0;
    for (u32 k = packages; k < n; k++) {
        const u8 *p = toc + 0x30 + 0x40 * k;
        u64 title;
        u32 romfs;
        memcpy(&title, p, 8), memcpy(&romfs, p + 16, 4);
        const char *loose = nx2_folder_loose(k);
        const u32 number = (u32)(title & 0xFFF);  // (in the order the card lists them: game.c puts them in theirs)
        check(p[24] == 2 && number && number <= addons && !(seen >> number & 1), "add-on content, each number once", name);
        seen |= 1u << (number & 31);
        check((romfs == NONE) == (loose != NULL) && (loose != NULL) == loose_dlc, "its files, loose or in romfs.bin", name);
        check(!loose || is_dir(loose), "its romfs/ is there", name);
    }
    check(nx2_folder_loose(n) == NULL, "no more of them", name);
    for (u32 k = 0; k < packages && k < n; k++) {
        const u8 *p = toc + 0x30 + 0x40 * k;
        u64 title;
        u32 exefs, romfs;
        memcpy(&title, p, 8), memcpy(&exefs, p + 12, 4), memcpy(&romfs, p + 16, 4);
        check(p[24] == k && (title & 0xFFF) == (k ? 0x800u : 0), "its kind and title", name);
        check((exefs != NONE) == (k ? code : 1), "its code", name);
        check((romfs == NONE) == (k ? loose1 != 0 : loose0 != 0), "its romfs.bin, or none", name);
        check((nx2_folder_loose(k) != NULL) == ((k ? loose1 : loose0) == 1), "its romfs/, or none", name);
    }
    // (the loader keeps a game's table for as long as it runs, one game a run: here there is another after it)
    for (u32 k = 1; k < nstreams; k++) free((void *)streams[k]);
    for (u32 k = 0; k < naocs; k++) free(aocs[k].loose);
    free(toc), nstreams = 1;
}
// A collection: the program started is the game's largest, and its update's is of the same number, not the update's largest
static void collection_is(const char *card, u64 title, u64 program) {
    char path[1024];
    static Opened o, u;
    snprintf(path, sizeof path, "%s/nx2-flow/games/Collection/G.nsp", card);
    check(!file_open(&files[0], path) && !nsp_open(&files[0], &o, 0, 0) && o.program.title == program && o.programs == 3, "its largest program", "Collection");
    snprintf(path, sizeof path, "%s/nx2-flow/games/Collection/U.nsp", card);
    check(!file_open(&files[1], path) && !nsp_open(&files[1], &u, title | 0x800, o.program.title) && u.program.title == program, "its update's same program", "Collection");
    check(!nsp_open(&files[1], &u, title | 0x800, title | 7) && u.program.title == (title | 1), "the largest, with none of that number", "Collection");
}
int main(int argc, char **argv) {
    if (argc != 2) return 1;
    char k[1024];
    snprintf(k, sizeof k, "%s/switch/prod.keys", argv[1]);
    if (keys_load(k) || !(scratch = malloc(CHUNK + 64))) return puts("no keys"), 1;
    game_is(argv[1], "Plain/one.nsp", 0x0100000000010000, "a new.nsp", 131072, 2);
    game_is(argv[1], "Folders/Base/game.nsp", 0x0100000000020000, "x.nsp", 65536, 2);  // (in other folders: the menu's word)
    game_is(argv[1], "Whole/All.nsp", 0x0100000000030000, "All.nsp", 65536, 1);
    game_is(argv[1], "Card/dump.xci", 0x0100000000090000, "u.nsp", 65536, 0);
    game_is(argv[1], "Stray/S.nsp", 0x0100000000070000, NULL, 0, 0);
    collection_is(argv[1], 0x01000000001B0000, 0x01000000001B0003);
    folder_is(argv[1], "Loose Game/game", 2, 0, 1, 1, 1);
    folder_is(argv[1], "Image Game/base", 2, 0, 1, 0, 0);
    folder_is(argv[1], "Code Game/Game", 2, 0, 1, 1, 2);  // (2: neither)
    folder_is(argv[1], "Two/One [01000000000F0000]", 1, 0, 1, 1, 0);
    folder_is(argv[1], "Kept Loose [0100000000140000]/base", 2, 2, 1, 1, 1);
    folder_is(argv[1], "Kept Bare [0100000000150000]/base", 2, 0, 1, 1, 2);
    loose_dlc = 1;
    folder_is(argv[1], "LooseById_v1.1.0/base", 2, 2, 1, 1, 1);
    folder_is(argv[1], "Loose By Number v2.0/base", 2, 2, 1, 1, 1);
    folder_is(argv[1], "Loose ROM/base", 2, 1, 1, 1, 1);
    game_is(argv[1], "Kept NSP [0100000000130000]/base/x.nsp", 0x0100000000130000, "2.nsp", 131072, 2);
    // names: of a file in parts the first alone, from 0 or 1; a folder of parts; none twice
    beside.n = 0, strcpy(beside.dir, "/g");
    static const struct { const char *name; int dir, taken; } names[] = {
        {"G.nsp", 0, 1}, {"g.NSP", 0, 0}, {"U.nsp.001", 0, 1}, {"U.nsp.002", 0, 0}, {"V.nsp.00", 0, 1}, {"V.nsp.02", 0, 0},
        {"P.nsp", 1, 1}, {"Q", 1, 0}, {"x.txt", 0, 0}, {"C.xci", 0, 1}};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        const int had = beside.n;
        beside_one(names[i].name, names[i].dir, NULL);
        check(beside.n - had == names[i].taken, "looked into, or not", names[i].name);
    }
    check(id_in_name("Game [0100ABCD12345000]") == 0x0100ABCD12345000 && id_in_name("0100abcd12345000_x") == 0x0100ABCD12345000 && !id_in_name("Game 100"),
          "a title id in a name", "folder");
    return printf(failed ? "%d failed\n" : "beside: all held\n", failed), failed != 0;
}
