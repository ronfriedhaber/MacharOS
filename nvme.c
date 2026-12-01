#include "nvme.h"
#include "mem.h"
#include "pci.h"

// AI ASSISTED

enum {
    PAGE_SIZE = 4096,
    HUGE_PAGE = 0x200000,
    CAP = 0x00,
    CC = 0x14,
    CSTS = 0x1c,
    AQA = 0x24,
    ASQ = 0x28,
    ACQ = 0x30,
    DOORBELLS = 0x1000,
    QUEUE_DEPTH = 4,
    POLL_LIMIT = 10000000,
    ADMIN_IDENTIFY = 6,
    ADMIN_SET_FEATURES = 9,
    ADMIN_CREATE_CQ = 5,
    ADMIN_CREATE_SQ = 1,
    IO_FLUSH = 0,
    IO_WRITE = 1,
    IO_READ = 2,
};

typedef struct {
    uint32_t opcode_cid;
    uint32_t nsid;
    uint64_t reserved;
    uint64_t metadata;
    uint64_t prp1;
    uint64_t prp2;
    uint32_t cdw10;
    uint32_t cdw11;
    uint32_t cdw12;
    uint32_t cdw13;
    uint32_t cdw14;
    uint32_t cdw15;
} Command;

typedef struct {
    uint32_t result;
    uint32_t reserved;
    uint16_t sq_head;
    uint16_t sq_id;
    uint16_t cid;
    uint16_t status;
} Completion;

_Static_assert(sizeof(Command) == 64, "NVMe submission entry size");
_Static_assert(sizeof(Completion) == 16, "NVMe completion entry size");

typedef struct {
    Command *submission;
    volatile Completion *completion;
    unsigned tail;
    unsigned head;
    unsigned phase;
    unsigned id;
} Queue;

// The bootloader identity maps these kernel buffers, so DMA uses their addresses.
_Alignas(PAGE_SIZE) static Command admin_sq[QUEUE_DEPTH];
_Alignas(PAGE_SIZE) static Completion admin_cq[QUEUE_DEPTH];
_Alignas(PAGE_SIZE) static Command io_sq[QUEUE_DEPTH];
_Alignas(PAGE_SIZE) static Completion io_cq[QUEUE_DEPTH];
_Alignas(PAGE_SIZE) static unsigned char dma[PAGE_SIZE];

static Queue admin;
static Queue io;
static volatile unsigned char *regs;
static unsigned doorbell_stride;
static unsigned depth;
static uint32_t namespace_id;
static uint64_t block_count;
static size_t block_size;
static bool online;
static bool attempted;

static uint32_t read_reg(unsigned offset)
{
    return *(volatile uint32_t *)(regs + offset);
}

static void write_reg(unsigned offset, uint32_t value)
{
    *(volatile uint32_t *)(regs + offset) = value;
}

static void write_address(unsigned offset, uint64_t address)
{
    write_reg(offset, (uint32_t)address);
    write_reg(offset + 4, (uint32_t)(address >> 32));
}

static void map_registers(uint64_t physical)
{
    // Use two virtual pages just above the bootloader's identity mapping.
    volatile uint64_t *directory = (volatile uint64_t *)0x3000;
    uint64_t base = physical & ~(uint64_t)(HUGE_PAGE - 1);
    // Present, writable, uncacheable and 2 MiB.
    directory[1] = base | 0x9b;
    directory[2] = (base + HUGE_PAGE) | 0x9b;
    __asm__ volatile ("invlpg (%0)" : : "r"((uintptr_t)HUGE_PAGE) : "memory");
    __asm__ volatile ("invlpg (%0)" : : "r"((uintptr_t)2 * HUGE_PAGE) : "memory");
    regs = (volatile unsigned char *)(HUGE_PAGE + (physical - base));
}

static bool find_controller(void)
{
    unsigned cursor = 0;
    PciAddress address;
    uint32_t id;
    while (pci_next(&cursor, &address, &id)) {
        if (pci_class(address) != 0x010802) {
            continue;
        }
        uint64_t base = pci_memory_bar0(address);
        if (base < HUGE_PAGE || base >= (1ull << 52) - HUGE_PAGE ||
            (base & (PAGE_SIZE - 1))) {
            continue;
        }

        map_registers(base);
        pci_enable_memory(address, true);
        return true;
    }
    return false;
}

static bool wait_ready(bool ready)
{
    for (unsigned i = 0; i < POLL_LIMIT; ++i) {
        uint32_t status = read_reg(CSTS);
        if (ready && (status & 2)) {
            return false;
        }
        if ((bool)(status & 1) == ready) {
            return true;
        }
        __asm__ volatile ("pause");
    }
    return false;
}

static bool submit(Queue *queue, Command command)
{
    unsigned cid = queue->tail;
    command.opcode_cid |= cid << 16;
    queue->submission[cid] = command;
    __asm__ volatile ("sfence" : : : "memory");
    queue->tail = (queue->tail + 1) % depth;
    unsigned doorbell = DOORBELLS + 2 * queue->id * doorbell_stride;
    write_reg(doorbell, queue->tail);

    volatile Completion *completion = &queue->completion[queue->head];
    for (unsigned i = 0; i < POLL_LIMIT; ++i) {
        uint16_t status = completion->status;
        if ((status & 1u) == queue->phase) {
            __asm__ volatile ("lfence" : : : "memory");
            bool matches = completion->cid == cid && completion->sq_id == queue->id;
            if (++queue->head == depth) {
                queue->head = 0;
                queue->phase ^= 1;
            }
            write_reg(doorbell + doorbell_stride, queue->head);
            if (!matches) {
                online = false;
            }
            return matches && (status & 0xffe) == 0;
        }
        if (read_reg(CSTS) & 2) {
            break;
        }
        __asm__ volatile ("pause");
    }
    online = false;
    return false;
}

static bool identify_namespace(void)
{
    uint64_t buffer = (uintptr_t)dma;
    if (!submit(&admin, (Command){.opcode_cid = ADMIN_IDENTIFY, .prp1 = buffer, .cdw10 = 2})) {
        return false;
    }
    memcpy(&namespace_id, dma, sizeof namespace_id);
    if (namespace_id == 0 ||
        !submit(&admin, (Command){.opcode_cid = ADMIN_IDENTIFY, .nsid = namespace_id, .prp1 = buffer})) {
        return false;
    }

    uint8_t format = dma[26];
    unsigned index = (format & 0x0f) | ((format & 0x60) >> 1);
    const unsigned char *lba_format = dma + 128 + 4 * index;
    unsigned shift = lba_format[2];
    if (lba_format[0] || lba_format[1] || shift < 9 || shift > 12) {
        return false;
    }

    memcpy(&block_count, dma, sizeof block_count);
    block_size = 1u << shift;
    return block_count != 0;
}

bool nvme_init(void)
{
    if (attempted) {
        return online;
    }
    attempted = true;
    if (!find_controller()) {
        return false;
    }

    uint32_t cap_low = read_reg(CAP);
    uint32_t cap_high = read_reg(CAP + 4);
    doorbell_stride = 4u << (cap_high & 15);
    depth = (cap_low & 0xffff) + 1;
    if (depth > QUEUE_DEPTH) {
        depth = QUEUE_DEPTH;
    }
    // Require the NVM command set and support for 4 KiB memory pages.
    if (depth < 2 || !(cap_high & (1u << 5)) || (cap_high & (15u << 16))) {
        return false;
    }

    write_reg(CC, read_reg(CC) & ~1u);
    if (!wait_ready(false)) {
        return false;
    }

    admin = (Queue){.submission = admin_sq, .completion = admin_cq, .phase = 1};
    io = (Queue){.submission = io_sq, .completion = io_cq, .phase = 1, .id = 1};
    write_reg(AQA, ((depth - 1) << 16) | (depth - 1));
    write_address(ASQ, (uintptr_t)admin_sq);
    write_address(ACQ, (uintptr_t)admin_cq);
    write_reg(CC, (6u << 16) | (4u << 20) | 1u);
    if (!wait_ready(true) || !identify_namespace()) {
        return false;
    }

    unsigned queue_attributes = ((depth - 1) << 16) | io.id;
    online = submit(&admin, (Command){.opcode_cid = ADMIN_SET_FEATURES, .cdw10 = 7})
          && submit(&admin, (Command){.opcode_cid = ADMIN_CREATE_CQ, .prp1 = (uintptr_t)io_cq,
                                      .cdw10 = queue_attributes, .cdw11 = 1})
          && submit(&admin, (Command){.opcode_cid = ADMIN_CREATE_SQ, .prp1 = (uintptr_t)io_sq,
                                      .cdw10 = queue_attributes, .cdw11 = (io.id << 16) | 1});
    return online;
}

size_t nvme_block_size(void)
{
    return online ? block_size : 0;
}

uint64_t nvme_block_count(void)
{
    return online ? block_count : 0;
}

static bool transfer(unsigned opcode, uint64_t lba)
{
    return submit(&io, (Command){
        .opcode_cid = opcode, .nsid = namespace_id, .prp1 = (uintptr_t)dma,
        .cdw10 = (uint32_t)lba, .cdw11 = (uint32_t)(lba >> 32),
    });
}

bool nvme_read(uint64_t lba, void *buffer, size_t bytes)
{
    if (!online || !buffer || bytes < block_size || lba >= block_count ||
        !transfer(IO_READ, lba)) {
        return false;
    }
    memcpy(buffer, dma, block_size);
    return true;
}

bool nvme_write(uint64_t lba, const void *buffer, size_t bytes)
{
    if (!online || !buffer || bytes < block_size || lba >= block_count) {
        return false;
    }
    memcpy(dma, buffer, block_size);
    return transfer(IO_WRITE, lba);
}

bool nvme_flush(void)
{
    return online && submit(&io, (Command){.opcode_cid = IO_FLUSH, .nsid = namespace_id});
}
