#include "sqlite3.h"
#include "dbg.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

static _Alignas(16) unsigned char heap[4 * 1024 * 1024];
static char line[4096];

static int memory_open(sqlite3_vfs *vfs, sqlite3_filename path,
                       sqlite3_file *file, int flags, int *out_flags)
{
    (void)vfs;
    (void)path;
    (void)flags;
    (void)out_flags;
    file->pMethods = NULL;
    return SQLITE_CANTOPEN;
}

static int memory_full_path(sqlite3_vfs *vfs, const char *path, int length, char *out)
{
    (void)vfs;
    (void)path;
    (void)length;
    (void)out;
    return SQLITE_CANTOPEN;
}

static int memory_sleep(sqlite3_vfs *vfs, int microseconds)
{
    (void)vfs;
    (void)microseconds;
    return 0;
}

static int memory_access(sqlite3_vfs *vfs, const char *path, int flags, int *result)
{
    (void)vfs;
    (void)path;
    (void)flags;
    *result = 0;
    return SQLITE_OK;
}

static int memory_randomness(sqlite3_vfs *vfs, int length, char *output)
{
    (void)vfs;
    uint32_t low, high;
    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    uint64_t state = ((uint64_t)high << 32 | low) | 1;
    // This in-memory demo has no source of cryptographic entropy.
    for (int i = 0; i < length; ++i) {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        output[i] = (char)state;
    }
    return length;
}

static int memory_time(sqlite3_vfs *vfs, double *result)
{
    (void)vfs;
    *result = 0;
    return SQLITE_ERROR; // ZZOS has no wall clock for this target.
}

int sqlite3_os_init(void)
{
    static sqlite3_vfs vfs = {
        .iVersion = 1,
        .szOsFile = sizeof(sqlite3_file),
        .mxPathname = 256,
        .zName = "zzos-memory",
        .xOpen = memory_open,
        .xAccess = memory_access,
        .xFullPathname = memory_full_path,
        .xSleep = memory_sleep,
        .xRandomness = memory_randomness,
        .xCurrentTime = memory_time,
    };
    return sqlite3_vfs_register(&vfs, 1);
}

int sqlite3_os_end(void)
{
    return SQLITE_OK;
}

static unsigned char read_byte(void)
{
    unsigned char status, byte;
    do {
        __asm__ volatile ("inb %1, %0" : "=a"(status) : "d"((uint16_t)0x3fd));
    } while (!(status & 1));
    __asm__ volatile ("inb %1, %0" : "=a"(byte) : "d"((uint16_t)0x3f8));
    return byte;
}

static int print_row(void *context, int columns, char **values, char **names)
{
    (void)context;
    (void)names;
    for (int i = 0; i < columns; ++i) {
        if (i) {
            dbg_serial_write(" | ");
        }
        dbg_serial_write(values[i] ? values[i] : "NULL");
    }
    dbg_serial_write("\r\n");
    return 0;
}

void sqlite_main(void)
{
    sqlite3 *db = NULL;
    if (sqlite3_config(SQLITE_CONFIG_HEAP, heap, (int)sizeof heap, 32) != SQLITE_OK ||
        sqlite3_open(":memory:", &db) != SQLITE_OK) {
        dbg_serial_write("SQLite initialization failed\r\n");
        sqlite3_close(db);
        return;
    }
    dbg_serial_write("ZZOS SQLite :memory:\r\nsql> ");
    size_t length = 0;
    bool overflow = false;
    bool after_cr = false;
    for (;;) {
        unsigned char byte = read_byte();
        if (byte == '\n' && after_cr) {
            after_cr = false;
            continue;
        }
        after_cr = byte == '\r';
        if (byte == '\r' || byte == '\n') {
            dbg_serial_write("\r\n");
            line[length] = '\0';
            if (overflow) {
                dbg_serial_write("line too long\r\n");
            } else if (length && sqlite3_exec(db, line, print_row, NULL, NULL) != SQLITE_OK) {
                dbg_serial_write(sqlite3_errmsg(db));
                dbg_serial_write("\r\n");
            }
            length = 0;
            overflow = false;
            dbg_serial_write("sql> ");
        } else if (overflow) {
            continue;
        } else if (byte == '\b' || byte == 127) {
            if (length) {
                --length;
                dbg_serial_write("\b \b");
            }
        } else if (byte == '\t' || byte >= ' ') {
            if (length == sizeof line - 1) {
                overflow = true;
            } else {
                char echo[] = {(char)byte, '\0'};
                line[length++] = (char)byte;
                dbg_serial_write(echo);
            }
        }
    }
}
