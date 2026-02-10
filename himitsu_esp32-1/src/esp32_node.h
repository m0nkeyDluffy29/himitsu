#ifndef ESP32_NODE_H
#define ESP32_NODE_H

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiServer.h>
#include <WiFiClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <himitsu/himitsu.h>

// Use Arduino's built-in ESP logging system (no need to redefine)

/* Configuration Constants */
#define HIMITSU_NODE_ID_MAX_LEN     32
#define HIMITSU_CLIENT_ID_MAX_LEN   32
#ifndef HIMITSU_MAX_CLIENTS
#define HIMITSU_MAX_CLIENTS         8
#endif
#define HIMITSU_TCP_PORT            8080
#define HIMITSU_WIFI_SSID          "Himitsu-Node"
#define HIMITSU_WIFI_PASSWORD      "himitsu123"
#define HIMITSU_WIFI_CHANNEL       1
#define HIMITSU_MAX_STA_CONN       4

/* Task Stack Sizes - Optimized for memory efficiency */
#define HIMITSU_TCP_SERVER_STACK_SIZE   4096
#define HIMITSU_CLIENT_HANDLER_STACK_SIZE 4096
#define HIMITSU_NODE_MANAGER_STACK_SIZE   2048

/* Task Priorities */
#define HIMITSU_TCP_SERVER_PRIORITY     5
#define HIMITSU_CLIENT_HANDLER_PRIORITY 4
#define HIMITSU_NODE_MANAGER_PRIORITY   3

/* Message Buffer Sizes - Optimized */
#ifndef HIMITSU_MESSAGE_BUFFER_SIZE
#define HIMITSU_MESSAGE_BUFFER_SIZE     1024
#endif
#ifndef HIMITSU_JSON_BUFFER_SIZE
#define HIMITSU_JSON_BUFFER_SIZE        2048
#endif

/* Memory Pool Sizes */
#define HIMITSU_STRING_POOL_SIZE        512
#define HIMITSU_CRYPTO_WORKSPACE_SIZE   512

/* Logging Tag */
#define TAG "HIMITSU_ESP32"

/* Client State */
typedef enum {
    CLIENT_STATE_CONNECTING,
    CLIENT_STATE_HANDSHAKING,
    CLIENT_STATE_AUTHENTICATED,
    CLIENT_STATE_DISCONNECTED
} client_state_t;



/* Optimized Client Information Structure */
typedef struct {
    int socket_fd;
    char client_id[HIMITSU_CLIENT_ID_MAX_LEN];
    char public_key[128];              // Inline storage instead of malloc
    client_state_t state : 4;          // 4 bits for state enum
    himitsu_session_t* session;
    TaskHandle_t handler_task;
    time_t last_activity;
    uint8_t in_use : 1;               // 1 bit boolean
    uint8_t is_web_client : 1;        // 1 bit boolean
    uint8_t reserved : 6;             // Reserved bits for future use
} __attribute__((packed)) himitsu_client_t;

/* String Pool for common protocol strings */
typedef struct {
    char welcome[32];
    char handshake[32];
    char authenticated[32];
    char error[32];
    char timeout[32];
} himitsu_string_pool_t;

/* Node State Structure */
typedef struct {
    char node_id[HIMITSU_NODE_ID_MAX_LEN];
    char* node_public_key;
    char* node_private_key;
    char* epoch_key;
    
    int server_socket;
    bool is_running;
    
    himitsu_client_t clients[HIMITSU_MAX_CLIENTS];
    SemaphoreHandle_t clients_mutex;
    
    TaskHandle_t tcp_server_task;
    TaskHandle_t node_manager_task;
    
    QueueHandle_t message_queue;
    
    // Memory optimization structures
    himitsu_string_pool_t string_pool;
    uint8_t crypto_workspace[HIMITSU_CRYPTO_WORKSPACE_SIZE];
    SemaphoreHandle_t crypto_workspace_mutex;
} himitsu_node_state_t;

/* Global node state */
extern himitsu_node_state_t g_node_state;

/* Function declarations from wifi_manager.c */
esp_err_t wifi_init_ap(void);
void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data);

/* Function declarations from tcp_server.c */
void tcp_server_task(void* pvParameters);
esp_err_t tcp_server_init(void);
void tcp_server_cleanup(void);
esp_err_t tcp_server_send_to_client(const char* client_id, const char* data, size_t len);
esp_err_t tcp_server_broadcast(const char* data, size_t len);
esp_err_t tcp_server_get_stats(int* active_clients, int* authenticated_clients);
void batch_flush_task(void* pvParameters);

/* Function declarations from client_handler.c */
void client_handler_task(void* pvParameters);
esp_err_t client_add(int socket_fd, himitsu_client_t** client);
void client_remove(himitsu_client_t* client);
void client_cleanup(himitsu_client_t* client);
himitsu_client_t* client_find_by_id(const char* client_id);

/* Function declarations from node_manager.c */
void node_manager_task(void* pvParameters);
esp_err_t node_init(void);
void node_cleanup(void);
esp_err_t node_broadcast_message(const char* message);
void node_rotate_epoch_key(void);

/* Function declarations from web_server.c */
esp_err_t web_server_init(void);
void web_server_cleanup(void);
void web_server_notify_client_change(void);

#endif /* ESP32_NODE_H */
