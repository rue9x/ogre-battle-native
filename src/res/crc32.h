// CRC-32 (IEEE 802.3, as used by zip/PNG). No dependencies.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Continue a CRC over more data; start with crc = 0.
uint32_t crc32_update(uint32_t crc, const void *data, size_t n);
static inline uint32_t crc32_buf(const void *data, size_t n) { return crc32_update(0, data, n); }
