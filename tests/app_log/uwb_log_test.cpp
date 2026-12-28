#include <cstdlib>
#include <iostream>
#include <string>
#include "uwb_log.h"
#include "task_log.h"
#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " #expr "\n"; std::exit(1); } } while (false)

int main() {
    char line[96];
    std::snprintf(line, sizeof(line), TASK_LOG_PREFIX "GET_STATUS state=%d",
                  "I", 868UL, 0, "pi_uart", "pi_status", 0);
    CHECK(std::string(line) == "I (868) [CPU0] pi_uart: [pi_status] GET_STATUS state=0");
    const std::string boundary(23, 'a');
    const std::string overlong = boundary + "b";
    const std::string huge(4096, 'z');
    CHECK(uwb_log_set_tag_flags(boundary.c_str(), 1));
    for (int i = 0; i < 64; ++i) {
        for (const char *tag : {static_cast<const char *>(nullptr), "", overlong.c_str(), huge.c_str()}) {
            CHECK(!uwb_log_set_tag_flags(tag, 2));
            CHECK(!uwb_log_enable_tag_flags(tag, 4));
            CHECK(!uwb_log_disable_tag_flags(tag, 1));
            CHECK(uwb_log_get_tag_flags(tag) == 0);
            CHECK(!uwb_log_is_enabled(UWB_LOG_LEVEL_INFO, tag, 1));
        }
        CHECK(uwb_log_get_tag_flags("missing") == 0);
    }
    CHECK(uwb_log_get_tag_flags(boundary.c_str()) == 1);
    CHECK(uwb_log_enable_tag_flags(boundary.c_str(), 6));
    CHECK(uwb_log_get_tag_flags(boundary.c_str()) == 7);
    CHECK(uwb_log_disable_tag_flags(boundary.c_str(), 2));
    CHECK(uwb_log_get_tag_flags(boundary.c_str()) == 5);
    CHECK(uwb_log_is_enabled(UWB_LOG_LEVEL_INFO, boundary.c_str(), 4));
    CHECK(!uwb_log_is_enabled(UWB_LOG_LEVEL_DEBUG, boundary.c_str(), 2));
    CHECK(!uwb_log_is_enabled(UWB_LOG_LEVEL_WARN, boundary.c_str(), 0));
    CHECK(uwb_log_is_enabled(UWB_LOG_LEVEL_ERROR, nullptr, 0));
    // All 31 remaining slots must survive invalid requests and missing lookups.
    for (int i = 0; i < 31; ++i) {
        const auto tag = "tag" + std::to_string(i);
        CHECK(uwb_log_set_tag_flags(tag.c_str(), static_cast<uint32_t>(i + 1)));
    }
    CHECK(!uwb_log_set_tag_flags("overflow", 1));
    CHECK(!uwb_log_enable_tag_flags("overflow", 1));
    CHECK(!uwb_log_disable_tag_flags("overflow", 1));
    CHECK(uwb_log_set_tag_flags(boundary.c_str(), 8));
    CHECK(uwb_log_get_tag_flags(boundary.c_str()) == 8);
    for (int i = 0; i < 31; ++i) {
        const auto tag = "tag" + std::to_string(i);
        CHECK(uwb_log_get_tag_flags(tag.c_str()) == static_cast<uint32_t>(i + 1));
    }
}
