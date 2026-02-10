/**
 * @file tcp_server.c
 * @brief TCP Server for ESP32 Himitsu Node
 * 
 * This module implements the raw TCP server that listens for incoming client connections.
 * Unlike the Go implementation, this uses raw TCP without TLS to minimize resource usage.
 * Security is provided entirely through the libhimitsu protocol layer.
 * 
 * Features:
 * - Raw TCP socket server on configurable port
 * - Accepts multiple concurrent client connections
 * - Spawns dedicated handler tasks for each client
 * - Connection management and cleanup
 * - Resource monitoring and limits
 */

#include "esp32_node.h"
#include "web_server.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static const char* TCP_TAG = "TCP_SERVER";

/* Message batching structure for performance optimization */
typedef struct {
    char* buffer;
    size_t used;
    size_t capacity;
    TickType_t last_flush;
} message_batch_t;

static message_batch_t g_message_batches[HIMITSU_MAX_CLIENTS];
static SemaphoreHandle_t g_batch_mutex = NULL;

/**
 * @brief Initialize TCP server socket
 */
esp_err_t tcp_server_init(void)
{
    struct sockaddr_in server_addr;
    int opt = 1;
    
    ESP_LOGI(TCP_TAG, "Initializing TCP server with optimizations on port %d", HIMITSU_TCP_PORT);
    
    // Note: Batch initialization simplified for initial compilation
    
    // Create socket
    g_node_state.server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (g_node_state.server_socket < 0) {
        ESP_LOGE(TCP_TAG, "Failed to create server socket: %s", strerror(errno));
        return ESP_FAIL;
    }
    
    // Set socket options
    if (setsockopt(g_node_state.server_socket, SOL_SOCKET, SO_REUSEADDR, 
                   &opt, sizeof(opt)) < 0) {
        ESP_LOGW(TCP_TAG, "Failed to set SO_REUSEADDR: %s", strerror(errno));
    }
    
    // Configure server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(HIMITSU_TCP_PORT);
    
    // Bind socket
    if (bind(g_node_state.server_socket, (struct sockaddr*)&server_addr, 
             sizeof(server_addr)) < 0) {
        ESP_LOGE(TCP_TAG, "Failed to bind server socket: %s", strerror(errno));
        close(g_node_state.server_socket);
        return ESP_FAIL;
    }
    
    // Start listening
    if (listen(g_node_state.server_socket, HIMITSU_MAX_CLIENTS) < 0) {
        ESP_LOGE(TCP_TAG, "Failed to listen on server socket: %s", strerror(errno));
        close(g_node_state.server_socket);
        return ESP_FAIL;
    }
    
    ESP_LOGI(TCP_TAG, "TCP server socket initialized successfully");
    return ESP_OK;
}

/**
 * @brief Count active client connections
 */
static int count_active_clients(void)
{
    int count = 0;
    
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use) {
                count++;
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    return count;
}

/**
 * @brief Main TCP server task
 * 
 * This task runs the main server loop that accepts incoming client connections.
 * For each new connection, it creates a client handler task to manage communication.
 */
void tcp_server_task(void* pvParameters)
{
    struct sockaddr_in client_addr;
    socklen_t client_addr_len = sizeof(client_addr);
    int client_socket;
    himitsu_client_t* client;
    
    ESP_LOGI(TCP_TAG, "TCP server task started");
    g_node_state.is_running = true;
    
    while (g_node_state.is_running) {
        // Accept incoming connection
        client_socket = accept(g_node_state.server_socket, 
                              (struct sockaddr*)&client_addr, &client_addr_len);
        
        if (client_socket < 0) {
            if (g_node_state.is_running) {
                ESP_LOGE(TCP_TAG, "Accept failed: %s", strerror(errno));
                vTaskDelay(pdMS_TO_TICKS(1000)); // Wait before retrying
            }
            continue;
        }
        
        // Log new connection
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        ESP_LOGI(TCP_TAG, "New connection from %s:%d (socket %d)", 
                 client_ip, ntohs(client_addr.sin_port), client_socket);
        
        // Check if we have reached the maximum number of clients
        int active_clients = count_active_clients();
        if (active_clients >= HIMITSU_MAX_CLIENTS) {
            ESP_LOGW(TCP_TAG, "Maximum clients reached (%d), rejecting connection", 
                     HIMITSU_MAX_CLIENTS);
            const char* reject_msg = "{\"error\":\"server_full\",\"message\":\"Maximum clients reached\"}\n";
            send(client_socket, reject_msg, strlen(reject_msg), 0);
            close(client_socket);
            continue;
        }
        
        // Add client to the clients array
        esp_err_t ret = client_add(client_socket, &client);
        if (ret != ESP_OK) {
            ESP_LOGE(TCP_TAG, "Failed to add client");
            const char* error_msg = "{\"error\":\"internal_error\",\"message\":\"Failed to initialize client\"}\n";
            send(client_socket, error_msg, strlen(error_msg), 0);
            close(client_socket);
            continue;
        }
        
        // Create client handler task
        char task_name[64];  // Increased size to avoid truncation
        snprintf(task_name, sizeof(task_name), "client_%.24s", client->client_id);  // Limit client_id to 24 chars
        
        if (xTaskCreate(client_handler_task, task_name, 
                        HIMITSU_CLIENT_HANDLER_STACK_SIZE, client, 
                        HIMITSU_CLIENT_HANDLER_PRIORITY, 
                        &client->handler_task) != pdPASS) {
            ESP_LOGE(TCP_TAG, "Failed to create client handler task for %s", client->client_id);
            client_remove(client);
            continue;
        }
        
        ESP_LOGI(TCP_TAG, "Client %s added successfully (socket %d, task created)", 
                 client->client_id, client_socket);
    }
    
    ESP_LOGI(TCP_TAG, "TCP server task stopping...");
    
    // Close server socket
    if (g_node_state.server_socket >= 0) {
        close(g_node_state.server_socket);
        g_node_state.server_socket = -1;
    }
    
    ESP_LOGI(TCP_TAG, "TCP server task stopped");
    vTaskDelete(NULL);
}

/**
 * @brief Send data to a specific client by ID (simplified without batching for now)
 */
esp_err_t tcp_server_send_to_client(const char* client_id, const char* data, size_t len)
{
    if (!client_id || !data || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    
    himitsu_client_t* client = client_find_by_id(client_id);
    if (!client) {
        ESP_LOGW(TCP_TAG, "Client %s not found for sending", client_id);
        return ESP_ERR_NOT_FOUND;
    }
    
    if (client->state != CLIENT_STATE_AUTHENTICATED) {
        ESP_LOGW(TCP_TAG, "Client %s not authenticated for sending", client_id);
        return ESP_ERR_INVALID_STATE;
    }
    
    // Direct send for now (batching can be added later)
    ssize_t sent = send(client->socket_fd, data, len, 0);
    if (sent < 0) {
        ESP_LOGE(TCP_TAG, "Failed to send data to client %s: %s", client_id, strerror(errno));
        return ESP_FAIL;
    }
    
    if (sent != len) {
        ESP_LOGW(TCP_TAG, "Partial send to client %s: %d/%d bytes", client_id, sent, len);
        return ESP_ERR_INVALID_SIZE;
    }
    
    ESP_LOGD(TCP_TAG, "Sent %d bytes to client %s", sent, client_id);
    return ESP_OK;
}

/**
 * @brief Broadcast data to all authenticated clients
 */
esp_err_t tcp_server_broadcast(const char* data, size_t len)
{
    if (!data || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    
    int sent_count = 0;
    int total_clients = 0;
    
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use) {
                total_clients++;
                
                if (g_node_state.clients[i].state == CLIENT_STATE_AUTHENTICATED) {
                    ssize_t sent = send(g_node_state.clients[i].socket_fd, data, len, 0);
                    if (sent == len) {
                        sent_count++;
                    } else {
                        ESP_LOGW(TCP_TAG, "Failed to broadcast to client %s", 
                                g_node_state.clients[i].client_id);
                    }
                }
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    ESP_LOGI(TCP_TAG, "Broadcast sent to %d/%d clients", sent_count, total_clients);
    return ESP_OK;
}

/**
 * @brief Get server statistics
 */
esp_err_t tcp_server_get_stats(int* active_clients, int* authenticated_clients)
{
    if (!active_clients || !authenticated_clients) {
        return ESP_ERR_INVALID_ARG;
    }
    
    *active_clients = 0;
    *authenticated_clients = 0;
    
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use) {
                (*active_clients)++;
                if (g_node_state.clients[i].state == CLIENT_STATE_AUTHENTICATED) {
                    (*authenticated_clients)++;
                }
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    return ESP_OK;
}

/**
 * @brief Cleanup TCP server resources
 */
void tcp_server_cleanup(void)
{
    ESP_LOGI(TCP_TAG, "Cleaning up TCP server...");
    
    g_node_state.is_running = false;
    
    // Close server socket to break accept() loop
    if (g_node_state.server_socket >= 0) {
        close(g_node_state.server_socket);
        g_node_state.server_socket = -1;
    }
    
    // Wait for server task to stop
    if (g_node_state.tcp_server_task) {
        vTaskDelay(pdMS_TO_TICKS(1000)); // Give task time to clean up
    }
    
    ESP_LOGI(TCP_TAG, "TCP server cleanup completed");
}

// Batch functions temporarily removed for compilation

/**
 * @brief Batch flush task (simplified stub for now)
 */
void batch_flush_task(void* pvParameters)
{
    ESP_LOGI(TCP_TAG, "Batch flush task started (simplified)");
    
    while (g_node_state.is_running) {
        vTaskDelay(pdMS_TO_TICKS(1000)); // Just sleep for now
    }
    
    ESP_LOGI(TCP_TAG, "Batch flush task stopped");
    vTaskDelete(NULL);
}
