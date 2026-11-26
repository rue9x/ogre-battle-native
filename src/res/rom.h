// Ogre Battle (USA) ROM validation. Used only by the installer.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define ROM_SIZE 0x180000u          // 1,572,864 bytes, 12 Mbit
#define ROM_TITLE_OFFSET 0x7fc0u    // LoROM header
#define ROM_TITLE "Ogre Battle USA"
#define ROM_CRC32 0xACFDB7B8u

typedef enum {
    ROM_OK,
    ROM_ERR_OPEN,
    ROM_ERR_READ,
    ROM_ERR_NOMEM,
    ROM_ERR_SIZE,
    ROM_ERR_TITLE,
    ROM_ERR_CRC,
} RomStatus;

// Validate a ROM held in buf (n bytes). A 512-byte copier header is removed in place
// (n % 0x8000 == 512). *out_size receives the size after header removal, even on failure.
// On failure, err gets a message.
RomStatus rom_check(uint8_t *buf, size_t n, size_t *out_size, char *err, size_t errlen);
// Read and validate a ROM file. On success *out is malloc'd (free it), *size == ROM_SIZE.
RomStatus rom_load(const char *path, uint8_t **out, size_t *size, char *err, size_t errlen);
