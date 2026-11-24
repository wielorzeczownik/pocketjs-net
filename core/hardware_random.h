#ifndef HARDWARE_RANDOM_H
#define HARDWARE_RANDOM_H
#include <stddef.h>

const char *hardware_random_source(void);

int hardware_random_read(void *context, unsigned char *out, size_t length);

#endif
