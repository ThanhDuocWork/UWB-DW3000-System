#include "manifest.h"

#include <cmath>
#include <cstring>
#include <memory>

#include "boot_flash_adapter.h"
#include "cJSON.h"

namespace {
constexpr uint8_t manifest_parse = 3;
constexpr uint8_t role_mismatch = 4;
constexpr uint8_t version_mismatch = 5;
constexpr uint8_t size_error = 6;
constexpr size_t secondary_size = boot_swap::kLayout[4].size;

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// cJSON accepts some non-JSON tokens and exposes decoded strings as C strings.
// Bound its recursive descent before it allocates the tree.
bool has_valid_tokens(const char *data, size_t length) {
    constexpr unsigned max_depth = 12;
    unsigned depth = 0;
    bool quoted = false;
    size_t i = 0;
    while (i < length) {
        const char c = data[i++];
        if (c == '"') {
            quoted = !quoted;
        } else if (quoted) {
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') continue;
            if (i == length) return false;
            if (data[i++] != 'u') continue;
            if (length - i < 4 || std::memcmp(data + i, "0000", 4) == 0) return false;
            for (unsigned j = 0; j < 4; ++j) {
                if (hex_digit(data[i++]) < 0) return false;
            }
        } else if (c == '{' || c == '[') {
            if (++depth > max_depth) return false;
        } else if (c == '}' || c == ']') {
            if (!depth) return false;
            --depth;
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            if (c != '-') --i;
            auto digits = [&]() {
                const size_t start = i;
                while (i < length && data[i] >= '0' && data[i] <= '9') ++i;
                return i - start;
            };
            const size_t start = i;
            if (!digits() || (data[start] == '0' && i - start > 1)) return false;
            if (i < length && data[i] == '.') {
                ++i;
                if (!digits()) return false;
            }
            if (i < length && (data[i] == 'E' || data[i] == 'e')) {
                ++i;
                if (i < length && (data[i] == '+' || data[i] == '-')) ++i;
                if (!digits()) return false;
            }
        } else if (static_cast<unsigned char>(c) < 0x20 && !is_space(c)) {
            return false;
        }
    }
    return !quoted && depth == 0;
}

const cJSON *unique_field(const cJSON *root, const char *name) {
    const cJSON *found = nullptr;
    for (auto item = root->child; item; item = item->next) {
        if (std::strcmp(item->string, name) != 0) continue;
        if (found) return nullptr;
        found = item;
    }
    return found;
}
} // namespace

uint8_t parse_manifest(const char *data, size_t length, const char *target, OtaManifest &out) {
    if (!data || !target || !length || length > PTRDIFF_MAX || !has_valid_tokens(data, length))
        return manifest_parse;

    const char *end = nullptr;
    std::unique_ptr<cJSON, decltype(&cJSON_Delete)> root(
        cJSON_ParseWithLengthOpts(data, length, &end, false), cJSON_Delete);
    if (!cJSON_IsObject(root.get())) return manifest_parse;
    while (end < data + length && is_space(*end)) ++end;
    if (end != data + length) return manifest_parse;

    auto string_field = [&](const char *name) {
        return cJSON_GetStringValue(unique_field(root.get(), name));
    };
    const char *role = string_field("role");
    const char *version = string_field("version");
    const char *url = string_field("image_url");
    const char *digest = string_field("sha256");
    const auto *size = unique_field(root.get(), "size");
    if (!string_field("project") || !role || !version || !url || !digest ||
        !cJSON_IsNumber(size) || std::strncmp(url, "http://", 7) != 0 || !url[7] ||
        std::strlen(url) >= sizeof(out.image_url) || std::strlen(digest) != 2 * sizeof(out.sha256))
        return manifest_parse;

    const double bytes = size->valuedouble;
    if (!std::isfinite(bytes) || bytes <= 0 || std::floor(bytes) != bytes) return manifest_parse;
    uint8_t hash[sizeof(out.sha256)];
    for (size_t i = 0; i < sizeof(hash); ++i) {
        const int high = hex_digit(digest[2 * i]);
        const int low = hex_digit(digest[2 * i + 1]);
        if (high < 0 || low < 0) return manifest_parse;
        hash[i] = static_cast<uint8_t>(high * 16 + low);
    }
    if (std::strcmp(role, "anchor") != 0) return role_mismatch;
    if (std::strcmp(version, target) != 0) return version_mismatch;
    if (bytes > secondary_size) return size_error;

    std::memcpy(out.image_url, url, std::strlen(url) + 1);
    out.size = static_cast<size_t>(bytes);
    std::memcpy(out.sha256, hash, sizeof(hash));
    return 0;
}
