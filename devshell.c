#include "devshell.h"
#include "dbg.h"
#include "enet.h"
#include "kvsave.h"
#include "nvme.h"
#include "pci.h"
#ifdef ZZOS_NETWORK
#include "serverd.h"
#endif
#include <stdint.h>

static unsigned char serial_read_byte(void)
{
    unsigned char status;
    unsigned char byte;
    do {
#ifdef ZZOS_NETWORK
        serverd_poll();
#endif
        __asm__ volatile ("inb %1, %0" : "=a"(status) : "d"((uint16_t)0x3fd));
    } while ((status & 1) == 0);
    __asm__ volatile ("inb %1, %0" : "=a"(byte) : "d"((uint16_t)0x3f8));
    return byte;
}

static bool is_space(char ch)
{
    return ch == ' ' || ch == '\t';
}

static char *next_word(char **rest)
{
    char *word = *rest;
    while (is_space(*word)) {
        ++word;
    }

    char *end = word;
    while (*end && !is_space(*end)) {
        ++end;
    }
    if (*end) {
        *end++ = '\0';
    }
    *rest = end;
    return word;
}

static bool word_equals(const char *word, const char *expected)
{
    while (*word && *word == *expected) {
        ++word;
        ++expected;
    }
    return *word == *expected;
}

static void print_mac(void)
{
    uint8_t mac[6];
    if (!enet_read_mac(mac)) {
        dbg_serial_write("net: no supported adapter with a MAC address\r\n");
        return;
    }

    const char hex[] = "0123456789abcdef";
    char text[] = "00:00:00:00:00:00";
    for (unsigned i = 0; i < sizeof mac; ++i) {
        text[3 * i] = hex[mac[i] >> 4];
        text[3 * i + 1] = hex[mac[i] & 15];
    }
    dbg_serial_write(text);
    dbg_serial_write("\r\n");
}

static void run_command(KvStore *store, char *line, size_t line_size)
{
    char *scratch = line;
    char *command = next_word(&line);
    if (!*command) {
        return;
    }

    char *name = next_word(&line);
    if (word_equals(command, "set")) {
        while (is_space(*line)) {
            ++line;
        }
        if (!*name || !*line) {
            dbg_serial_write("usage: set KEY VALUE\r\n");
        } else if (kvstore_set(store, name, line)) {
            dbg_serial_write("ok\r\n");
        } else {
            dbg_serial_write("store full\r\n");
        }
    } else if (word_equals(command, "get")) {
        if (!*name || *next_word(&line)) {
            dbg_serial_write("usage: get KEY\r\n");
            return;
        }
        const char *value = kvstore_get(store, name);
        dbg_serial_write(value ? value : "not found");
        dbg_serial_write("\r\n");
    } else if (word_equals(command, "save")) {
        if (*name) {
            dbg_serial_write("usage: save\r\n");
        } else if (kvstore_save(store, scratch, line_size)) {
            dbg_serial_write("saved\r\n");
        } else {
            dbg_serial_write("save failed\r\n");
        }
    } else if (word_equals(command, "pci")) {
        if (*name) {
            dbg_serial_write("usage: pci\r\n");
        } else {
            pci_print_bus0();
        }
    } else if (word_equals(command, "nvme")) {
        unsigned char block[4096];
        if (*name) {
            dbg_serial_write("usage: nvme\r\n");
        } else if (!nvme_init()) {
            dbg_serial_write("nvme: no supported namespace\r\n");
        } else if (!nvme_read(0, block, sizeof block)) {
            dbg_serial_write("nvme: block 0 read failed\r\n");
        } else {
            dbg_serial_write("nvme: block 0 read ok\r\n");
        }
    } else if (word_equals(command, "net")) {
        if (*name) {
            dbg_serial_write("usage: net\r\n");
        } else {
            print_mac();
        }
    } else {
        dbg_serial_write("commands: set KEY VALUE, get KEY, save, pci, nvme, net\r\n");
    }
}

void devshell_run(KvStore *store, char *line, size_t line_size)
{
    size_t length = 0;
    bool too_long = false;
    bool after_cr = false;

    dbg_serial_write("> ");
    for (;;) {
        unsigned char byte = serial_read_byte();
        if (byte == '\n' && after_cr) {
            after_cr = false;
            continue;
        }
        after_cr = byte == '\r';

        if (byte == '\r' || byte == '\n') {
            dbg_serial_write("\r\n");
            if (too_long) {
                dbg_serial_write("line too long\r\n");
            } else {
                line[length] = '\0';
                run_command(store, line, line_size);
            }
            length = 0;
            too_long = false;
            dbg_serial_write("> ");
        } else if (!too_long && (byte == '\b' || byte == 0x7f)) {
            if (length > 0) {
                --length;
                dbg_serial_write("\b \b");
            }
        } else if (!too_long && (byte == '\t' || (byte >= ' ' && byte != 0x7f))) {
            if (length == line_size - 1) {
                too_long = true;
            } else {
                char echo[] = {byte == '\t' ? ' ' : (char)byte, '\0'};
                line[length++] = echo[0];
                dbg_serial_write(echo);
            }
        }
    }
}
