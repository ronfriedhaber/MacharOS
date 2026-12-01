#include "enet.h"
#include "pci.h"

enum {
    INTEL_82540EM = 0x100e8086,
    RAL = 0x5400,
    RAH = 0x5404,
    PAGE_SIZE = 0x200000,
    ENET_WINDOW = 0x600000,
};

static volatile uint32_t *map_registers(uint32_t physical)
{
    unsigned offset = physical % PAGE_SIZE;
    uint32_t page = physical - offset;
    if (page == 0 || offset + RAH + sizeof(uint32_t) > PAGE_SIZE) {
        return 0;
    }

    // boot.asm puts the page directory at 0x3000. Map a device page at 6 MiB.
    volatile uint64_t *directory = (volatile uint64_t *)0x3000;
    // Present, writable, uncacheable, 2 MiB page.
    directory[ENET_WINDOW / PAGE_SIZE] = page | 0x9bu;
    __asm__ volatile ("invlpg (%0)" : : "r"((uintptr_t)ENET_WINDOW) : "memory");
    return (volatile uint32_t *)(uintptr_t)(ENET_WINDOW + offset);
}

static volatile uint32_t *find_adapter(bool dma_enabled)
{
    unsigned cursor = 0;
    PciAddress address;
    uint32_t id;
    while (pci_next(&cursor, &address, &id)) {
        if (id != INTEL_82540EM) {
            continue;
        }

        uint64_t base = pci_memory_bar0(address);
        if (base > UINT32_MAX) {
            continue;
        }
        volatile uint32_t *regs = map_registers((uint32_t)base);
        if (!regs) {
            continue;
        }

        pci_enable_memory(address, dma_enabled);
        return regs;
    }
    return 0;
}

bool enet_read_mac(uint8_t mac[6])
{
    volatile uint32_t *regs = find_adapter(false);
    if (!regs) {
        return false;
    }

    // The MAC occupies four bytes in RAL and two bytes in RAH.
    uint32_t low = regs[RAL / sizeof(uint32_t)];
    uint32_t high = regs[RAH / sizeof(uint32_t)];
    if (!(high & (1u << 31)) || high == UINT32_MAX) {
        return false;
    }
    for (unsigned i = 0; i < 4; ++i) {
        mac[i] = (uint8_t)(low >> (8 * i));
    }
    mac[4] = (uint8_t)high;
    mac[5] = (uint8_t)(high >> 8);
    return true;
}

#ifdef ZZOS_NETWORK
#include "mem.h"

enum {
    RING_SIZE = 8,
    FRAME_SIZE = 2048,
    CTRL = 0x0000,
    IMC = 0x00d8,
    RCTL = 0x0100,
    TCTL = 0x0400,
    TIPG = 0x0410,
    RX_RING = 0x2800,
    TX_RING = 0x3800,
    RING_LENGTH = 8,
    RING_HEAD = 0x10,
    RING_TAIL = 0x18,
    DESC_DONE = 1,
};

typedef struct {
    uint64_t address;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} RxDescriptor;

typedef struct {
    uint64_t address;
    uint16_t length;
    uint8_t checksum_offset;
    uint8_t command;
    uint8_t status;
    uint8_t checksum_start;
    uint16_t special;
} TxDescriptor;

_Static_assert(sizeof(RxDescriptor) == 16, "E1000 RX descriptor size");
_Static_assert(sizeof(TxDescriptor) == 16, "E1000 TX descriptor size");

_Alignas(128) static volatile RxDescriptor rx[RING_SIZE];
_Alignas(128) static volatile TxDescriptor tx[RING_SIZE];
static unsigned char rx_buffers[RING_SIZE][FRAME_SIZE];
static unsigned char tx_buffers[RING_SIZE][FRAME_SIZE];
static volatile uint32_t *nic;
static unsigned rx_next;
static unsigned tx_next;

static void write_reg(unsigned offset, uint32_t value)
{
    nic[offset / 4] = value;
}

static void setup_ring(unsigned offset, uintptr_t address, unsigned tail)
{
    write_reg(offset, (uint32_t)address);
    write_reg(offset + 4, (uint32_t)((uint64_t)address >> 32));
    write_reg(offset + RING_LENGTH, RING_SIZE * 16);
    write_reg(offset + RING_HEAD, 0);
    write_reg(offset + RING_TAIL, tail);
}

bool enet_start(uint8_t mac[6])
{
    if (!enet_read_mac(mac)) {
        return false;
    }
    if (nic) {
        return true;
    }
    nic = find_adapter(true);
    if (!nic) {
        return false;
    }

    write_reg(IMC, UINT32_MAX);
    write_reg(RCTL, 0);
    write_reg(TCTL, 0);
    for (unsigned i = 0; i < RING_SIZE; ++i) {
        // Buffers are in the kernel's identity-mapped RAM.
        rx[i].address = (uintptr_t)rx_buffers[i];
        tx[i].address = (uintptr_t)tx_buffers[i];
        tx[i].status = DESC_DONE;
    }
    __asm__ volatile ("sfence" : : : "memory");
    setup_ring(RX_RING, (uintptr_t)rx, RING_SIZE - 1);
    setup_ring(TX_RING, (uintptr_t)tx, 0);
    write_reg(CTRL, nic[CTRL / 4] | (1 << 6));          // Set link up.
    write_reg(TIPG, 10 | (8 << 10) | (6 << 20));       // Inter-packet gaps.
    write_reg(TCTL, (1 << 1) | (1 << 3) | (15 << 4) | (64 << 12));
    write_reg(RCTL, (1 << 1) | (1 << 15) | (1 << 26)); // RX, broadcast, strip CRC.
    return true;
}

bool enet_send(const void *frame, size_t length)
{
    unsigned slot = tx_next;
    if (!nic || length > FRAME_SIZE || !(tx[slot].status & DESC_DONE)) {
        return false;
    }

    memcpy(tx_buffers[slot], frame, length);
    tx[slot].length = length;
    tx[slot].command = (1 << 0) | (1 << 1) | (1 << 3); // Last, add CRC, report status.
    tx[slot].status = 0;
    __asm__ volatile ("sfence" : : : "memory");
    tx_next = (slot + 1) % RING_SIZE;
    write_reg(TX_RING + RING_TAIL, tx_next);
    return true;
}

size_t enet_receive(void *frame, size_t capacity)
{
    unsigned slot = rx_next;
    if (!nic || !(rx[slot].status & DESC_DONE)) {
        return 0;
    }

    __asm__ volatile ("lfence" : : : "memory");
    size_t length = rx[slot].length;
    if (!(rx[slot].status & 2) || rx[slot].errors || length > capacity ||
        length > FRAME_SIZE) {
        length = 0;
    } else {
        memcpy(frame, rx_buffers[slot], length);
    }

    // Give the consumed buffer back to the controller.
    rx[slot].status = 0;
    __asm__ volatile ("sfence" : : : "memory");
    rx_next = (slot + 1) % RING_SIZE;
    write_reg(RX_RING + RING_TAIL, slot);
    return length;
}
#endif
