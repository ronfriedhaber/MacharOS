#include "pci.h"
#include "dbg.h"
#include <stdint.h>

// AI ASSITED

static void pci_select(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset)
{
    uint32_t address = 0x80000000u
                     | ((uint32_t)bus << 16)
                     | ((uint32_t)device << 11)
                     | ((uint32_t)function << 8)
                     | (offset & 0xfcu);
    __asm__ volatile ("outl %0, %1" : : "a"(address), "d"((uint16_t)0xcf8));
}

static uint32_t read_config(PciAddress address, uint8_t offset)
{
    uint32_t value;
    pci_select(address.bus, address.device, address.function, offset);
    __asm__ volatile ("inl %1, %0" : "=a"(value) : "d"((uint16_t)0xcfc));
    return value;
}

void pci_enable_memory(PciAddress address, bool dma)
{
    uint16_t command = read_config(address, 4);
    command |= 1 << 1; // Enable MMIO.
    if (dma) {
        command |= (1 << 2) | (1 << 10); // Enable bus mastering and disable INTx.
    }
    pci_select(address.bus, address.device, address.function, 4);
    __asm__ volatile ("outw %0, %1" : : "a"(command), "d"((uint16_t)0xcfc));
}

bool pci_next(unsigned *cursor, PciAddress *address, uint32_t *id)
{
    while (*cursor < 256u * 32 * 8) {
        unsigned number = (*cursor)++;
        *address = (PciAddress){
            .bus = number >> 8,
            .device = (number >> 3) & 31,
            .function = number & 7,
        };
        *id = read_config(*address, 0);
        bool present = (*id & 0xffff) != 0xffff;

        // The header's multifunction bit tells us whether functions 1–7 exist.
        if (!address->function && (!present || !(read_config(*address, 0x0c) & 0x800000))) {
            *cursor += 7;
        }
        if (present) {
            return true;
        }
    }
    return false;
}

uint32_t pci_class(PciAddress address)
{
    return read_config(address, 8) >> 8;
}

uint64_t pci_memory_bar0(PciAddress address)
{
    uint32_t low = read_config(address, 0x10);
    switch (low & 7u) {
    case 0: // 32-bit memory BAR.
        return low & ~0xfu;
    case 4: // 64-bit memory BAR.
        return ((uint64_t)read_config(address, 0x14) << 32) | (low & ~0xfu);
    default:
        return 0;
    }
}

static void write_hex(uint16_t value, unsigned width)
{
    static const char digits[] = "0123456789abcdef";
    char text[5];
    text[width] = '\0';

    while (width > 0) {
        text[--width] = digits[value & 0xf];
        value >>= 4;
    }
    dbg_serial_write(text);
}

void pci_print_bus0(void)
{
    for (unsigned device = 0; device < 32; ++device) {
        uint32_t id = read_config((PciAddress){.device = device}, 0);
        uint16_t vendor = id & 0xffff;
        if (vendor == 0xffff) {
            continue;
        }

        dbg_serial_write("00:");
        write_hex(device, 2);
        dbg_serial_write(".0 ");
        write_hex(vendor, 4);
        dbg_serial_write(":");
        write_hex(id >> 16, 4);
        dbg_serial_write("\r\n");
    }
}
