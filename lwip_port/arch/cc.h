#ifndef ZZOS_LWIP_CC_H
#define ZZOS_LWIP_CC_H

#include <stdint.h>

#define LWIP_NO_CTYPE_H 1
#define LWIP_NO_INTTYPES_H 1
#define LWIP_NO_UNISTD_H 1
#define LWIP_PLATFORM_DIAG(args) ((void)0)
#define LWIP_PLATFORM_ASSERT(message) lwip_panic(message)
#define LWIP_RAND() lwip_random()

_Noreturn void lwip_panic(const char *message);
uint32_t lwip_random(void);

#endif
