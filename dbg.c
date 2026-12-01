#include "dbg.h"

void dbg_serial_write(const char *text)
{
    enum { COM1 = 0x3f8 };
    static int initialized;

    if (!initialized) {
        // Disable UART interrupts, set 115200 baud (8N1), and enable the FIFO.
        static const unsigned char settings[][2] = {
            {1, 0x00}, {3, 0x80}, {0, 0x01}, {1, 0x00}, {3, 0x03}, {2, 0x01},
        };

        for (unsigned i = 0; i < sizeof settings / sizeof settings[0]; ++i) {
            unsigned short port = COM1 + settings[i][0];
            __asm__ volatile ("outb %0, %1" : : "a"(settings[i][1]), "Nd"(port));
        }
        initialized = 1;
    }

    for (; *text; ++text) {
        unsigned char status;
        do {
            __asm__ volatile ("inb %1, %0" : "=a"(status) : "Nd"((unsigned short)(COM1 + 5)));
        } while ((status & 0x20) == 0);

        __asm__ volatile ("outb %0, %1" : : "a"((unsigned char)*text), "Nd"((unsigned short)COM1));
    }
}
