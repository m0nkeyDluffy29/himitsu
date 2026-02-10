#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <Arduino.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "esp32_node.h"

#define HIMITSU_MAX_WEB_CLIENTS    4
#define WEB_SERVER_PORT           80
#define HIMITSU_MAX_POLLING_CLIENTS 8

typedef struct {
    AsyncWebSocketClient* ws_client;
    himitsu_client_t* himitsu_client;
    bool authenticated;
    uint32_t client_id;
    bool uses_polling;
    unsigned long last_poll;
    String session_id;
} web_client_t;

typedef struct {
    String session_id;
    himitsu_client_t* himitsu_client;
    bool authenticated;
    unsigned long last_activity;
    String client_id;
} polling_client_t;

extern AsyncWebServer* g_web_server;
extern AsyncWebSocket* g_websocket;
extern web_client_t g_web_clients[HIMITSU_MAX_WEB_CLIENTS];
extern polling_client_t g_polling_clients[HIMITSU_MAX_POLLING_CLIENTS];
extern SemaphoreHandle_t g_web_clients_mutex;
extern SemaphoreHandle_t g_polling_clients_mutex;

esp_err_t web_server_init(void);
void web_server_cleanup(void);
void web_server_notify_client_change(void);
web_client_t* find_web_client_by_ws_id(uint32_t ws_client_id);
esp_err_t add_web_client(AsyncWebSocketClient* ws_client, web_client_t** web_client);
void remove_web_client(web_client_t* web_client);

void handle_websocket_event(AsyncWebSocket* server, AsyncWebSocketClient* client, 
                           AwsEventType type, void* arg, uint8_t* data, size_t len);
void handle_websocket_handshake(AsyncWebSocketClient* client, JsonDocument& data);
void handle_websocket_get_clients(AsyncWebSocketClient* client, JsonDocument& data);

// Polling client management
bool is_blackberry_os10(const String& user_agent);
polling_client_t* find_polling_client_by_session(const String& session_id);
esp_err_t add_polling_client(const String& session_id, polling_client_t** client);
void remove_polling_client(polling_client_t* client);
void cleanup_idle_polling_clients(void);
void handle_polling_get_clients(AsyncWebServerRequest* request);
void handle_polling_status(AsyncWebServerRequest* request);

#endif /* WEB_SERVER_H */
