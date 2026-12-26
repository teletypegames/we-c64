/* The store against an HTTP server in the process (support/net_fake.c) and
 * a folder for a disk (platform/host/disk_folder.c), both under $TEST_ROOT:
 * server/ is served, disk/ is the disk. Every scenario writes the directory
 * it needs into server/C64 first. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "config.h"
#include "crc32.h"
#include "disk.h"
#include "http.h"
#include "directory.h"
#include "store.h"
#include "platform/host/disk_folder.h"
#include "support/net_fake.h"

#define PORT 80

static char server_root[256];
static char disk_root[256];

static int failures;
static Store store;

#define CHECK(cond, what) do { if (cond) printf("  ok    %s\n", what); else { printf("  FAIL  %s\n", what); ++failures; } } while (0)

static void path_in(const char *root, const char *name, char *path)
{
    snprintf(path, 512, "%s/%s", root, name);
}

static void write_file(const char *root, const char *name, const char *data, size_t length)
{
    char path[512];
    FILE *f;
    path_in(root, name, path);
    f = fopen(path, "wb");
    fwrite(data, 1, length, f);
    fclose(f);
}

static long file_size(const char *root, const char *name)
{
    char path[512];
    struct stat st;
    path_in(root, name, path);
    if (stat(path, &st) != 0) return -1;
    return (long)st.st_size;
}

static int file_equals(const char *root, const char *name, const char *data, size_t length)
{
    char path[512], buffer[4096];
    FILE *f;
    size_t n;
    path_in(root, name, path);
    f = fopen(path, "rb");
    if (!f) return 0;
    n = fread(buffer, 1, sizeof buffer, f);
    fclose(f);
    return n == length && memcmp(buffer, data, length) == 0;
}

static unsigned long crc_of(const char *data, size_t length)
{
    return (unsigned long)CRC32_FINISH(crc32_update(CRC32_START, (const unsigned char *)data, (unsigned int)length));
}

static char index_text[4096];

static void directory_begin(void)
{
    strcpy(index_text, "#SHELF 1 file|version|size|crc32|title|author|description\n");
}

static void directory_add(const char *file, const char *version, const char *data, size_t length, const char *title)
{
    char line[512], name[64];
    snprintf(line, sizeof line, "%s|%s|%zu|%08lx|%s|Teletype Games|A test title called %s.\n",
             file, version, length, crc_of(data, length), title, title);
    strcat(index_text, line);
    snprintf(name, sizeof name, "C64/%s", file);
    write_file(server_root, name, data, length);
}

static void directory_publish(void)
{
    write_file(server_root, "C64/INDEX.TXT", index_text, strlen(index_text));
}

static int remote_index(const char *file)
{
    return directory_find(&store.remote, file);
}

static const char game1[] = "\x01\x08game one, version one";
static const char game1b[] = "\x01\x08game one, version two, longer";
static const char game2[] = "\x01\x08game two";

static void test_config(void)
{
    Config config;
    printf("config\n");
    config_defaults(&config);
    CHECK(strcmp(config.host, "archive.teletypegames.org") == 0 && config.port == 80 && strcmp(config.path, "/C64") == 0,
          "defaults: archive.teletypegames.org:80/C64");
    {
        const char *text = "host=Example.ORG\r\nPORT=8080\rdrive=9\nDIR=GAMES\nNET=IP65\nbogus\n";
        config_feed(&config, (const unsigned char *)text, (unsigned int)strlen(text));
    }
    CHECK(strcmp(config.host, "example.org") == 0 && config.port == 8080 && config.drive == 9, "keys in any case, CR or LF");
    CHECK(strcmp(config.dir, "GAMES") == 0 && strcmp(config.net, "ip65") == 0, "DIR as typed, NET lower case");
}

static void test_directory_lines(void)
{
    DirectoryEntry entry;
    char line[300];
    printf("directory lines\n");
    CHECK(directory_parse_line("ARIADNE.PRG|1.1.0|10561|e6d8fe00|Thread of Ariadne|Teletype Games|Co-op.", &entry) &&
          entry.size == 10561 && entry.crc32 == 0xe6d8fe00UL && strcmp(entry.title, "Thread of Ariadne") == 0,
          "a line of INDEX.TXT");
    CHECK(entry.category[0] == 0 && !entry.preview && strcmp(entry.author, "Teletype Games") == 0,
          "a version 1 line: the author, no category, no preview");
    CHECK(directory_parse_line("TRICKSTER-TI.PRG|1.0.0|6593|c4e6bb9f|Trickster Tiles C64|Teletype Games|Hop.|tool|TRICKSTER-TI.PVW",
                           &entry) && strcmp(entry.description, "Hop.") == 0 && strcmp(entry.category, "tool") == 0 && entry.preview,
          "a version 2 line: the category and the preview");
    CHECK(directory_parse_line("A.PRG|1|1|00000000|x|y|z||", &entry) && entry.category[0] == 0 && !entry.preview,
          "a version 2 line without category and preview");
    CHECK(entry.tags[0] == 0, "a version 2 line has no tags");
    CHECK(directory_parse_line("ARIADNE.PRG|1.1.0|10561|3c0f5d2a|Thread of Ariadne|Teletype Games|Co-op.||ARIADNE.PVW|ORIG AI/H",
                               &entry) && strcmp(entry.tags, "ORIG AI/H") == 0 && entry.preview && entry.category[0] == 0,
          "a version 3 line: the tags");
    CHECK(directory_parse_line("A.PRG|1|1|00000000|x|y|z|game||", &entry) && entry.tags[0] == 0,
          "a version 3 line without tags");
    CHECK(directory_parse_line("A.PRG|1|1|00000000|x|y|z|game||AI|later", &entry) && strcmp(entry.tags, "AI") == 0,
          "a field after the tags is left out");
    CHECK(directory_parse_line("A.PRG|1|1|00000000|x|y|z|game||ADPT AI HAND", &entry) && strcmp(entry.tags, "ADPT AI") == 0,
          "tags that do not fit keep the whole abbreviations only");
    CHECK(directory_parse_line("A.PRG|1|1|00000000|x|y|z|game||ADPT HAND X", &entry) && strncmp(entry.tags, "ADPT HAND", 9) == 0,
          "tags that fill the field exactly are kept");
    CHECK(directory_parse_line("A.PRG|1|1|00000000|x|y|z|game||ABCDEFGHIJK", &entry) && entry.tags[0] == 0,
          "an abbreviation longer than the field is left out");
    CHECK(directory_parse_line("A.PRG|1|1|00000000|A title of more than thirty-two characters|y|z|game|", &entry) &&
          strlen(entry.title) == DIRECTORY_TITLE_MAX, "a long title is cut");
    {
        static Directory dir;
        static const char text[] =
            "#SHELF 3 file|version|size|crc32|title|author|description|category|preview|tags\r\n"
            "ARIADNE.PRG|1.1.0|10561|3c0f5d2a|Thread of Ariadne|Teletype Games|Co-op labyrinth for two.||ARIADNE.PVW|ORIG AI/H\r\n"
            "HEXIUM.PRG|0.2.0|15249|269d1dc4|Hexium|Teletype Games|Hexagons.|game|HEXIUM.PVW";
        directory_clear(&dir);
        directory_feed(&dir, (const unsigned char *)text, 100);
        directory_feed(&dir, (const unsigned char *)text + 100, (unsigned int)strlen(text) - 100);
        directory_finish(&dir);
        CHECK(dir.count == 2 && dir.skipped == 0 && strcmp(dir.entries[0].tags, "ORIG AI/H") == 0 &&
              dir.entries[1].tags[0] == 0 && strcmp(dir.entries[1].category, "game") == 0,
              "a version 3 index streams in, with and without tags");
    }
    CHECK(!directory_parse_line("ariadne.prg|1|1|00000000|x|y|z", &entry), "a lower-case file name is refused");
    CHECK(!directory_parse_line("A.PRG|1|ten|00000000|x|y|z", &entry), "a size that is not a number is refused");
    strcpy(entry.file, "C64-DEMO.PRG");
    strcpy(entry.version, "1.0.0");
    entry.size = 4641;
    entry.crc32 = 0xaf681ffcUL;
    strcpy(entry.title, "Demo");
    strcpy(entry.author, "");
    strcpy(entry.description, "");
    directory_format_line(&entry, line);
    CHECK(strcmp(line, "C64-DEMO.PRG|1.0.0|4641|AF681FFC|Demo||\n") == 0,
          "a local line round-trips");
    entry.crc32 = 0xb759e215UL;
    directory_format_line(&entry, line);
    CHECK(strstr(line, "|B759E215|") != NULL, "a CRC-32 with letters is written in hex capitals");
    CHECK(!directory_parse_line("B.PRG|2.2.0|1|l759l215|||", &entry), "a broken CRC-32 is refused in the directory");
    CHECK(directory_parse_local_line("B.PRG|2.2.0|1|l759l215|||", &entry) && strcmp(entry.version, "2.2.0") == 0,
          "and read in the local index, the name and version kept");
    directory_disk_name("C64-DEMO.PRG", line);
    CHECK(strcmp(line, "C64-DEMO") == 0, "the disk name drops .PRG");
}

static void test_store(void)
{
    int i;
    printf("store\n");
    store_init(&store);
    store.net = &net_fake;
    strcpy(store.config.host, "127.0.0.1");
    store.config.port = PORT;

    directory_begin();
    directory_add("GAMEONE.PRG", "1.0.0", game1, sizeof game1 - 1, "Game One");
    directory_add("GAMETWO.PRG", "2.0.0", game2, sizeof game2 - 1, "Game Two");
    strcat(index_text, "BROKEN LINE\n");
    directory_publish();

    CHECK(store_fetch(&store, 0) == STORE_OK, "the index is fetched");
    CHECK(store.remote.count == 2 && store.remote.skipped == 1, "two titles, the broken line skipped");
    CHECK(store_load_local(&store) == STORE_OK && store.local_count == 0, "nothing installed yet");

    i = remote_index("GAMEONE.PRG");
    CHECK(store_install(&store, (unsigned char)i, 0) == STORE_OK, "install GAMEONE");
    CHECK(file_equals(disk_root, "GAMEONE", game1, sizeof game1 - 1), "GAMEONE on the disk, byte for byte");
    CHECK(file_size(disk_root, "GAMEONE.TMP") < 0, "no GAMEONE.TMP left");
    CHECK(store_state(&store, "GAMEONE.PRG", "1.0.0") == STATE_INSTALLED, "installed");

    store_init(&store);
    store.net = &net_fake;
    strcpy(store.config.host, "127.0.0.1");
    store.config.port = PORT;
    CHECK(store_load_local(&store) == STORE_OK && store.local_count == 1 && strcmp(store.local[0].version, "1.0.0") == 0,
          "WE64.IDX remembers it");

    directory_begin();
    directory_add("GAMEONE.PRG", "1.1.0", game1b, sizeof game1b - 1, "Game One");
    directory_add("GAMETWO.PRG", "2.0.0", game2, sizeof game2 - 1, "Game Two");
    directory_publish();
    store_fetch(&store, 0);
    CHECK(store_state(&store, "GAMEONE.PRG", "1.1.0") == STATE_UPDATE, "a new version is an update");
    CHECK(store_install(&store, (unsigned char)remote_index("GAMEONE.PRG"), 0) == STORE_OK &&
          file_equals(disk_root, "GAMEONE", game1b, sizeof game1b - 1), "the update replaces it");

    directory_begin();
    directory_add("GAMEONE.PRG", "1.2.0", game1b, sizeof game1b - 1, "Game One");
    directory_publish();
    write_file(server_root, "C64/GAMEONE.PRG", game1, sizeof game1 - 1);
    store_fetch(&store, 0);
    CHECK(store_install(&store, (unsigned char)remote_index("GAMEONE.PRG"), 0) == STORE_ERR_CHECK,
          "a file that does not match its line is refused");
    CHECK(file_equals(disk_root, "GAMEONE", game1b, sizeof game1b - 1) && file_size(disk_root, "GAMEONE.TMP") < 0,
          "and the installed version stays, no TMP left");
    CHECK(store_state(&store, "GAMEONE.PRG", "1.2.0") == STATE_UPDATE, "still offered as an update");

    directory_begin();
    directory_add("GAMEONE.PRG", "1.1.0", game1b, sizeof game1b - 1, "Game One");
    strcat(index_text, "MISSING.PRG|1.0.0|10|00000000|Missing|x|y\n");
    directory_publish();
    store_fetch(&store, 0);
    CHECK(store_install(&store, (unsigned char)remote_index("MISSING.PRG"), 0) == STORE_ERR_NETWORK &&
          file_size(disk_root, "MISSING") < 0 && file_size(disk_root, "MISSING.TMP") < 0,
          "a 404 installs nothing");

    disk_folder_full_after(4);
    directory_begin();
    directory_add("GAMETWO.PRG", "2.0.0", game2, sizeof game2 - 1, "Game Two");
    directory_publish();
    store_fetch(&store, 0);
    CHECK(store_install(&store, (unsigned char)remote_index("GAMETWO.PRG"), 0) == STORE_ERR_DISK &&
          file_size(disk_root, "GAMETWO") < 0 && strstr(store.message, "DISK FULL") != 0,
          "a full disk installs nothing and says so");
    disk_folder_full_after(0);

    CHECK(store_state(&store, "GAMEONE.PRG", 0) == STATE_LOCAL_ONLY, "a title gone from the server is local only");
    CHECK(store_remove(&store, "GAMEONE.PRG") == STORE_OK && file_size(disk_root, "GAMEONE") < 0 &&
          store_local_find(&store, "GAMEONE.PRG") < 0, "remove takes the file and the line");
    store_load_local(&store);
    CHECK(store.local_count == 0, "and WE64.IDX agrees");

    strcpy(store.local[0].file, "WARP64U.PRG");
    strcpy(store.local[0].version, "1.0.2");
    store.local_count = 1;
    CHECK(store_rename_local(&store, "WARP64U.PRG", "WE64.PRG") == STORE_OK &&
          store_local_find(&store, "WE64.PRG") == 0 && store_local_find(&store, "WARP64U.PRG") < 0,
          "the old program's line takes the new name");
    store_load_local(&store);
    CHECK(store.local_count == 1 && strcmp(store.local[0].file, "WE64.PRG") == 0, "and WE64.IDX keeps it");
    CHECK(store_rename_local(&store, "MISSING.PRG", "OTHER.PRG") == STORE_OK && store.local_count == 1,
          "a title not in the list changes nothing");
    strcpy(store.local[1].file, "WARP64U.PRG");
    strcpy(store.local[1].version, "1.0.2");
    store.local_count = 2;
    CHECK(store_rename_local(&store, "WARP64U.PRG", "WE64.PRG") == STORE_OK && store.local_count == 1 &&
          store_local_find(&store, "WE64.PRG") == 0, "beside a WE64.PRG line the old line goes");

    store.config.port = 1;
    CHECK(store_fetch(&store, 0) == STORE_ERR_NETWORK && strstr(store.message, "refused") != 0,
          "no server: the index says why");
}

static int nolength_sink(const unsigned char *data, unsigned int length, void *context)
{
    *(unsigned int *)context += length;
    (void)data;
    return 0;
}

typedef struct {
    char data[64];
    unsigned int length;
} Collected;

static int collect_sink(const unsigned char *data, unsigned int length, void *context)
{
    Collected *collected = (Collected *)context;
    if (collected->length + length > sizeof collected->data) return 1;
    memcpy(collected->data + collected->length, data, length);
    collected->length += length;
    return 0;
}

static void test_preview(void)
{
    static const char picture[] = "\x01\x00\x06pixels";
    Collected collected;
    printf("preview\n");
    store_init(&store);
    store.net = &net_fake;
    strcpy(store.config.host, "127.0.0.1");
    store.config.port = PORT;
    directory_begin();
    directory_add("GAMEONE.PRG", "1.0.0", game1, sizeof game1 - 1, "Game One");
    directory_add("GAMETWO.PRG", "2.0.0", game2, sizeof game2 - 1, "Game Two");
    directory_publish();
    write_file(server_root, "C64/GAMEONE.PVW", picture, sizeof picture - 1);
    store_fetch(&store, 0);
    memset(&collected, 0, sizeof collected);
    CHECK(store_preview(&store, (unsigned char)remote_index("GAMEONE.PRG"), collect_sink, &collected, 0) == STORE_OK &&
          collected.length == sizeof picture - 1 && memcmp(collected.data, picture, collected.length) == 0,
          "NAME.PVW beside NAME.PRG is fetched");
    memset(&collected, 0, sizeof collected);
    CHECK(store_preview(&store, (unsigned char)remote_index("GAMETWO.PRG"), collect_sink, &collected, 0) == STORE_ERR_NETWORK,
          "a missing preview is an error");
}

static void test_http(void)
{
    HttpResult result;
    unsigned int got = 0;
    printf("http\n");
    CHECK(http_get(&net_fake, "127.0.0.1", PORT, "/C64/NOLENGTH.PRG",
                   nolength_sink, &got, 0, &result) == HTTP_OK && got == 10 && result.length == 10,
          "a body without Content-Length ends with the connection");
    got = 0;
    CHECK(http_get(&net_fake, "127.0.0.1", PORT, "/C64/LEADING.PRG",
                   nolength_sink, &got, 0, &result) == HTTP_OK && got == 4 && result.status == 200,
          "an empty line before the status line is skipped");
    got = 0;
    CHECK(http_get(&net_fake, "127.0.0.1", PORT, "/C64/TRAILING.PRG",
                   nolength_sink, &got, 0, &result) == HTTP_OK && got == 4,
          "bytes past Content-Length are dropped");
    CHECK(http_get(&net_fake, "127.0.0.1", PORT, "/C64/NOPE.PRG",
                   nolength_sink, &got, 0, &result) == HTTP_ERR_STATUS && result.status == 404,
          "a 404 is a status error");
}

static int make_folders(void)
{
    char path[300];
    const char *root = getenv("TEST_ROOT");
    if (!root) {
        printf("TEST_ROOT is not set\n");
        return 0;
    }
    snprintf(server_root, sizeof server_root, "%s/server", root);
    snprintf(disk_root, sizeof disk_root, "%s/disk", root);
    snprintf(path, sizeof path, "%s/C64", server_root);
    if (mkdir(server_root, 0755) || mkdir(path, 0755) || mkdir(disk_root, 0755)) {
        printf("cannot make the folders in %s\n", root);
        return 0;
    }
    net_fake_serve(server_root);
    disk_folder_use(disk_root);
    return 1;
}

int main(void)
{
    if (!make_folders()) return 2;
    crc32_init();
    test_config();
    test_directory_lines();
    test_store();
    test_preview();
    test_http();
    if (failures) {
        printf("%d FAILED\n", failures);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
