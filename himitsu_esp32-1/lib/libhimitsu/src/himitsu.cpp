/**
 * @file himitsu.c
 * @brief Main libhimitsu implementation for ESP32
 * 
 * This file provides the core library initialization and utility functions.
 * It serves as the main entry point for the libhimitsu library on ESP32.
 */

#include <himitsu/himitsu.h>
#include <esp_log.h>
#include <esp_system.h>

static const char* LIB_TAG = "LIBHIMITSU";
static bool g_library_initialized = false;

/**
 * @brief Initialize the libhimitsu library
 */
himitsu_error_t himitsu_init(void)
{
    if (g_library_initialized) {
        ESP_LOGW(LIB_TAG, "Library already initialized");
        return HIMITSU_SUCCESS;
    }
    
    ESP_LOGI(LIB_TAG, "Initializing libhimitsu v%s", HIMITSU_VERSION_STRING);
    
    // Initialize random number generator if needed
    // ESP32 hardware random is automatically initialized by ESP-IDF
    
    g_library_initialized = true;
    ESP_LOGI(LIB_TAG, "libhimitsu initialized successfully");
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Cleanup the libhimitsu library
 */
void himitsu_cleanup(void)
{
    if (!g_library_initialized) {
        return;
    }
    
    ESP_LOGI(LIB_TAG, "Cleaning up libhimitsu");
    g_library_initialized = false;
    ESP_LOGI(LIB_TAG, "libhimitsu cleanup completed");
}

/**
 * @brief Get the library version string
 */
const char* himitsu_version(void)
{
    return HIMITSU_VERSION_STRING;
}

/**
 * @brief Get a human-readable error string
 */
const char* himitsu_error_string(himitsu_error_t error)
{
    switch (error) {
        case HIMITSU_SUCCESS:
            return "Success";
        case HIMITSU_ERROR_INVALID_PARAMETER:
            return "Invalid parameter";
        case HIMITSU_ERROR_MEMORY_ALLOCATION:
            return "Memory allocation failed";
        case HIMITSU_ERROR_CRYPTO_FAILURE:
            return "Cryptographic operation failed";
        case HIMITSU_ERROR_PROTOCOL_VIOLATION:
            return "Protocol violation";
        case HIMITSU_ERROR_SERIALIZATION_FAILED:
            return "Serialization failed";
        case HIMITSU_ERROR_INVALID_MESSAGE:
            return "Invalid message format";
        case HIMITSU_ERROR_SESSION_NOT_FOUND:
            return "Session not found";
        case HIMITSU_ERROR_HANDSHAKE_FAILED:
            return "Handshake failed";
        case HIMITSU_ERROR_VERIFICATION_FAILED:
            return "Verification failed";
        case HIMITSU_ERROR_BUFFER_TOO_SMALL:
            return "Buffer too small";
        case HIMITSU_ERROR_NOT_IMPLEMENTED:
            return "Not implemented";
        default:
            return "Unknown error";
    }
}

/**
 * @brief Check if the library was compiled with debug information
 */
int himitsu_is_debug_build(void)
{
#ifdef DEBUG
    return 1;
#else
    return 0;
#endif
}
