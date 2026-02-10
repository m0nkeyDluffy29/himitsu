/**
 * @file wifi_manager.c
 * @brief Wi-Fi Access Point Manager for ESP32 Himitsu Node
 * 
 * This module is responsible for initializing the ESP32 in Access Point (AP) mode.
 * The AP creates a local network that clients can connect to and then communicate
 * with the Himitsu node via TCP connections.
 * 
 * Features:
 * - Creates a Wi-Fi Access Point with configurable SSID and password
 * - Handles Wi-Fi events and connection state
 * - Configures DHCP server for client IP assignment
 * - Provides status monitoring and logging
 */

#include "esp32_node.h"

static const char* WIFI_TAG = "WIFI_AP";

/**
 * @brief Wi-Fi event handler (simplified for Arduino framework)
 * 
 * Note: Arduino WiFi library handles events internally, this is a stub
 */
void wifi_event_handler(void* arg, esp_event_base_t event_base, 
                       int32_t event_id, void* event_data)
{
    // Arduino framework handles WiFi events internally
    // This function is kept for compatibility but is not actively used
}

/**
 * @brief Configure and start Wi-Fi Access Point with optimizations
 */
esp_err_t wifi_init_ap(void)
{
    Serial.printf("[%s] Initializing Wi-Fi Access Point with optimizations...\n", WIFI_TAG);
    
    // WiFi power and performance optimizations for Arduino framework
    WiFi.setTxPower(WIFI_POWER_19_5dBm);  // Optimize for indoor use
    
    // Note: Arduino framework doesn't expose esp_wifi_set_ps and esp_wifi_set_bandwidth
    // These optimizations would require ESP-IDF framework instead
    
    // Configure Access Point with Arduino WiFi library
    bool success = WiFi.softAP(HIMITSU_WIFI_SSID, HIMITSU_WIFI_PASSWORD, HIMITSU_WIFI_CHANNEL, 0, HIMITSU_MAX_STA_CONN);
    
    if (!success) {
        Serial.printf("[%s] Failed to start Access Point\n", WIFI_TAG);
        return ESP_FAIL;
    }
    
    // Get AP IP info
    IPAddress ip = WiFi.softAPIP();
    
    Serial.printf("[%s] Wi-Fi Access Point configuration:\n", WIFI_TAG);
    Serial.printf("[%s]   SSID: %s\n", WIFI_TAG, HIMITSU_WIFI_SSID);
    Serial.printf("[%s]   Password: %s\n", WIFI_TAG, strlen(HIMITSU_WIFI_PASSWORD) > 0 ? "***" : "(open)");
    Serial.printf("[%s]   Channel: %d\n", WIFI_TAG, HIMITSU_WIFI_CHANNEL);
    Serial.printf("[%s]   Max connections: %d\n", WIFI_TAG, HIMITSU_MAX_STA_CONN);
    Serial.printf("[%s]   IP Address: %s\n", WIFI_TAG, ip.toString().c_str());
    
    Serial.printf("[%s] Wi-Fi Access Point started successfully\n", WIFI_TAG);
    
    return ESP_OK;
}

/**
 * @brief Get current Wi-Fi AP status information
 */
esp_err_t wifi_get_ap_info(wifi_ap_record_t* ap_info, uint16_t* sta_count)
{
    if (!ap_info || !sta_count) {
        return ESP_ERR_INVALID_ARG;
    }
    
    // Fill AP record structure with Arduino WiFi library info
    memset(ap_info, 0, sizeof(wifi_ap_record_t));
    strcpy((char*)ap_info->ssid, HIMITSU_WIFI_SSID);
    ap_info->primary = HIMITSU_WIFI_CHANNEL;
    ap_info->authmode = (strlen(HIMITSU_WIFI_PASSWORD) > 0) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    
    // Get connected station count (Arduino WiFi library)
    *sta_count = WiFi.softAPgetStationNum();
    
    return ESP_OK;
}

/**
 * @brief Stop Wi-Fi Access Point
 */
esp_err_t wifi_stop_ap(void)
{
    Serial.printf("[%s] Stopping Wi-Fi Access Point...\n", WIFI_TAG);
    
    bool success = WiFi.softAPdisconnect(true);
    
    if (!success) {
        Serial.printf("[%s] Failed to stop Wi-Fi Access Point\n", WIFI_TAG);
        return ESP_FAIL;
    }
    
    Serial.printf("[%s] Wi-Fi Access Point stopped\n", WIFI_TAG);
    return ESP_OK;
}
