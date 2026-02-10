/**
 * @file client_handler.c
 * @brief Client Connection Handler for ESP32 Himitsu Node
 * 
 * This module manages individual client connections and handles the Himitsu protocol
 * communication. Each client gets a dedicated FreeRTOS task that manages the complete
 * lifecycle from initial connection through authentication to message exchange.
 * 
 * Features:
 * - Per-client FreeRTOS task management
 * - Himitsu protocol handshake implementation
 * - Message parsing and routing
 * - Session state management
 * - Connection cleanup and resource management
 */

#include "esp32_node.h"
#include "web_server.h"
#include <sys/socket.h>
#include <cJSON.h>

static const char* CLIENT_TAG = "CLIENT_HANDLER";

/**
 * @brief Generate a unique client ID
 */
static void generate_client_id(char* client_id, size_t max_len)
{
    uint32_t random_id = esp_random();
    time_t now;
    time(&now);
    
    snprintf(client_id, max_len, "client_%08lx_%08lx", (unsigned long)now, (unsigned long)random_id);
}

/**
 * @brief Add a new client to the clients array
 */
esp_err_t client_add(int socket_fd, himitsu_client_t** client)
{
    if ((socket_fd < 0 && socket_fd != -1) || !client) {
        return ESP_ERR_INVALID_ARG;
    }
    
    *client = NULL;
    
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(5000)) != pdTRUE) {
        ESP_LOGE(CLIENT_TAG, "Failed to acquire clients mutex");
        return ESP_ERR_TIMEOUT;
    }
    
    // Find an empty slot
    int slot = -1;
    for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
        if (!g_node_state.clients[i].in_use) {
            slot = i;
            break;
        }
    }
    
    if (slot == -1) {
        xSemaphoreGive(g_node_state.clients_mutex);
        ESP_LOGE(CLIENT_TAG, "No available client slots");
        return ESP_ERR_NO_MEM;
    }
    
    // Initialize client structure
    himitsu_client_t* new_client = &g_node_state.clients[slot];
    memset(new_client, 0, sizeof(himitsu_client_t));
    
    new_client->socket_fd = socket_fd;
    generate_client_id(new_client->client_id, sizeof(new_client->client_id));
    new_client->state = CLIENT_STATE_CONNECTING;
    new_client->session = NULL;
    memset(new_client->public_key, 0, sizeof(new_client->public_key));
    new_client->handler_task = NULL;
    time(&new_client->last_activity);
    new_client->in_use = true;
    new_client->is_web_client = (socket_fd == -1); // -1 indicates web client
    
    // Note: Removed per-client mutex - using global clients_mutex for efficiency
    
    *client = new_client;
    xSemaphoreGive(g_node_state.clients_mutex);
    
    ESP_LOGI(CLIENT_TAG, "Client %s added to slot %d", new_client->client_id, slot);
    
    // Notify web clients of the change
    web_server_notify_client_change();
    
    return ESP_OK;
}

/**
 * @brief Find a client by ID
 */
himitsu_client_t* client_find_by_id(const char* client_id)
{
    if (!client_id) {
        return NULL;
    }
    
    himitsu_client_t* found_client = NULL;
    
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use && 
                strcmp(g_node_state.clients[i].client_id, client_id) == 0) {
                found_client = &g_node_state.clients[i];
                break;
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    return found_client;
}

/**
 * @brief Clean up client resources
 */
void client_cleanup(himitsu_client_t* client)
{
    if (!client) {
        return;
    }
    
    ESP_LOGI(CLIENT_TAG, "Cleaning up client %s", client->client_id);
    
    // Close socket
    if (client->socket_fd >= 0) {
        close(client->socket_fd);
        client->socket_fd = -1;
    }
    
    // Destroy session
    if (client->session) {
        himitsu_session_destroy(client->session);
        client->session = NULL;
    }
    
    // Clear public key (inline storage, no free needed)
    memset(client->public_key, 0, sizeof(client->public_key));
    
    // Destroy client mutex
    // Note: No per-client mutex to delete (using global clients_mutex)
}

/**
 * @brief Remove a client from the clients array
 */
void client_remove(himitsu_client_t* client)
{
    if (!client) {
        return;
    }
    
    ESP_LOGI(CLIENT_TAG, "Removing client %s", client->client_id);
    
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        client_cleanup(client);
        client->in_use = false;
        memset(client, 0, sizeof(himitsu_client_t));
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    // Notify web clients of the change
    web_server_notify_client_change();
}

/**
 * @brief Send JSON response to client
 */
static esp_err_t send_json_response(himitsu_client_t* client, const char* type, 
                                   const char* status, const char* message)
{
    cJSON* json = cJSON_CreateObject();
    if (!json) {
        return ESP_ERR_NO_MEM;
    }
    
    cJSON_AddStringToObject(json, "type", type);
    cJSON_AddStringToObject(json, "status", status);
    if (message) {
        cJSON_AddStringToObject(json, "message", message);
    }
    cJSON_AddNumberToObject(json, "timestamp", time(NULL));
    
    char* json_string = cJSON_Print(json);
    cJSON_Delete(json);
    
    if (!json_string) {
        return ESP_ERR_NO_MEM;
    }
    
    // Add newline for line-delimited JSON
    size_t len = strlen(json_string);
    json_string = (char*)realloc(json_string, len + 2);
    if (json_string) {
        json_string[len] = '\n';
        json_string[len + 1] = '\0';
    }
    
    ssize_t sent = send(client->socket_fd, json_string, strlen(json_string), 0);
    free(json_string);
    
    return (sent > 0) ? ESP_OK : ESP_FAIL;
}

/**
 * @brief Handle client handshake process
 */
static esp_err_t handle_handshake(himitsu_client_t* client, cJSON* message)
{
    ESP_LOGI(CLIENT_TAG, "Processing handshake for client %s", client->client_id);
    
    // Extract client public key
    cJSON* pub_key_json = cJSON_GetObjectItem(message, "public_key");
    if (!pub_key_json || !cJSON_IsString(pub_key_json)) {
        send_json_response(client, "handshake_response", "error", "Missing or invalid public key");
        return ESP_ERR_INVALID_ARG;
    }
    
    const char* client_pub_key = cJSON_GetStringValue(pub_key_json);
    if (!client_pub_key) {
        send_json_response(client, "handshake_response", "error", "Invalid public key format");
        return ESP_ERR_INVALID_ARG;
    }
    
    // Store client public key using inline storage
    if (strlen(client_pub_key) >= sizeof(client->public_key)) {
        ESP_LOGE(CLIENT_TAG, "Client public key too long");
        send_json_response(client, "handshake_response", "error", "Public key too long");
        return ESP_ERR_INVALID_ARG;
    }
    strcpy(client->public_key, client_pub_key);
    
    // Create session with node's keypair
    himitsu_keypair_t node_keypair = {
        .public_key = g_node_state.node_public_key,
        .private_key = g_node_state.node_private_key
    };
    
    himitsu_error_t result = himitsu_session_create(&client->session, &node_keypair);
    if (result != HIMITSU_SUCCESS) {
        ESP_LOGE(CLIENT_TAG, "Failed to create session: %s", himitsu_error_string(result));
        send_json_response(client, "handshake_response", "error", "Session creation failed");
        return ESP_FAIL;
    }
    
    // Perform handshake with client's public key
    result = himitsu_session_handshake(client->session, client_pub_key, g_node_state.epoch_key);
    if (result != HIMITSU_SUCCESS) {
        ESP_LOGE(CLIENT_TAG, "Handshake failed: %s", himitsu_error_string(result));
        send_json_response(client, "handshake_response", "error", "Handshake verification failed");
        return ESP_FAIL;
    }
    
    // Update client state
    client->state = CLIENT_STATE_AUTHENTICATED;
    time(&client->last_activity);
    
    // Send successful handshake response with node's public key
    cJSON* response = cJSON_CreateObject();
    cJSON_AddStringToObject(response, "type", "handshake_response");
    cJSON_AddStringToObject(response, "status", "success");
    cJSON_AddStringToObject(response, "node_id", g_node_state.node_id);
    cJSON_AddStringToObject(response, "node_public_key", g_node_state.node_public_key);
    cJSON_AddStringToObject(response, "client_id", client->client_id);
    cJSON_AddNumberToObject(response, "timestamp", time(NULL));
    
    char* response_string = cJSON_Print(response);
    cJSON_Delete(response);
    
    if (response_string) {
        size_t len = strlen(response_string);
        response_string = (char*)realloc(response_string, len + 2);
        if (response_string) {
            response_string[len] = '\n';
            response_string[len + 1] = '\0';
        }
        
        send(client->socket_fd, response_string, strlen(response_string), 0);
        free(response_string);
    }
    
    ESP_LOGI(CLIENT_TAG, "Client %s authenticated successfully", client->client_id);
    return ESP_OK;
}

/**
 * @brief Handle incoming message from client
 */
static esp_err_t handle_message(himitsu_client_t* client, cJSON* message)
{
    ESP_LOGI(CLIENT_TAG, "Processing message from client %s", client->client_id);
    
    // Extract message fields
    cJSON* to_json = cJSON_GetObjectItem(message, "to");
    cJSON* payload_json = cJSON_GetObjectItem(message, "payload");
    
    if (!to_json || !payload_json || !cJSON_IsString(to_json) || !cJSON_IsString(payload_json)) {
        send_json_response(client, "message_response", "error", "Missing or invalid message fields");
        return ESP_ERR_INVALID_ARG;
    }
    
    const char* to = cJSON_GetStringValue(to_json);
    const char* payload = cJSON_GetStringValue(payload_json);
    
    // Create message structure for forwarding
    himitsu_message_t* himitsu_msg = NULL;
    himitsu_error_t result = himitsu_message_create(&himitsu_msg);
    if (result != HIMITSU_SUCCESS) {
        send_json_response(client, "message_response", "error", "Failed to create message");
        return ESP_FAIL;
    }
    
    // Set message fields
    himitsu_message_set_field(himitsu_msg, "type", "message");
    himitsu_message_set_field(himitsu_msg, "from", client->client_id);
    himitsu_message_set_field(himitsu_msg, "to", to);
    himitsu_message_set_field(himitsu_msg, "payload", payload);
    
    // Add timestamp and message ID
    char timestamp[32];
    snprintf(timestamp, sizeof(timestamp), "%ld", time(NULL));
    himitsu_message_set_field(himitsu_msg, "timestamp", timestamp);
    
    char msg_id[64];
    snprintf(msg_id, sizeof(msg_id), "%s_%ld_%08lx", client->client_id, 
             time(NULL), (unsigned long)esp_random());
    himitsu_message_set_field(himitsu_msg, "message_id", msg_id);
    
    // Serialize message for forwarding
    char* json_string = NULL;
    result = himitsu_serialize_message(himitsu_msg, &json_string);
    if (result != HIMITSU_SUCCESS) {
        himitsu_message_destroy(himitsu_msg);
        send_json_response(client, "message_response", "error", "Failed to serialize message");
        return ESP_FAIL;
    }
    
    // Forward message to target client or broadcast
    esp_err_t forward_result = ESP_OK;
    if (strcmp(to, "*") == 0 || strcmp(to, "broadcast") == 0) {
        // Broadcast message
        forward_result = tcp_server_broadcast(json_string, strlen(json_string));
        ESP_LOGI(CLIENT_TAG, "Message from %s broadcasted", client->client_id);
    } else {
        // Send to specific client
        forward_result = tcp_server_send_to_client(to, json_string, strlen(json_string));
        if (forward_result == ESP_OK) {
            ESP_LOGI(CLIENT_TAG, "Message from %s sent to %s", client->client_id, to);
        } else {
            ESP_LOGW(CLIENT_TAG, "Failed to send message from %s to %s", client->client_id, to);
        }
    }
    
    // Clean up
    free(json_string);
    himitsu_message_destroy(himitsu_msg);
    
    // Send response to sender
    const char* status = (forward_result == ESP_OK) ? "sent" : "failed";
    send_json_response(client, "message_response", status, NULL);
    
    return forward_result;
}

/**
 * @brief Main client handler task
 * 
 * This task manages the complete lifecycle of a client connection including
 * authentication, message processing, and cleanup.
 */
void client_handler_task(void* pvParameters)
{
    himitsu_client_t* client = (himitsu_client_t*)pvParameters;
    char buffer[HIMITSU_MESSAGE_BUFFER_SIZE];
    ssize_t received;
    
    ESP_LOGI(CLIENT_TAG, "Client handler task started for %s (socket %d)", 
             client->client_id, client->socket_fd);
    
    // Optimize socket settings
    struct timeval timeout;
    timeout.tv_sec = 30;  // 30 second timeout
    timeout.tv_usec = 0;
    setsockopt(client->socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    
    // Enable TCP_NODELAY for low latency
    int nodelay = 1;
    setsockopt(client->socket_fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
    
    // Set socket buffer sizes
    int sendbuf = 4096;
    int recvbuf = 2048;
    setsockopt(client->socket_fd, SOL_SOCKET, SO_SNDBUF, &sendbuf, sizeof(sendbuf));
    setsockopt(client->socket_fd, SOL_SOCKET, SO_RCVBUF, &recvbuf, sizeof(recvbuf));
    
    // Configure keepalive
    int keepalive = 1;
    int keepidle = 60;    // Start after 60s idle
    int keepintvl = 10;   // Probe every 10s  
    int keepcnt = 3;      // 3 failed probes = dead
    setsockopt(client->socket_fd, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));
    setsockopt(client->socket_fd, IPPROTO_TCP, TCP_KEEPIDLE, &keepidle, sizeof(keepidle));
    setsockopt(client->socket_fd, IPPROTO_TCP, TCP_KEEPINTVL, &keepintvl, sizeof(keepintvl));
    setsockopt(client->socket_fd, IPPROTO_TCP, TCP_KEEPCNT, &keepcnt, sizeof(keepcnt));
    
    // Send welcome message
    send_json_response(client, "welcome", "ready", "Himitsu ESP32 Node ready for handshake");
    
    // Main client communication loop
    while (client->state != CLIENT_STATE_DISCONNECTED) {
        // Receive data from client
        received = recv(client->socket_fd, buffer, sizeof(buffer) - 1, 0);
        
        if (received <= 0) {
            if (received == 0) {
                ESP_LOGI(CLIENT_TAG, "Client %s disconnected", client->client_id);
            } else {
                ESP_LOGE(CLIENT_TAG, "Receive error from client %s: %s", 
                        client->client_id, strerror(errno));
            }
            break;
        }
        
        buffer[received] = '\0';
        time(&client->last_activity);
        
        ESP_LOGD(CLIENT_TAG, "Received %d bytes from client %s", received, client->client_id);
        
        // Parse JSON message
        cJSON* json = cJSON_Parse(buffer);
        if (!json) {
            ESP_LOGW(CLIENT_TAG, "Invalid JSON from client %s", client->client_id);
            send_json_response(client, "error", "invalid_json", "Invalid JSON format");
            continue;
        }
        
        // Get message type
        cJSON* type_json = cJSON_GetObjectItem(json, "type");
        if (!type_json || !cJSON_IsString(type_json)) {
            ESP_LOGW(CLIENT_TAG, "Missing message type from client %s", client->client_id);
            send_json_response(client, "error", "missing_type", "Message type required");
            cJSON_Delete(json);
            continue;
        }
        
        const char* msg_type = cJSON_GetStringValue(type_json);
        
        // Handle different message types
        if (strcmp(msg_type, "handshake") == 0) {
            if (client->state == CLIENT_STATE_CONNECTING) {
                client->state = CLIENT_STATE_HANDSHAKING;
                handle_handshake(client, json);
            } else {
                send_json_response(client, "error", "invalid_state", "Handshake not allowed in current state");
            }
        } else if (strcmp(msg_type, "message") == 0) {
            if (client->state == CLIENT_STATE_AUTHENTICATED) {
                handle_message(client, json);
            } else {
                send_json_response(client, "error", "not_authenticated", "Authentication required");
            }
        } else if (strcmp(msg_type, "ping") == 0) {
            send_json_response(client, "pong", "ok", NULL);
        } else {
            ESP_LOGW(CLIENT_TAG, "Unknown message type '%s' from client %s", msg_type, client->client_id);
            send_json_response(client, "error", "unknown_type", "Unknown message type");
        }
        
        cJSON_Delete(json);
    }
    
    // Cleanup and remove client
    ESP_LOGI(CLIENT_TAG, "Client handler task ending for %s", client->client_id);
    client->state = CLIENT_STATE_DISCONNECTED;
    client_remove(client);
    
    vTaskDelete(NULL);
}
