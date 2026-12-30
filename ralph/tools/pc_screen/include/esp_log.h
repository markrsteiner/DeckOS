#pragma once
#include <stdarg.h>
#include <stdint.h>
typedef int (*vprintf_like_t)(const char*, va_list);
enum esp_log_level_t { ESP_LOG_NONE, ESP_LOG_ERROR, ESP_LOG_WARN, ESP_LOG_INFO };
inline vprintf_like_t esp_log_set_vprintf(vprintf_like_t) { return nullptr; }
inline void esp_log_level_set(const char*, esp_log_level_t) {}
