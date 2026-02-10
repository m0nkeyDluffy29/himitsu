#include "web_server.h"
#include <esp_timer.h>
#include <time.h>

static const char* WEB_TAG = "WEB_SERVER";

AsyncWebServer* g_web_server = nullptr;
AsyncWebSocket* g_websocket = nullptr;
web_client_t g_web_clients[HIMITSU_MAX_WEB_CLIENTS];
polling_client_t g_polling_clients[HIMITSU_MAX_POLLING_CLIENTS];
SemaphoreHandle_t g_web_clients_mutex = nullptr;
SemaphoreHandle_t g_polling_clients_mutex = nullptr;

const char* html_page = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <title>Himitsu Node</title>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <style>
        body { font-family: Arial, sans-serif; margin: 0; padding: 20px; background: #f0f0f0; }
        .container { max-width: 800px; margin: 0 auto; background: white; border-radius: 10px; overflow: hidden; box-shadow: 0 4px 6px rgba(0,0,0,0.1); }
        .header { background: #2c3e50; color: white; padding: 20px; text-align: center; }
        .status { padding: 10px 20px; background: #ecf0f1; border-bottom: 1px solid #bdc3c7; }
        .clients-section { padding: 20px; }
        .clients-header { font-size: 1.2em; font-weight: bold; margin-bottom: 15px; color: #2c3e50; }
        .client-list { border: 1px solid #bdc3c7; border-radius: 5px; }
        .client-item { padding: 15px; border-bottom: 1px solid #ecf0f1; display: flex; justify-content: space-between; align-items: center; }
        .client-item:last-child { border-bottom: none; }
        .client-info { flex: 1; }
        .client-id { font-weight: bold; color: #2c3e50; }
        .client-details { font-size: 0.9em; color: #7f8c8d; margin-top: 5px; }
        .client-status { padding: 4px 8px; border-radius: 12px; font-size: 0.8em; font-weight: bold; }
        .status-authenticated { background: #27ae60; color: white; }
        .status-connecting { background: #f39c12; color: white; }
        .status-handshaking { background: #3498db; color: white; }
        .status-disconnected { background: #e74c3c; color: white; }
        .client-type { padding: 2px 6px; border-radius: 8px; font-size: 0.7em; margin-left: 8px; }
        .type-tcp { background: #34495e; color: white; }
        .type-web { background: #9b59b6; color: white; }
        .connected { color: #27ae60; }
        .disconnected { color: #e74c3c; }
        .node-info { font-size: 0.9em; color: #7f8c8d; }
        .no-clients { text-align: center; padding: 40px; color: #7f8c8d; font-style: italic; }
        .refresh-btn { background: #3498db; color: white; border: none; padding: 8px 16px; border-radius: 5px; cursor: pointer; font-size: 0.9em; }
        .refresh-btn:hover { background: #2980b9; }
    </style>
</head>
<body>
    <div class="container">
        <div class="header">
            <h1>Himitsu Node Interface</h1>
            <div class="node-info" id="nodeInfo">Node ID: Loading...</div>
        </div>
        <div class="status">
            Status: <span id="status" class="disconnected">Disconnected</span> | 
            Total Clients: <span id="clientCount">0</span> | 
            Authenticated: <span id="authClientCount">0</span> | 
            Uptime: <span id="uptime">0s</span>
            <button class="refresh-btn" onclick="refreshClients()" style="float: right;">Refresh</button>
        </div>
        <div class="clients-section">
            <div class="clients-header">Connected Clients</div>
            <div class="client-list" id="clientList">
                <div class="no-clients">No clients connected</div>
            </div>
        </div>
    </div>

    <script>
        let websocket = null;
        let clientId = null;
        let authenticated = false;
        let connectionMethod = 'websocket'; // 'websocket' or 'polling'
        let pollingInterval = null;
        let sessionId = null;

        // Detect if browser is BlackBerry OS 10 or has limited WebSocket support
        function isLimitedWebSocketSupport() {
            const userAgent = navigator.userAgent;
            
            // Check for BlackBerry OS 10
            if (userAgent.includes('BlackBerry') && userAgent.includes('BB10')) {
                console.log('BlackBerry OS 10 detected - using polling mode');
                return true;
            }
            
            // Check for other browsers with limited WebSocket support
            if (!window.WebSocket && !window.MozWebSocket) {
                console.log('No WebSocket support detected - using polling mode');
                return true;
            }
            
            return false;
        }

        function generateClientId() {
            return 'web_client_' + Math.random().toString(36).substr(2, 9) + '_' + Date.now();
        }

        function updateStatus(connected) {
            const statusEl = document.getElementById('status');
            
            if (connected && authenticated) {
                statusEl.textContent = 'Connected & Authenticated (' + connectionMethod.toUpperCase() + ')';
                statusEl.className = 'connected';
            } else if (connected) {
                statusEl.textContent = 'Connected (Authenticating...) (' + connectionMethod.toUpperCase() + ')';
                statusEl.className = 'connected';
            } else {
                statusEl.textContent = 'Disconnected';
                statusEl.className = 'disconnected';
            }
        }

        function getStatusClass(state) {
            switch(state) {
                case 'CLIENT_STATE_AUTHENTICATED': return 'status-authenticated';
                case 'CLIENT_STATE_HANDSHAKING': return 'status-handshaking';
                case 'CLIENT_STATE_CONNECTING': return 'status-connecting';
                default: return 'status-disconnected';
            }
        }

        function getStatusText(state) {
            switch(state) {
                case 'CLIENT_STATE_AUTHENTICATED': return 'Authenticated';
                case 'CLIENT_STATE_HANDSHAKING': return 'Handshaking';
                case 'CLIENT_STATE_CONNECTING': return 'Connecting';
                default: return 'Disconnected';
            }
        }

        function updateClientList(clients) {
            const clientListEl = document.getElementById('clientList');
            
            if (!clients || clients.length === 0) {
                clientListEl.innerHTML = '<div class="no-clients">No clients connected</div>';
                return;
            }
            
            let html = '';
            clients.forEach(client => {
                const statusClass = getStatusClass(client.state);
                const statusText = getStatusText(client.state);
                const clientType = client.is_web_client ? 'WEB' : 'TCP';
                const typeClass = client.is_web_client ? 'type-web' : 'type-tcp';
                const lastActivity = new Date(client.last_activity * 1000).toLocaleTimeString();
                
                html += `
                    <div class="client-item">
                        <div class="client-info">
                            <div class="client-id">
                                ${client.client_id}
                                <span class="client-type ${typeClass}">${clientType}</span>
                            </div>
                            <div class="client-details">
                                Last activity: ${lastActivity}
                                ${client.public_key ? ' | Has public key' : ''}
                            </div>
                        </div>
                        <div class="client-status ${statusClass}">${statusText}</div>
                    </div>
                `;
            });
            
            clientListEl.innerHTML = html;
        }

        function connectWebSocket() {
            // Check if we should use polling instead
            if (isLimitedWebSocketSupport()) {
                connectionMethod = 'polling';
                connectPolling();
                return;
            }
            
            const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
            const wsUrl = protocol + '//' + window.location.host + '/ws';
            
            try {
                websocket = new WebSocket(wsUrl);
                connectionMethod = 'websocket';
                
                websocket.onopen = function() {
                    console.log('WebSocket connected');
                    updateStatus(true);
                    
                    // Generate client ID and start handshake
                    clientId = generateClientId();
                    
                    // For demo purposes, we'll use a simple handshake
                    // In production, this would involve actual key generation
                    const handshakeMsg = {
                        type: 'handshake',
                        client_id: clientId,
                        public_key: 'demo_public_key_' + clientId
                    };
                    
                    websocket.send(JSON.stringify(handshakeMsg));
                };
                
                websocket.onmessage = function(event) {
                    try {
                        const data = JSON.parse(event.data);
                        handleWebSocketMessage(data);
                    } catch (e) {
                        console.error('Failed to parse WebSocket message:', e);
                    }
                };
                
                websocket.onclose = function() {
                    console.log('WebSocket disconnected');
                    authenticated = false;
                    updateStatus(false);
                    // Fallback to polling if WebSocket fails
                    setTimeout(function() {
                        connectionMethod = 'polling';
                        connectPolling();
                    }, 1000);
                };
                
                websocket.onerror = function(error) {
                    console.error('WebSocket error:', error);
                    // Fallback to polling on error
                    connectionMethod = 'polling';
                    connectPolling();
                };
            } catch (error) {
                console.error('WebSocket creation failed:', error);
                connectionMethod = 'polling';
                connectPolling();
            }
        }

        function connectPolling() {
            console.log('Connecting using polling method');
            connectionMethod = 'polling';
            
            // Generate client ID and session ID
            clientId = generateClientId();
            sessionId = 'session_' + Math.random().toString(36).substr(2, 9) + '_' + Date.now();
            
            // Start handshake via polling
            const handshakeData = {
                client_id: clientId,
                session_id: sessionId,
                public_key: 'demo_public_key_' + clientId
            };
            
            fetch('/api/polling/handshake', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                },
                body: JSON.stringify(handshakeData)
            })
            .then(response => response.json())
            .then(data => {
                if (data.success) {
                    authenticated = true;
                    updateStatus(true);
                    console.log('Polling handshake successful');
                    refreshClients();
                    startPolling();
                } else {
                    console.error('Polling handshake failed:', data.error);
                    updateStatus(false);
                }
            })
            .catch(error => {
                console.error('Polling handshake error:', error);
                updateStatus(false);
                // Retry after 3 seconds
                setTimeout(connectPolling, 3000);
            });
        }

        function startPolling() {
            if (pollingInterval) {
                clearInterval(pollingInterval);
            }
            
            pollingInterval = setInterval(function() {
                if (!authenticated || connectionMethod !== 'polling') {
                    return;
                }
                
                fetch('/api/polling/status?session_id=' + encodeURIComponent(sessionId))
                .then(response => response.json())
                .then(data => {
                    if (data.status === 'connected') {
                        // Handle any updates
                        if (data.client_update) {
                            refreshClients();
                        }
                    } else {
                        // Session expired or disconnected
                        authenticated = false;
                        updateStatus(false);
                        clearInterval(pollingInterval);
                        setTimeout(connectPolling, 3000);
                    }
                })
                .catch(error => {
                    console.error('Polling status error:', error);
                });
            }, 2000); // Poll every 2 seconds
        }

        function handleWebSocketMessage(data) {
            switch (data.type) {
                case 'handshake_response':
                    if (data.success) {
                        authenticated = true;
                        updateStatus(true);
                        console.log('Handshake successful');
                        refreshClients(); // Load initial client list
                    } else {
                        console.error('Handshake failed:', data.error);
                    }
                    break;
                    
                case 'client_list':
                    updateClientList(data.clients);
                    break;
                    
                case 'node_info':
                    updateNodeInfo(data);
                    break;
                    
                case 'client_update':
                    // Refresh client list when clients connect/disconnect
                    refreshClients();
                    break;
                    
                case 'error':
                    console.error('WebSocket error:', data.message);
                    break;
            }
        }

        function updateNodeInfo(info) {
            document.getElementById('nodeInfo').textContent = 
                'Node ID: ' + info.node_id + ' | Version: ' + info.version;
            document.getElementById('clientCount').textContent = info.active_clients || 0;
            document.getElementById('authClientCount').textContent = info.authenticated_clients || 0;
            document.getElementById('uptime').textContent = formatUptime(info.uptime_seconds || 0);
        }

        function refreshClients() {
            if (connectionMethod === 'websocket' && websocket && authenticated) {
                const request = {
                    type: 'get_clients'
                };
                websocket.send(JSON.stringify(request));
            } else if (connectionMethod === 'polling' && authenticated && sessionId) {
                fetch('/api/polling/get_clients?session_id=' + encodeURIComponent(sessionId))
                .then(response => response.json())
                .then(data => {
                    if (data.type === 'client_list') {
                        updateClientList(data.clients);
                    }
                })
                .catch(error => {
                    console.error('Failed to fetch client list via polling:', error);
                });
            }
        }

        function formatUptime(seconds) {
            const hours = Math.floor(seconds / 3600);
            const minutes = Math.floor((seconds % 3600) / 60);
            const secs = seconds % 60;
            
            if (hours > 0) {
                return hours + 'h ' + minutes + 'm ' + secs + 's';
            } else if (minutes > 0) {
                return minutes + 'm ' + secs + 's';
            } else {
                return secs + 's';
            }
        }

        // Fetch node info periodically
        function fetchNodeInfo() {
            fetch('/api/node-info')
                .then(response => response.json())
                .then(data => updateNodeInfo(data))
                .catch(error => console.error('Failed to fetch node info:', error));
        }

        // Initialize
        connectWebSocket();
        fetchNodeInfo();
        setInterval(fetchNodeInfo, 5000); // Update every 5 seconds
        setInterval(refreshClients, 10000); // Refresh clients every 10 seconds
    </script>
</body>
</html>
)rawliteral";

esp_err_t web_server_init(void) {
    Serial.printf("[%s] Initializing web server...\n", WEB_TAG);
    
    // Initialize mutexes
    g_web_clients_mutex = xSemaphoreCreateMutex();
    if (!g_web_clients_mutex) {
        Serial.printf("[%s] Failed to create web clients mutex\n", WEB_TAG);
        return ESP_ERR_NO_MEM;
    }
    
    g_polling_clients_mutex = xSemaphoreCreateMutex();
    if (!g_polling_clients_mutex) {
        Serial.printf("[%s] Failed to create polling clients mutex\n", WEB_TAG);
        vSemaphoreDelete(g_web_clients_mutex);
        return ESP_ERR_NO_MEM;
    }
    
    // Initialize client arrays
    memset(g_web_clients, 0, sizeof(g_web_clients));
    memset(g_polling_clients, 0, sizeof(g_polling_clients));
    
    // Create web server
    g_web_server = new AsyncWebServer(WEB_SERVER_PORT);
    if (!g_web_server) {
        Serial.printf("[%s] Failed to create web server\n", WEB_TAG);
        return ESP_ERR_NO_MEM;
    }
    
    // Create WebSocket
    g_websocket = new AsyncWebSocket("/ws");
    if (!g_websocket) {
        Serial.printf("[%s] Failed to create WebSocket\n", WEB_TAG);
        delete g_web_server;
        return ESP_ERR_NO_MEM;
    }
    
    // Set WebSocket event handler
    g_websocket->onEvent(handle_websocket_event);
    g_web_server->addHandler(g_websocket);
    
    // Serve main page
    g_web_server->on("/", HTTP_GET, [](AsyncWebServerRequest *request){
        // Log user agent for debugging
        String user_agent = request->header("User-Agent");
        Serial.printf("[%s] Page request from: %s\n", WEB_TAG, user_agent.c_str());
        if (is_blackberry_os10(user_agent)) {
            Serial.printf("[%s] BlackBerry OS 10 device detected\n", WEB_TAG);
        }
        request->send(200, "text/html", html_page);
    });
    
    // Polling API endpoints with body handling
    g_web_server->on("/api/polling/handshake", HTTP_POST, [](AsyncWebServerRequest* request) {
        request->send(200, "application/json", "{\"error\":\"Use body handler\"}");
    }, NULL, [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
        // Body handler for POST data
        static String body;
        
        if (index == 0) {
            body = "";
        }
        
        body += String((char*)data).substring(0, len);
        
        if (index + len == total) {
            // Parse the complete body
            DynamicJsonDocument doc(1024);
            if (deserializeJson(doc, body) != DeserializationError::Ok) {
                request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
                return;
            }
            
            String client_id = doc["client_id"];
            String session_id = doc["session_id"];
            String public_key = doc["public_key"];
            
            if (client_id.isEmpty() || session_id.isEmpty()) {
                request->send(400, "application/json", "{\"error\":\"Missing required fields\"}");
                return;
            }
            
            Serial.printf("[%s] Polling handshake from client: %s, session: %s\n", 
                         WEB_TAG, client_id.c_str(), session_id.c_str());
            
            // Add polling client
            polling_client_t* polling_client;
            esp_err_t ret = add_polling_client(session_id, &polling_client);
            
            if (ret != ESP_OK) {
                request->send(500, "application/json", "{\"error\":\"Failed to create session\"}");
                return;
            }
            
            // Create himitsu client session
            himitsu_client_t* himitsu_client;
            ret = client_add(-1, &himitsu_client); // -1 indicates web client
            
            if (ret == ESP_OK && himitsu_client) {
                strncpy(himitsu_client->client_id, client_id.c_str(), HIMITSU_CLIENT_ID_MAX_LEN - 1);
                himitsu_client->is_web_client = true;
                himitsu_client->state = CLIENT_STATE_AUTHENTICATED; // Simplified
                
                polling_client->himitsu_client = himitsu_client;
                polling_client->authenticated = true;
                polling_client->client_id = client_id;
                polling_client->last_activity = millis();
                
                // Send success response
                DynamicJsonDocument response(512);
                response["success"] = true;
                response["session_id"] = session_id;
                response["node_public_key"] = g_node_state.node_public_key ? g_node_state.node_public_key : "demo_node_key";
                
                String response_str;
                serializeJson(response, response_str);
                request->send(200, "application/json", response_str);
                
                Serial.printf("[%s] Polling handshake successful for client: %s\n", WEB_TAG, client_id.c_str());
            } else {
                remove_polling_client(polling_client);
                request->send(500, "application/json", "{\"error\":\"Failed to create session\"}");
            }
        }
    });
    
    g_web_server->on("/api/polling/get_clients", HTTP_GET, handle_polling_get_clients);
    g_web_server->on("/api/polling/status", HTTP_GET, handle_polling_status);
    
    // API endpoint for node info
    g_web_server->on("/api/node-info", HTTP_GET, [](AsyncWebServerRequest *request){
        DynamicJsonDocument doc(1024);
        
        doc["node_id"] = g_node_state.node_id;
        doc["version"] = "2.0.0";
        doc["uptime_seconds"] = esp_timer_get_time() / 1000000ULL;
        doc["free_heap"] = esp_get_free_heap_size();
        
        // Count active clients
        int active_clients = 0, authenticated_clients = 0;
        tcp_server_get_stats(&active_clients, &authenticated_clients);
        doc["active_clients"] = active_clients;
        doc["authenticated_clients"] = authenticated_clients;
        
        String response;
        serializeJson(doc, response);
        request->send(200, "application/json", response);
    });
    
    // Start server
    g_web_server->begin();
    
    Serial.printf("[%s] Web server started on port %d\n", WEB_TAG, WEB_SERVER_PORT);
    Serial.printf("[%s] Access the web interface at: http://%s/\n", WEB_TAG, WiFi.softAPIP().toString().c_str());
    
    return ESP_OK;
}

void web_server_cleanup(void) {
    if (g_web_server) {
        delete g_web_server;
        g_web_server = nullptr;
    }
    
    if (g_websocket) {
        delete g_websocket;
        g_websocket = nullptr;
    }
    
    if (g_web_clients_mutex) {
        vSemaphoreDelete(g_web_clients_mutex);
        g_web_clients_mutex = nullptr;
    }
    
    if (g_polling_clients_mutex) {
        vSemaphoreDelete(g_polling_clients_mutex);
        g_polling_clients_mutex = nullptr;
    }
}

web_client_t* find_web_client_by_ws_id(uint32_t ws_client_id) {
    if (xSemaphoreTake(g_web_clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_WEB_CLIENTS; i++) {
            if (g_web_clients[i].ws_client && 
                g_web_clients[i].ws_client->id() == ws_client_id) {
                xSemaphoreGive(g_web_clients_mutex);
                return &g_web_clients[i];
            }
        }
        xSemaphoreGive(g_web_clients_mutex);
    }
    return nullptr;
}

esp_err_t add_web_client(AsyncWebSocketClient* ws_client, web_client_t** web_client) {
    if (!ws_client || !web_client) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (xSemaphoreTake(g_web_clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        // Find empty slot
        for (int i = 0; i < HIMITSU_MAX_WEB_CLIENTS; i++) {
            if (!g_web_clients[i].ws_client) {
                g_web_clients[i].ws_client = ws_client;
                g_web_clients[i].client_id = ws_client->id();
                g_web_clients[i].authenticated = false;
                g_web_clients[i].himitsu_client = nullptr;
                g_web_clients[i].uses_polling = false;
                g_web_clients[i].last_poll = 0;
                g_web_clients[i].session_id = "";
                
                *web_client = &g_web_clients[i];
                xSemaphoreGive(g_web_clients_mutex);
                return ESP_OK;
            }
        }
        xSemaphoreGive(g_web_clients_mutex);
    }
    
    return ESP_ERR_NO_MEM;
}

void remove_web_client(web_client_t* web_client) {
    if (!web_client) return;
    
    if (xSemaphoreTake(g_web_clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        if (web_client->himitsu_client) {
            client_remove(web_client->himitsu_client);
        }
        
        memset(web_client, 0, sizeof(web_client_t));
        xSemaphoreGive(g_web_clients_mutex);
    }
}

void handle_websocket_event(AsyncWebSocket* server, AsyncWebSocketClient* client, 
                           AwsEventType type, void* arg, uint8_t* data, size_t len) {
    switch (type) {
        case WS_EVT_CONNECT:
            Serial.printf("[%s] WebSocket client #%u connected from %s\n", 
                         WEB_TAG, client->id(), client->remoteIP().toString().c_str());
            
            // Add to web clients list
            web_client_t* web_client;
            if (add_web_client(client, &web_client) != ESP_OK) {
                Serial.printf("[%s] Failed to add web client - too many connections\n", WEB_TAG);
                client->close();
            }
            break;
            
        case WS_EVT_DISCONNECT: {
            Serial.printf("[%s] WebSocket client #%u disconnected\n", WEB_TAG, client->id());
            
            web_client_t* disconnected_client = find_web_client_by_ws_id(client->id());
            if (disconnected_client) {
                remove_web_client(disconnected_client);
            }
            break;
        }
            
        case WS_EVT_DATA: {
            AwsFrameInfo* info = (AwsFrameInfo*)arg;
            if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
                data[len] = 0; // Null terminate
                
                DynamicJsonDocument doc(1024);
                if (deserializeJson(doc, (char*)data) == DeserializationError::Ok) {
                    String msg_type = doc["type"];
                    
                    if (msg_type == "handshake") {
                        handle_websocket_handshake(client, doc);
                    } else if (msg_type == "get_clients") {
                        handle_websocket_get_clients(client, doc);
                    }
                }
            }
            break;
        }
        
        case WS_EVT_PONG:
        case WS_EVT_ERROR:
            break;
    }
}

void handle_websocket_handshake(AsyncWebSocketClient* client, JsonDocument& data) {
    web_client_t* web_client = find_web_client_by_ws_id(client->id());
    if (!web_client) {
        return;
    }
    
    String client_id = data["client_id"];
    String public_key = data["public_key"];
    
    Serial.printf("[%s] Handshake from client: %s\n", WEB_TAG, client_id.c_str());
    
    // Create himitsu client session (simplified for demo)
    // In production, this would use actual crypto
    himitsu_client_t* himitsu_client;
    esp_err_t ret = client_add(-1, &himitsu_client); // -1 indicates web client
    
    if (ret == ESP_OK && himitsu_client) {
        strncpy(himitsu_client->client_id, client_id.c_str(), HIMITSU_CLIENT_ID_MAX_LEN - 1);
        himitsu_client->is_web_client = true;
        himitsu_client->state = CLIENT_STATE_AUTHENTICATED; // Simplified
        
        web_client->himitsu_client = himitsu_client;
        web_client->authenticated = true;
        
        // Send success response
        DynamicJsonDocument response(512);
        response["type"] = "handshake_response";
        response["success"] = true;
        response["session_id"] = "session_" + String(client->id());
        response["node_public_key"] = g_node_state.node_public_key ? g_node_state.node_public_key : "demo_node_key";
        
        String response_str;
        serializeJson(response, response_str);
        client->text(response_str);
        
        Serial.printf("[%s] Handshake successful for client: %s\n", WEB_TAG, client_id.c_str());
    } else {
        // Send error response
        DynamicJsonDocument response(256);
        response["type"] = "handshake_response";
        response["success"] = false;
        response["error"] = "Failed to create session";
        
        String response_str;
        serializeJson(response, response_str);
        client->text(response_str);
    }
}

void handle_websocket_get_clients(AsyncWebSocketClient* client, JsonDocument& data) {
    web_client_t* web_client = find_web_client_by_ws_id(client->id());
    if (!web_client || !web_client->authenticated) {
        return;
    }
    
    Serial.printf("[%s] Client list requested by web client\n", WEB_TAG);
    
    // Create response with client list
    DynamicJsonDocument response(2048);
    response["type"] = "client_list";
    JsonArray clients_array = response.createNestedArray("clients");
    
    // Get client information from node state  
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use) {
                JsonObject client_obj = clients_array.createNestedObject();
                client_obj["client_id"] = g_node_state.clients[i].client_id;
                client_obj["state"] = "CLIENT_STATE_AUTHENTICATED"; // Simplified for demo
                client_obj["is_web_client"] = g_node_state.clients[i].is_web_client;
                client_obj["last_activity"] = g_node_state.clients[i].last_activity;
                client_obj["public_key"] = (g_node_state.clients[i].public_key != nullptr);
                
                // Add state string based on actual state
                switch (g_node_state.clients[i].state) {
                    case CLIENT_STATE_CONNECTING:
                        client_obj["state"] = "CLIENT_STATE_CONNECTING";
                        break;
                    case CLIENT_STATE_HANDSHAKING:
                        client_obj["state"] = "CLIENT_STATE_HANDSHAKING";
                        break;
                    case CLIENT_STATE_AUTHENTICATED:
                        client_obj["state"] = "CLIENT_STATE_AUTHENTICATED";
                        break;
                    default:
                        client_obj["state"] = "CLIENT_STATE_DISCONNECTED";
                        break;
                }
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    String response_str;
    serializeJson(response, response_str);
    client->text(response_str);
}

void web_server_notify_client_change(void) {
    // Notify WebSocket clients
    if (xSemaphoreTake(g_web_clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_WEB_CLIENTS; i++) {
            if (g_web_clients[i].ws_client && g_web_clients[i].authenticated) {
                DynamicJsonDocument notification(256);
                notification["type"] = "client_update";
                
                String notification_str;
                serializeJson(notification, notification_str);
                g_web_clients[i].ws_client->text(notification_str);
            }
        }
        xSemaphoreGive(g_web_clients_mutex);
    }
    
    // For polling clients, we just set a flag that will be picked up in the next poll
    // This is handled by the status endpoint
}

// User Agent Detection
bool is_blackberry_os10(const String& user_agent) {
    return user_agent.indexOf("BlackBerry") != -1 && user_agent.indexOf("BB10") != -1;
}

// Polling Client Management
polling_client_t* find_polling_client_by_session(const String& session_id) {
    if (xSemaphoreTake(g_polling_clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_POLLING_CLIENTS; i++) {
            if (g_polling_clients[i].session_id == session_id) {
                xSemaphoreGive(g_polling_clients_mutex);
                return &g_polling_clients[i];
            }
        }
        xSemaphoreGive(g_polling_clients_mutex);
    }
    return nullptr;
}

esp_err_t add_polling_client(const String& session_id, polling_client_t** client) {
    if (xSemaphoreTake(g_polling_clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        // Find empty slot
        for (int i = 0; i < HIMITSU_MAX_POLLING_CLIENTS; i++) {
            if (g_polling_clients[i].session_id.isEmpty()) {
                g_polling_clients[i].session_id = session_id;
                g_polling_clients[i].authenticated = false;
                g_polling_clients[i].last_activity = millis();
                g_polling_clients[i].himitsu_client = nullptr;
                
                *client = &g_polling_clients[i];
                xSemaphoreGive(g_polling_clients_mutex);
                return ESP_OK;
            }
        }
        xSemaphoreGive(g_polling_clients_mutex);
    }
    return ESP_ERR_NO_MEM;
}

void remove_polling_client(polling_client_t* client) {
    if (!client) return;
    
    if (xSemaphoreTake(g_polling_clients_mutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
        if (client->himitsu_client) {
            client_remove(client->himitsu_client);
        }
        
        client->session_id = "";
        client->authenticated = false;
        client->last_activity = 0;
        client->himitsu_client = nullptr;
        client->client_id = "";
        
        xSemaphoreGive(g_polling_clients_mutex);
    }
}

void cleanup_idle_polling_clients(void) {
    unsigned long now = millis();
    const unsigned long timeout = 30000; // 30 seconds timeout
    
    if (xSemaphoreTake(g_polling_clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_POLLING_CLIENTS; i++) {
            if (!g_polling_clients[i].session_id.isEmpty() && 
                (now - g_polling_clients[i].last_activity) > timeout) {
                Serial.printf("[%s] Cleaning up idle polling client: %s\n", 
                             WEB_TAG, g_polling_clients[i].session_id.c_str());
                
                if (g_polling_clients[i].himitsu_client) {
                    client_remove(g_polling_clients[i].himitsu_client);
                }
                
                g_polling_clients[i].session_id = "";
                g_polling_clients[i].authenticated = false;
                g_polling_clients[i].last_activity = 0;
                g_polling_clients[i].himitsu_client = nullptr;
                g_polling_clients[i].client_id = "";
            }
        }
        xSemaphoreGive(g_polling_clients_mutex);
    }
}

void handle_polling_get_clients(AsyncWebServerRequest* request) {
    if (!request->hasParam("session_id")) {
        request->send(400, "application/json", "{\"error\":\"Session ID required\"}");
        return;
    }
    
    String session_id = request->getParam("session_id")->value();
    polling_client_t* client = find_polling_client_by_session(session_id);
    
    if (!client || !client->authenticated) {
        request->send(401, "application/json", "{\"error\":\"Invalid or expired session\"}");
        return;
    }
    
    // Update last activity
    client->last_activity = millis();
    
    Serial.printf("[%s] Client list requested by polling client: %s\n", WEB_TAG, session_id.c_str());
    
    // Create response with client list (same logic as WebSocket version)
    DynamicJsonDocument response(2048);
    response["type"] = "client_list";
    JsonArray clients_array = response.createNestedArray("clients");
    
    // Get client information from node state  
    if (xSemaphoreTake(g_node_state.clients_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        for (int i = 0; i < HIMITSU_MAX_CLIENTS; i++) {
            if (g_node_state.clients[i].in_use) {
                JsonObject client_obj = clients_array.createNestedObject();
                client_obj["client_id"] = g_node_state.clients[i].client_id;
                client_obj["state"] = "CLIENT_STATE_AUTHENTICATED"; // Simplified for demo
                client_obj["is_web_client"] = g_node_state.clients[i].is_web_client;
                client_obj["last_activity"] = g_node_state.clients[i].last_activity;
                client_obj["public_key"] = (g_node_state.clients[i].public_key != nullptr);
                
                // Add state string based on actual state
                switch (g_node_state.clients[i].state) {
                    case CLIENT_STATE_CONNECTING:
                        client_obj["state"] = "CLIENT_STATE_CONNECTING";
                        break;
                    case CLIENT_STATE_HANDSHAKING:
                        client_obj["state"] = "CLIENT_STATE_HANDSHAKING";
                        break;
                    case CLIENT_STATE_AUTHENTICATED:
                        client_obj["state"] = "CLIENT_STATE_AUTHENTICATED";
                        break;
                    default:
                        client_obj["state"] = "CLIENT_STATE_DISCONNECTED";
                        break;
                }
            }
        }
        xSemaphoreGive(g_node_state.clients_mutex);
    }
    
    String response_str;
    serializeJson(response, response_str);
    request->send(200, "application/json", response_str);
}

void handle_polling_status(AsyncWebServerRequest* request) {
    if (!request->hasParam("session_id")) {
        request->send(400, "application/json", "{\"error\":\"Session ID required\"}");
        return;
    }
    
    String session_id = request->getParam("session_id")->value();
    polling_client_t* client = find_polling_client_by_session(session_id);
    
    if (!client || !client->authenticated) {
        request->send(200, "application/json", "{\"status\":\"disconnected\"}");
        return;
    }
    
    // Update last activity
    client->last_activity = millis();
    
    // Simple status response - in a real implementation, you'd track updates
    DynamicJsonDocument response(256);
    response["status"] = "connected";
    response["client_update"] = false; // Could be enhanced to track actual updates
    
    String response_str;
    serializeJson(response, response_str);
    request->send(200, "application/json", response_str);
}
