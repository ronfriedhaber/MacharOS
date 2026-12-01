#ifndef ZZOS_ENET_H
#define ZZOS_ENET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool enet_read_mac(uint8_t mac[6]);

#ifdef ZZOS_NETWORK
bool enet_start(uint8_t mac[6]);
bool enet_send(const void *frame, size_t length);
size_t enet_receive(void *frame, size_t capacity);
#endif

#endif
