#pragma once

#include <stddef.h>
#include <stdint.h>

struct OtaManifest {
    char image_url[513];
    size_t size;
    uint8_t sha256[32];
};

// length excludes any terminator. Only success (0) changes out.
uint8_t parse_manifest(const char *data, size_t length, const char *target, OtaManifest &out);
