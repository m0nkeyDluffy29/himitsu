/**
 * @file node_manager.c
 * @brief Node State Manager for ESP32 Himitsu Node
 * 
 * This module manages the overall state of the Himitsu node including:
 * - Node initialization and key generation
 * - Epoch key rotation for security
 * - System health monitoring
 * - Statistics collection and reporting
 * - Resource management and cleanup
 * 
 * The node manager runs as a dedicated FreeRTOS task that performs
 * periodic maintenance operations to ensure the node remains secure
 * and functional.
 */

#include "esp32_node.h"
#include "web_server.h"
#include <esp_timer.h>
#include <ArduinoJson.h>

static const char* NODE_TAG = "NODE_MANAGER";

/* Constants */
#define EPOCH_ROTATION_INTERVAL_MS  (15 * 60 * 1000)  // 15 minutes
#define HEALTH_CHECK_INTERVAL_MS    (30 * 1000)       // 30 seconds
#define CLIENT_TIMEOUT_MS           (5 * 60 * 1000)   // 5 minutes

/**
 * @brief Initialize node state and generate cryptographic keys
 */
esp_err_t node_init(void)
{
    ESP_LOGI(NODE_TAG, "Initializing Himitsu node...");
    
    // Initialize node state
    g_node_state.server_socket = -1;
    g_node_state.is_running = false;
    
    // Generate node keypair
    himitsu_error_t result = himitsu_generate_keypair(&g_node_state.node_public_key, 
                                                     &g_node_state.node_private_key);
    if (result != HIMITSU_SUCCESS) {
        ESP_LOGE(NODE_TAG, "Failed to generate node keypair: %s", himitsu_error_string(result));
        return ESP_FAIL;
    }
    
    // Generate initial epoch key
    node_rotate_epoch_key();
    
    // Initialize all client slots
    for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
        memset(&g_node_state.clients[i], 0, sizeof(himitsu_client_t));
        g_node_state.clients[i].socket_fd = -1;
        g_node_state.clients[i].in_use = false;
    }
    
    ESP_LOGI(NODE_TAG, "Node initialized successfully");
    ESP_LOGI(NODE_TAG, "Node ID: %s", g_node_state.node_id);
    ESP_LOGI(NODE_TAG, "Public Key: %.40s...", g_node_state.node_public_key);
    ESP_LOGI(NODE_TAG, "Epoch Key: %s", g_node_state.epoch_key);
    
    return ESP_OK;
}

/**
 * @brief Generate and rotate the epoch key
 * 
 * The epoch key is used in the handshake process and is rotated periodically
 * for enhanced security. All clients must use the current epoch key for authentication.
 */
void node_rotate_epoch_key(void)
{
    ESP_LOGI(NODE_TAG, "Rotating epoch key...");
    
    // Free previous epoch key
    if (g_node_state.epoch_key) {
        free(g_node_state.epoch_key);
    }
    
    // Generate new epoch key based on current time and random data
    uint32_t random_data[4];
    for (int i = 0; i < 4; i++) {
        random_data[i] = esp_random();
    }
    
    time_t now = time(NULL);
    
    // Create epoch key string
    char epoch_buffer[128];
    snprintf(epoch_buffer, sizeof(epoch_buffer), 
             "epoch_%s_%08lx_%08x%08x%08x%08x",
             g_node_state.node_id, 
             (unsigned long)now,
             random_data[0], random_data[1], random_data[2], random_data[3]);
    
    // Hash the epoch buffer for the final epoch key
    char* hash_output = NULL;
    himitsu_error_t result = himitsu_hash_message(epoch_buffer, &hash_output);
    if (result == HIMITSU_SUCCESS && hash_output) {
        g_node_state.epoch_key = hash_output;
        ESP_LOGI(NODE_TAG, "New epoch key: %s", g_node_state.epoch_key);
    } else {
        // Fallback to simple epoch key if hash fails
        g_node_state.epoch_key = strdup(epoch_buffer);
        ESP_LOGW(NODE_TAG, "Hash failed, using simple epoch key: %s", g_node_state.epoch_key);
    }
}

/**
 * @brief Check for timed out clients and disconnect them
 */
static void cleanup_timed_out_clients(void)
{
    time_t now;
    time(&now);
    
    int cleaned_count = 0;
    
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use) {
                time_t inactive_time = now - g_node_state.clients[i].last_activity;
                
                if (inactive_time > (CLIENT_TIMEOUT_MS / 1000)) {
                    ESP_LOGW(NODE_TAG, "Client %s timed out (inactive for %ld seconds)", 
                            g_node_state.clients[i].client_id, inactive_time);
                    
                    // Mark client for disconnection
                    g_node_state.clients[i].state = CLIENT_STATE_DISCONNECTED;
                    cleaned_count++;
                }
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    if (cleaned_count > 0) {
        ESP_LOGI(NODE_TAG, "Marked %d clients for timeout cleanup", cleaned_count);
    }
}

/**
 * @brief Collect and log node statistics
 */
static void log_node_statistics(void)
{
    int active_clients = 0;
    int authenticated_clients = 0;
    
    tcp_server_get_stats(&active_clients, &authenticated_clients);
    
    uint32_t free_heap __attribute__((unused)) = esp_get_free_heap_size();
    uint32_t min_free_heap __attribute__((unused)) = esp_get_minimum_free_heap_size();
    uint64_t uptime_us = esp_timer_get_time();
    uint64_t uptime_seconds __attribute__((unused)) = uptime_us / 1000000ULL;
    
    ESP_LOGI(NODE_TAG, "=== Node Statistics ===");
    ESP_LOGI(NODE_TAG, "Uptime: %llu seconds (%llu minutes)", uptime_seconds, uptime_seconds / 60);
    ESP_LOGI(NODE_TAG, "Active clients: %d/%d", active_clients, HIMITSU_MAX_CLIENTS);
    ESP_LOGI(NODE_TAG, "Authenticated clients: %d", authenticated_clients);
    ESP_LOGI(NODE_TAG, "Free heap: %u bytes (min: %u bytes)", free_heap, min_free_heap);
    ESP_LOGI(NODE_TAG, "Current epoch: %s", g_node_state.epoch_key ? g_node_state.epoch_key : "none");
    
    // Log individual client states
    if (active_clients > 0) {
        ESP_LOGI(NODE_TAG, "Client States:");
        if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
            for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
                if (g_node_state.clients[i].in_use) {
                    const char* state_str __attribute__((unused));
                    switch (g_node_state.clients[i].state) {
                        case CLIENT_STATE_CONNECTING: state_str = "CONNECTING"; break;
                        case CLIENT_STATE_HANDSHAKING: state_str = "HANDSHAKING"; break;
                        case CLIENT_STATE_AUTHENTICATED: state_str = "AUTHENTICATED"; break;
                        case CLIENT_STATE_DISCONNECTED: state_str = "DISCONNECTED"; break;
                        default: state_str = "UNKNOWN"; break;
                    }
                    
                    time_t now;
                    time(&now);
                    time_t inactive __attribute__((unused)) = now - g_node_state.clients[i].last_activity;
                    
                    ESP_LOGI(NODE_TAG, "  %s: %s (inactive: %lds)", 
                            g_node_state.clients[i].client_id, state_str, (long)inactive);
                }
            }
            xSemaphoreGive(g_node_state.clients_mutex);
        }
    }
}

/**
 * @brief Broadcast a message to all authenticated clients
 */
esp_err_t node_broadcast_message(const char* message)
{
    if (!message) {
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(NODE_TAG, "Broadcasting system message: %s", message);
    
    // Create system message
    himitsu_message_t* msg = NULL;
    himitsu_error_t result = himitsu_message_create(&msg);
    if (result != HIMITSU_SUCCESS) {
        ESP_LOGE(NODE_TAG, "Failed to create broadcast message");
        return ESP_FAIL;
    }
    
    // Set message fields
    himitsu_message_set_field(msg, "type", "system_message");
    himitsu_message_set_field(msg, "from", g_node_state.node_id);
    himitsu_message_set_field(msg, "to", "broadcast");
    himitsu_message_set_field(msg, "payload", message);
    
    // Add timestamp
    char timestamp[32];
    snprintf(timestamp, sizeof(timestamp), "%ld", time(NULL));
    himitsu_message_set_field(msg, "timestamp", timestamp);
    
    // Generate message ID
    char msg_id[64];
    snprintf(msg_id, sizeof(msg_id), "sys_%s_%ld_%08lx", 
             g_node_state.node_id, time(NULL), (unsigned long)esp_random());
    himitsu_message_set_field(msg, "message_id", msg_id);
    
    // Serialize and broadcast
    char* json_string = NULL;
    result = himitsu_serialize_message(msg, &json_string);
    if (result == HIMITSU_SUCCESS && json_string) {
        esp_err_t broadcast_result = tcp_server_broadcast(json_string, strlen(json_string));
        free(json_string);
        himitsu_message_destroy(msg);
        return broadcast_result;
    }
    
    himitsu_message_destroy(msg);
    return ESP_FAIL;
}

/**
 * @brief Main node manager task
 * 
 * This task performs periodic maintenance operations including:
 * - Epoch key rotation
 * - Client timeout cleanup  
 * - System health monitoring
 * - Statistics logging
 */
void node_manager_task(void* pvParameters)
{
    ESP_LOGI(NODE_TAG, "Node manager task started");
    
    TickType_t last_epoch_rotation = xTaskGetTickCount();
    TickType_t last_health_check = xTaskGetTickCount();
    TickType_t last_stats_log = xTaskGetTickCount();
    
    while (1) {
        TickType_t current_time = xTaskGetTickCount();
        
        // Check for epoch key rotation (every 15 minutes)
        if ((current_time - last_epoch_rotation) > pdMS_TO_TICKS(EPOCH_ROTATION_INTERVAL_MS)) {
            ESP_LOGI(NODE_TAG, "Performing scheduled epoch key rotation");
            node_rotate_epoch_key();
            
            // Notify clients of epoch key change
            node_broadcast_message("Epoch key rotated - please reconnect for continued security");
            
            last_epoch_rotation = current_time;
        }
        
        // Health check and client cleanup (every 30 seconds)
        if ((current_time - last_health_check) > pdMS_TO_TICKS(HEALTH_CHECK_INTERVAL_MS)) {
            cleanup_timed_out_clients();
            cleanup_idle_polling_clients(); // Clean up inactive polling clients
            last_health_check = current_time;
        }
        
        // Log statistics (every 5 minutes)
        if ((current_time - last_stats_log) > pdMS_TO_TICKS(5 * 60 * 1000)) {
            log_node_statistics();
            last_stats_log = current_time;
        }
        
        // Sleep for 10 seconds before next iteration
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

/**
 * @brief Get current node information
 */
esp_err_t node_get_info(char** node_info_json)
{
    if (!node_info_json) {
        return ESP_ERR_INVALID_ARG;
    }
    
    int active_clients = 0;
    int authenticated_clients = 0;
    tcp_server_get_stats(&active_clients, &authenticated_clients);
    
    // Create JSON document using ArduinoJson
    DynamicJsonDocument doc(1024);
    
    doc["node_id"] = g_node_state.node_id;
    doc["version"] = "2.0.0";
    doc["libhimitsu_version"] = himitsu_version();
    doc["uptime_seconds"] = esp_timer_get_time() / 1000000ULL;
    doc["free_heap"] = esp_get_free_heap_size();
    doc["active_clients"] = active_clients;
    doc["authenticated_clients"] = authenticated_clients;
    doc["max_clients"] = HIMITSU_MAX_CLIENTS;
    doc["epoch_key"] = g_node_state.epoch_key ? g_node_state.epoch_key : "";
    doc["timestamp"] = time(NULL);
    
    // Serialize to string
    size_t json_len = measureJson(doc) + 1;
    *node_info_json = (char*)malloc(json_len);
    if (!*node_info_json) {
        return ESP_ERR_NO_MEM;
    }
    
    serializeJson(doc, *node_info_json, json_len);
    
    return (*node_info_json != NULL) ? ESP_OK : ESP_ERR_NO_MEM;
}

/**
 * @brief Clean up node resources
 */
void node_cleanup(void)
{
    ESP_LOGI(NODE_TAG, "Cleaning up node resources...");
    
    g_node_state.is_running = false;
    
    // Clean up all clients
    if (g_node_state.clients_mutex && 
        xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use) {
                client_cleanup(&g_node_state.clients[i]);
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    // Free node keys
    if (g_node_state.node_public_key) {
        free(g_node_state.node_public_key);
        g_node_state.node_public_key = NULL;
    }
    
    if (g_node_state.node_private_key) {
        // Securely clear private key before freeing
        if (g_node_state.node_private_key) {
            himitsu_secure_memzero(g_node_state.node_private_key, strlen(g_node_state.node_private_key));
        }
        free(g_node_state.node_private_key);
        g_node_state.node_private_key = NULL;
    }
    
    if (g_node_state.epoch_key) {
        free(g_node_state.epoch_key);
        g_node_state.epoch_key = NULL;
    }
    
    // Clean up synchronization objects
    if (g_node_state.clients_mutex) {
        vSemaphoreDelete(g_node_state.clients_mutex);
        g_node_state.clients_mutex = NULL;
    }
    
    if (g_node_state.message_queue) {
        vQueueDelete(g_node_state.message_queue);
        g_node_state.message_queue = NULL;
    }
    
    ESP_LOGI(NODE_TAG, "Node cleanup completed");
}
