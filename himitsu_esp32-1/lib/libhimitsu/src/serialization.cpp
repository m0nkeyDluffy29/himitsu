/**
 * @file serialization.c
 * @brief Message serialization implementation for ESP32
 * 
 * This file implements JSON message serialization and deserialization
 * using the cJSON library included with ESP-IDF.
 */

#include <himitsu/serialization.h>
#include <esp_log.h>
#include <cJSON.h>
#include <string.h>
#include <stdlib.h>

static const char* SERIAL_TAG = "HIMITSU_SERIAL";

/**
 * @brief Serialize a message structure to JSON string
 */
himitsu_error_t himitsu_serialize_message(const himitsu_message_t* message,
                                         char** json_string)
{
    if (!message || !json_string) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(SERIAL_TAG, "Serializing message to JSON");
    
    cJSON* json = cJSON_CreateObject();
    if (!json) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    // Add message fields to JSON
    if (message->type) {
        cJSON_AddStringToObject(json, "type", message->type);
    }
    if (message->to) {
        cJSON_AddStringToObject(json, "to", message->to);
    }
    if (message->from) {
        cJSON_AddStringToObject(json, "from", message->from);
    }
    if (message->payload) {
        cJSON_AddStringToObject(json, "payload", message->payload);
    }
    if (message->signature) {
        cJSON_AddStringToObject(json, "signature", message->signature);
    }
    if (message->timestamp) {
        cJSON_AddStringToObject(json, "timestamp", message->timestamp);
    }
    if (message->message_id) {
        cJSON_AddStringToObject(json, "message_id", message->message_id);
    }
    
    // Convert to string
    *json_string = cJSON_Print(json);
    cJSON_Delete(json);
    
    if (!*json_string) {
        return HIMITSU_ERROR_SERIALIZATION_FAILED;
    }
    
    ESP_LOGD(SERIAL_TAG, "Message serialized successfully");
    return HIMITSU_SUCCESS;
}

/**
 * @brief Deserialize a JSON string to message structure
 */
himitsu_error_t himitsu_deserialize_message(const char* json_string,
                                           himitsu_message_t** message)
{
    if (!json_string || !message) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(SERIAL_TAG, "Deserializing JSON to message");
    
    cJSON* json = cJSON_Parse(json_string);
    if (!json) {
        return HIMITSU_ERROR_SERIALIZATION_FAILED;
    }
    
    himitsu_message_t* msg = (himitsu_message_t*)malloc(sizeof(himitsu_message_t));
    if (!msg) {
        cJSON_Delete(json);
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    memset(msg, 0, sizeof(himitsu_message_t));
    
    // Extract fields from JSON
    cJSON* item;
    
    item = cJSON_GetObjectItem(json, "type");
    if (item && cJSON_IsString(item)) {
        msg->type = strdup(cJSON_GetStringValue(item));
    }
    
    item = cJSON_GetObjectItem(json, "to");
    if (item && cJSON_IsString(item)) {
        msg->to = strdup(cJSON_GetStringValue(item));
    }
    
    item = cJSON_GetObjectItem(json, "from");
    if (item && cJSON_IsString(item)) {
        msg->from = strdup(cJSON_GetStringValue(item));
    }
    
    item = cJSON_GetObjectItem(json, "payload");
    if (item && cJSON_IsString(item)) {
        msg->payload = strdup(cJSON_GetStringValue(item));
    }
    
    item = cJSON_GetObjectItem(json, "signature");
    if (item && cJSON_IsString(item)) {
        msg->signature = strdup(cJSON_GetStringValue(item));
    }
    
    item = cJSON_GetObjectItem(json, "timestamp");
    if (item && cJSON_IsString(item)) {
        msg->timestamp = strdup(cJSON_GetStringValue(item));
    }
    
    item = cJSON_GetObjectItem(json, "message_id");
    if (item && cJSON_IsString(item)) {
        msg->message_id = strdup(cJSON_GetStringValue(item));
    }
    
    cJSON_Delete(json);
    *message = msg;
    
    ESP_LOGD(SERIAL_TAG, "Message deserialized successfully");
    return HIMITSU_SUCCESS;
}

/**
 * @brief Create a new message structure
 */
himitsu_error_t himitsu_message_create(himitsu_message_t** message)
{
    if (!message) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    himitsu_message_t* msg = (himitsu_message_t*)malloc(sizeof(himitsu_message_t));
    if (!msg) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    memset(msg, 0, sizeof(himitsu_message_t));
    *message = msg;
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Free a message structure and all its fields
 */
void himitsu_message_free(himitsu_message_t* message)
{
    if (!message) {
        return;
    }
    
    if (message->type) free(message->type);
    if (message->to) free(message->to);
    if (message->from) free(message->from);
    if (message->payload) free(message->payload);
    if (message->signature) free(message->signature);
    if (message->timestamp) free(message->timestamp);
    if (message->message_id) free(message->message_id);
    
    free(message);
}

/**
 * @brief Set a field in the message structure
 */
himitsu_error_t himitsu_message_set_field(himitsu_message_t* message,
                                         const char* field,
                                         const char* value)
{
    if (!message || !field) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    char** target_field = NULL;
    
    if (strcmp(field, "type") == 0) {
        target_field = &message->type;
    } else if (strcmp(field, "to") == 0) {
        target_field = &message->to;
    } else if (strcmp(field, "from") == 0) {
        target_field = &message->from;
    } else if (strcmp(field, "payload") == 0) {
        target_field = &message->payload;
    } else if (strcmp(field, "signature") == 0) {
        target_field = &message->signature;
    } else if (strcmp(field, "timestamp") == 0) {
        target_field = &message->timestamp;
    } else if (strcmp(field, "message_id") == 0) {
        target_field = &message->message_id;
    } else {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    // Free existing value
    if (*target_field) {
        free(*target_field);
        *target_field = NULL;
    }
    
    // Set new value
    if (value) {
        *target_field = strdup(value);
        if (!*target_field) {
            return HIMITSU_ERROR_MEMORY_ALLOCATION;
        }
    }
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Get a field from the message structure
 */
himitsu_error_t himitsu_message_get_field(const himitsu_message_t* message,
                                         const char* field,
                                         const char** value)
{
    if (!message || !field || !value) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    *value = NULL;
    
    if (strcmp(field, "type") == 0) {
        *value = message->type;
    } else if (strcmp(field, "to") == 0) {
        *value = message->to;
    } else if (strcmp(field, "from") == 0) {
        *value = message->from;
    } else if (strcmp(field, "payload") == 0) {
        *value = message->payload;
    } else if (strcmp(field, "signature") == 0) {
        *value = message->signature;
    } else if (strcmp(field, "timestamp") == 0) {
        *value = message->timestamp;
    } else if (strcmp(field, "message_id") == 0) {
        *value = message->message_id;
    } else {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Validate message structure
 */
himitsu_error_t himitsu_message_validate(const himitsu_message_t* message)
{
    if (!message) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    // Basic validation - type is required
    if (!message->type || strlen(message->type) == 0) {
        return HIMITSU_ERROR_INVALID_MESSAGE;
    }
    
    // Additional validation can be added here based on message type
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Destroy message and free all associated memory
 */
void himitsu_message_destroy(himitsu_message_t* message)
{
    himitsu_message_free(message);
}

/**
 * @brief Parse newline-delimited JSON stream
 */
himitsu_error_t himitsu_parse_json_stream(const char* json_stream,
                                         himitsu_message_t*** messages,
                                         size_t* message_count)
{
    if (!json_stream || !messages || !message_count) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(SERIAL_TAG, "Parsing JSON stream");
    
    *messages = NULL;
    *message_count = 0;
    
    // Count newlines to estimate message count
    size_t estimated_count = 1;
    const char* p = json_stream;
    while ((p = strchr(p, '\n')) != NULL) {
        estimated_count++;
        p++;
    }
    
    // Allocate array for messages
    himitsu_message_t** msg_array = (himitsu_message_t**)malloc(sizeof(himitsu_message_t*) * estimated_count);
    if (!msg_array) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    // Parse each line
    char* stream_copy = strdup(json_stream);
    if (!stream_copy) {
        free(msg_array);
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    size_t actual_count = 0;
    char* line = strtok(stream_copy, "\n");
    
    while (line && actual_count < estimated_count) {
        // Skip empty lines
        if (strlen(line) == 0) {
            line = strtok(NULL, "\n");
            continue;
        }
        
        himitsu_message_t* msg = NULL;
        himitsu_error_t result = himitsu_deserialize_message(line, &msg);
        
        if (result == HIMITSU_SUCCESS) {
            msg_array[actual_count++] = msg;
        } else {
            ESP_LOGW(SERIAL_TAG, "Failed to parse JSON line: %s", line);
        }
        
        line = strtok(NULL, "\n");
    }
    
    free(stream_copy);
    
    if (actual_count == 0) {
        free(msg_array);
        return HIMITSU_ERROR_SERIALIZATION_FAILED;
    }
    
    *messages = msg_array;
    *message_count = actual_count;
    
    ESP_LOGD(SERIAL_TAG, "Parsed %zu messages from JSON stream", actual_count);
    return HIMITSU_SUCCESS;
}
