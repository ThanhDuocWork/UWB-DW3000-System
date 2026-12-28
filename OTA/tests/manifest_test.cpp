#include "manifest.h"

#include <cassert>
#include <cstring>
#include <string>
#include <vector>

namespace {
const std::string digest = "aB" + std::string(60, '0') + "F9";

std::string manifest(const std::string &size, const std::string &role = "anchor",
                     const std::string &url = "http://host/fw", const std::string &hash = digest) {
    return R"({"project":"family","role":")" + role + R"(","version":"A.2","image_url":")" +
           url + R"(","sha256":")" + hash + R"(","size":)" + size + "}";
}

void expect_error(const std::string &json, uint8_t expected, const char *target = "A.2") {
    OtaManifest out{"keep", 42, {1}};
    assert(parse_manifest(json.data(), json.size(), target, out) == expected);
    assert(std::strcmp(out.image_url, "keep") == 0 && out.size == 42 && out.sha256[0] == 1);
}
} // namespace

int main() {
    OtaManifest out{};
    const std::string url = "http://" + std::string(505, 'a');
    const auto valid = manifest("1572864", "anchor", url);
    const std::vector<char> raw(valid.begin(), valid.end());
    assert(parse_manifest(raw.data(), raw.size(), "A.2", out) == 0);
    assert(out.size == 1572864 && out.image_url == url);
    assert(out.sha256[0] == 0xab && out.sha256[1] == 0 && out.sha256[31] == 0xf9);
    assert(parse_manifest(nullptr, 1, "A.2", out) == 3);
    assert(parse_manifest(raw.data(), raw.size() - 1, "A.2", out) == 3);
    expect_error(valid, 3, nullptr);
    expect_error("", 3);
    expect_error("[]", 3);
    expect_error("{}", 3);
    expect_error(valid + '\0', 3);
    expect_error(valid + " {}", 3);
    expect_error(manifest("1,\"size\":2"), 3);
    expect_error(manifest("1", "anchor\\u0000tag"), 3);
    expect_error(manifest("1", "anchor", url + "a"), 3);
    expect_error(manifest("1", "anchor", "https://host"), 3);
    expect_error(manifest("1", "anchor", "http://host", digest.substr(1)), 3);
    for (auto size : {"0", "-1", "0.5", "01", "1.", "true", "null", "\"1\""}) {
        expect_error(manifest(size, "tag"), 3, "A.3");
    }
    expect_error(manifest("1572865", "tag", "http://host", std::string(64, 'g')), 3, "A.3");
    expect_error(manifest("1572865", "tag"), 4, "A.3");
    expect_error(manifest("1572865"), 5, "A.3");
    expect_error(manifest("1572865"), 6);
    expect_error(manifest("4294967297"), 6);
}
