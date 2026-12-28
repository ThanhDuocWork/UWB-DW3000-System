#pragma once

#define TASK_LOG_PREFIX "%s (%lu) [CPU%d] %s: [%s] "

#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "esp_log_write.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Application tasks only. Keep the original tag for ESP-IDF runtime filtering.
#define TASK_LOG_WRITE(level, letter, tag, fmt, ...) do { \
    if (LOG_LOCAL_LEVEL >= (level)) { \
        esp_log_write(level, tag, TASK_LOG_PREFIX fmt "\n", letter, \
                      static_cast<unsigned long>(esp_log_timestamp()), int(xPortGetCoreID()), \
                      tag, pcTaskGetName(nullptr), ##__VA_ARGS__); \
    } \
} while (0)

#define TASK_LOGI(tag, ...) TASK_LOG_WRITE(ESP_LOG_INFO, "I", tag, __VA_ARGS__)
#define TASK_LOGW(tag, ...) TASK_LOG_WRITE(ESP_LOG_WARN, "W", tag, __VA_ARGS__)
#define TASK_LOGE(tag, ...) TASK_LOG_WRITE(ESP_LOG_ERROR, "E", tag, __VA_ARGS__)
#define TASK_LOGD(tag, ...) TASK_LOG_WRITE(ESP_LOG_DEBUG, "D", tag, __VA_ARGS__)
#endif
