/* The disk on the host (the tests): a folder, a file per disk name. */
#include <stdio.h>
#include <string.h>
#include "disk.h"
#include "platform/host/disk_folder.h"

static FILE *writing;
static FILE *reading;
static char status[48] = "00, OK,00,00";
static const char *folder = ".";
static long full_after;

void disk_folder_use(const char *path)
{
    folder = path;
}

void disk_folder_full_after(long bytes)
{
    full_after = bytes;
}

static void path_of(const char *name, char *path)
{
    snprintf(path, 512, "%s/%s", folder, name);
}

int disk_open_write(const char *name, unsigned char type)
{
    char path[512];
    (void)type;
    path_of(name, path);
    writing = fopen(path, "wb");
    if (writing) return 0;
    snprintf(status, sizeof status, "26,WRITE PROTECT ON,00,00");
    return -1;
}

int disk_write(const unsigned char *data, unsigned int length)
{
    if (full_after && ftell(writing) + (long)length > full_after) {
        snprintf(status, sizeof status, "72,DISK FULL,00,00");
        return -1;
    }
    if (fwrite(data, 1, length, writing) != length) return -1;
    return 0;
}

int disk_close_write(void)
{
    int result = fclose(writing);
    writing = 0;
    if (result != 0) return -1;
    return 0;
}

int disk_open_read(const char *name, unsigned char type)
{
    char path[512];
    (void)type;
    path_of(name, path);
    reading = fopen(path, "rb");
    if (!reading) {
        snprintf(status, sizeof status, "62,FILE NOT FOUND,00,00");
        return -1;
    }
    snprintf(status, sizeof status, "00, OK,00,00");
    return 0;
}

int disk_read(unsigned char *buffer, unsigned int max)
{
    return (int)fread(buffer, 1, max, reading);
}

void disk_close_read(void)
{
    fclose(reading);
    reading = 0;
}

int disk_scratch(const char *name)
{
    char path[512];
    path_of(name, path);
    remove(path);
    return 0;
}

int disk_rename(const char *from, const char *to)
{
    char a[512], b[512];
    path_of(from, a);
    path_of(to, b);
    if (rename(a, b) != 0) return -1;
    return 0;
}

const char *disk_status(void) { return status; }

void disk_use(unsigned char device) { (void)device; }

void disk_finish(void) {}

int disk_cd(const char *dir) { (void)dir; return 0; }
