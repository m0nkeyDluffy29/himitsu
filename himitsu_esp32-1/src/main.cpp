/**
 * @file main.c
 * @brief Himitsu ESP32 Node - Main Application
 * 
 * Implementation of the lightweight ESP32 node     // Create message queue for inter-task communication
    g_node_state.message_queue = xQueueCreate(16, sizeof(char*));
    if (!g_node_state.message_queue) {
        ESP_LOGE(TAG, "Failed to create message queue");
        return ESP_ERR_NO_MEM;
    }
    
    // Create crypto workspace mutex
    g_node_state.crypto_workspace_mutex = xSemaphoreCreateMutex();
    if (!g_node_state.crypto_workspace_mutex) {
        ESP_LOGE(TAG, "Failed to create crypto workspace mutex");
        return ESP_ERR_NO_MEM;
    }
    
    // Initialize string pool with common protocol strings
    strcpy(g_node_state.string_pool.welcome, "welcome");
    strcpy(g_node_state.string_pool.handshake, "handshake");
    strcpy(g_node_state.string_pool.authenticated, "authenticated");
    strcpy(g_node_state.string_pool.error, "error");
    strcpy(g_node_state.string_pool.timeout, "timeout");
    
    ESP_LOGI(TAG, "Synchronization objects and optimizations initialized");
    return ESP_OK;imitsu Protocol.
 * This node provides a portable, low-power gateway to the Himitsu network
 * using raw TCP connections and the libhimitsu core library.
 * 
 * Features:
 * - Wi-Fi Access Point mode for local connectivity
 * - Raw TCP server for client connections
 * - Multi-client support using FreeRTOS tasks  
 * - End-to-end encryption via libhimitsu
 * - Node-synchronized handshake protocol
 * - Automatic epoch key rotation
 * 
 * Architecture follows the technical specification with:
 * 1. Wi-Fi Manager - AP mode initialization
 * 2. TCP Server Task - incoming connection handling
 * 3. Client Handler Tasks - per-client communication
 * 4. Node Manager Task - state management and epoch rotation
 * 
 * @version 2.0
 * @date September 10, 2025
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiServer.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_efuse.h>
#include "esp32_node.h"
#include "web_server.h"

/* Global node state */
himitsu_node_state_t g_node_state = {};  // Initialize with empty braces to avoid field warnings

/**
 * @brief Generate a unique node ID based on ESP32 MAC address
 */
static void generate_node_id(void)
{
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    
    snprintf(g_node_state.node_id, sizeof(g_node_state.node_id), 
             "esp32_%02x%02x%02x", mac[3], mac[4], mac[5]);
             
    ESP_LOGI(TAG, "Generated Node ID: %s", g_node_state.node_id);
}

/**
 * @brief Initialize NVS (Non-Volatile Storage) using Arduino Preferences
 */
static esp_err_t nvs_init(void)
{
    // Arduino Preferences are automatically initialized
    // No explicit initialization needed
    ESP_LOGI(TAG, "NVS (Preferences) ready");
    return ESP_OK;
}

/**
 * @brief Initialize networking stack (Arduino WiFi handles this automatically)
 */
static esp_err_t network_init(void)
{
    // Arduino WiFi library handles network stack initialization
    ESP_LOGI(TAG, "Network stack ready (Arduino WiFi)");
    return ESP_OK;
}

/**
 * @brief Initialize the Himitsu protocol library
 */
static esp_err_t himitsu_lib_init(void)
{
    himitsu_error_t result = himitsu_init();
    if (result != HIMITSU_SUCCESS) {
        ESP_LOGE(TAG, "Failed to initialize libhimitsu: %s", himitsu_error_string(result));
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "libhimitsu initialized (version: %s)", himitsu_version());
    return ESP_OK;
}

/**
 * @brief Print system information
 */
static void print_system_info(void)
{
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);
    
    ESP_LOGI(TAG, "=== Himitsu ESP32 Node Starting ===");
    ESP_LOGI(TAG, "ESP32 chip with %d CPU cores, WiFi%s%s",
             chip_info.cores,
             (chip_info.features & CHIP_FEATURE_BT) ? "/BT" : "",
             (chip_info.features & CHIP_FEATURE_BLE) ? "/BLE" : "");
    ESP_LOGI(TAG, "Silicon revision %d", chip_info.revision);
    ESP_LOGI(TAG, "Free heap: %lu bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "libhimitsu version: %s", himitsu_version());
}

/**
 * @brief Create FreeRTOS synchronization objects
 */
static esp_err_t create_sync_objects(void)
{
    // Create clients mutex
    g_node_state.clients_mutex = xSemaphoreCreateMutex();
    if (!g_node_state.clients_mutex) {
        ESP_LOGE(TAG, "Failed to create clients mutex");
        return ESP_ERR_NO_MEM;
    }
    
    // Create message queue for inter-task communication
    g_node_state.message_queue = xQueueCreate(16, sizeof(char*));
    if (!g_node_state.message_queue) {
        ESP_LOGE(TAG, "Failed to create message queue");
        return ESP_ERR_NO_MEM;
    }
    
    ESP_LOGI(TAG, "Synchronization objects created");
    return ESP_OK;
}

// Global variables for Arduino loop
TickType_t last_status_print = 0;

/**
 * @brief Arduino setup function - runs once at startup
 */
void setup() 
{
    // Initialize Serial for logging
    Serial.begin(115200);
    while (!Serial && millis() < 5000); // Wait up to 5 seconds for Serial
    
    esp_err_t ret;
    
    /* Print system information */
    print_system_info();
    
    /* Initialize NVS (Preferences) */
    ret = nvs_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NVS initialization failed");
        return;
    }
    
    /* Initialize networking */
    ret = network_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Network initialization failed");
        return;
    }
    
    /* Initialize libhimitsu */
    ret = himitsu_lib_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "libhimitsu initialization failed");
        return;
    }
    
    /* Generate unique node ID */
    generate_node_id();
    
    /* Create synchronization objects */
    ret = create_sync_objects();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create synchronization objects");
        return;
    }
    
    /* Initialize node state */
    ret = node_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Node initialization failed");
        return;
    }
    
    /* Initialize Wi-Fi in AP mode */
    ret = wifi_init_ap();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi AP initialization failed");
        return;
    }
    
    /* Initialize TCP server */
    ret = tcp_server_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "TCP server initialization failed");
        return;
    }
    
    /* Initialize Web server */
    ret = web_server_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Web server initialization failed");
        return;
    }
    
    /* Start the main tasks */
    ESP_LOGI(TAG, "Starting main tasks...");
    
    // Start TCP server task
    if (xTaskCreate(tcp_server_task, "tcp_server", 
                    HIMITSU_TCP_SERVER_STACK_SIZE, NULL, 
                    HIMITSU_TCP_SERVER_PRIORITY, 
                    &g_node_state.tcp_server_task) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create TCP server task");
        return;
    }
    
    // Start node manager task
    if (xTaskCreate(node_manager_task, "node_manager", 
                    HIMITSU_NODE_MANAGER_STACK_SIZE, NULL, 
                    HIMITSU_NODE_MANAGER_PRIORITY, 
                    &g_node_state.node_manager_task) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create node manager task");
        return;
    }
    
    // Start batch flush task for network optimization
    TaskHandle_t batch_flush_task_handle;
    if (xTaskCreate(batch_flush_task, "batch_flush", 
                    1024, NULL, 
                    2, // Lower priority
                    &batch_flush_task_handle) != pdPASS) {
        ESP_LOGW(TAG, "Failed to create batch flush task - continuing without batching optimization");
    }
    
    ESP_LOGI(TAG, "=== Himitsu ESP32 Node Started Successfully ===");
    ESP_LOGI(TAG, "Node ID: %s", g_node_state.node_id);
    ESP_LOGI(TAG, "Wi-Fi SSID: %s", HIMITSU_WIFI_SSID);
    ESP_LOGI(TAG, "TCP Port: %d", HIMITSU_TCP_PORT);
    ESP_LOGI(TAG, "Max Clients: %d", HIMITSU_MAX_CLIENTS);
    ESP_LOGI(TAG, "Ready to accept client connections...");
    
    last_status_print = xTaskGetTickCount();
}

/**
 * @brief Arduino loop function - runs continuously 
 */
void loop() 
{
    // Wait 10 seconds
    vTaskDelay(pdMS_TO_TICKS(10000));
    
    // Print status every 60 seconds
    if ((xTaskGetTickCount() - last_status_print) > pdMS_TO_TICKS(60000)) {
        ESP_LOGI(TAG, "Node Status - Free heap: %lu bytes, Uptime: %llu seconds", 
                 esp_get_free_heap_size(), 
                 (esp_timer_get_time() / 1000000ULL));
        last_status_print = xTaskGetTickCount();
    }
}
