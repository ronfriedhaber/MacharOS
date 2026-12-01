#ifndef ZZOS_NVME_H
#define ZZOS_NVME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Initializes the first PCI NVMe controller and its first active namespace.
bool nvme_init(void);
size_t nvme_block_size(void);
uint64_t nvme_block_count(void);

// Each call transfers one block. The buffer must hold at least block_size bytes.
bool nvme_read(uint64_t lba, void *buffer, size_t bytes);
bool nvme_write(uint64_t lba, const void *buffer, size_t bytes);
bool nvme_flush(void);

#endif
