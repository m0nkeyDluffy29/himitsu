/**
 * @file utils.c
 * @brief Utility functions for libhimitsu ESP32 implementation
 * 
 * This file contains various utility functions used throughout the library.
 */

#include <himitsu/himitsu.h>
#include <esp_log.h>
#include <esp_system.h>
#include <string.h>
#include <stdlib.h>

static const char* UTILS_TAG = "HIMITSU_UTILS";

/**
 * @brief Safe string duplication with null check
 */
char* himitsu_strdup_safe(const char* str)
{
    if (!str) {
        return NULL;
    }
    return strdup(str);
}

/**
 * @brief Safe string length with null check
 */
size_t himitsu_strlen_safe(const char* str)
{
    if (!str) {
        return 0;
    }
    return strlen(str);
}

/**
 * @brief Check if a string is null or empty
 */
bool himitsu_string_is_empty(const char* str)
{
    return (str == NULL || strlen(str) == 0);
}

/**
 * @brief Log memory usage statistics
 */
void himitsu_log_memory_stats(void)
{
    ESP_LOGI(UTILS_TAG, "Free heap: %u bytes", esp_get_free_heap_size());
    ESP_LOGI(UTILS_TAG, "Minimum free heap: %u bytes", esp_get_minimum_free_heap_size());
}
