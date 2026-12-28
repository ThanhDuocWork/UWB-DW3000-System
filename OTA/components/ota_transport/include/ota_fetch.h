#pragma once
#if OTA_NO_SWAP
#include <stddef.h>
#include <stdint.h>

uint8_t ota_download(const char *version, const char *url);
uint8_t ota_verify_download(size_t size, const char *version);
#endif
