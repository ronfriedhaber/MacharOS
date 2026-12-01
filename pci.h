#ifndef ZZOS_PCI_H
#define ZZOS_PCI_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t bus;
    uint8_t device;
    uint8_t function;
} PciAddress;

// Start with cursor = 0 and call again to find each subsequent function.
bool pci_next(unsigned *cursor, PciAddress *address, uint32_t *id);
uint32_t pci_class(PciAddress address);
uint64_t pci_memory_bar0(PciAddress address);
void pci_enable_memory(PciAddress address, bool dma);
void pci_print_bus0(void);

#endif
