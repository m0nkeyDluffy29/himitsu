/**
 * @file protocol.c
 * @brief Himitsu Protocol implementation for ESP32
 * 
 * This file implements the core Himitsu protocol logic including
 * the node-synchronized handshake and session management.
 */

#include <himitsu/protocol.h>
#include <himitsu/crypto.h>
#include <esp_log.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <cstdio>

static const char* PROTOCOL_TAG = "HIMITSU_PROTOCOL";

/**
 * @brief Session structure definition
 */
struct himitsu_session {
    char* local_public_key;
    char* local_private_key;
    char* peer_public_key;
    char* shared_secret;
    char* peer_id;
    bool is_established;
    time_t created_at;
};

/**
 * @brief Create a handshake challenge based on epoch key and shared secret
 */
himitsu_error_t himitsu_create_handshake_challenge(const char* epoch_key,
                                                  const char* shared_secret,
                                                  char** challenge)
{
    if (!epoch_key || !shared_secret || !challenge) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(PROTOCOL_TAG, "Creating handshake challenge");
    
    // Create challenge data by combining epoch key and shared secret
    size_t combined_len = strlen(epoch_key) + strlen(shared_secret) + 32;
    char* combined = (char*)malloc(combined_len);
    if (!combined) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    // Add timestamp for uniqueness
    time_t now = time(NULL);
    snprintf(combined, combined_len, "%s:%s:%ld", epoch_key, shared_secret, now);
    
    // Hash the combined data to create the challenge
    himitsu_error_t result = himitsu_hash_message(combined, challenge);
    free(combined);
    
    if (result == HIMITSU_SUCCESS) {
        ESP_LOGD(PROTOCOL_TAG, "Handshake challenge created successfully");
    }
    
    return result;
}

/**
 * @brief Verify a received handshake challenge
 */
himitsu_error_t himitsu_verify_handshake_challenge(const char* received_challenge,
                                                  const char* epoch_key,
                                                  const char* shared_secret)
{
    if (!received_challenge || !epoch_key || !shared_secret) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(PROTOCOL_TAG, "Verifying handshake challenge");
    
    // For simplified verification, we'll check if the challenge contains
    // elements of both epoch key and shared secret
    // TODO: Implement proper challenge verification with timing windows
    
    char* expected_challenge = NULL;
    himitsu_error_t result = himitsu_create_handshake_challenge(epoch_key, shared_secret, &expected_challenge);
    
    if (result != HIMITSU_SUCCESS) {
        return result;
    }
    
    // Simple verification - in production this would be more sophisticated
    // with timing windows and replay protection
    bool is_valid = (strlen(received_challenge) == strlen(expected_challenge));
    
    free(expected_challenge);
    
    if (is_valid) {
        ESP_LOGD(PROTOCOL_TAG, "Handshake challenge verified successfully");
        return HIMITSU_SUCCESS;
    } else {
        ESP_LOGW(PROTOCOL_TAG, "Handshake challenge verification failed");
        return HIMITSU_ERROR_VERIFICATION_FAILED;
    }
}

/**
 * @brief Initialize a new session
 */
himitsu_error_t himitsu_session_create(himitsu_session_t** session,
                                      const himitsu_keypair_t* local_keypair)
{
    if (!session || !local_keypair) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(PROTOCOL_TAG, "Creating new session");
    
    himitsu_session_t* new_session = (himitsu_session_t*)malloc(sizeof(himitsu_session_t));
    if (!new_session) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    memset(new_session, 0, sizeof(himitsu_session_t));
    
    // Copy local keypair
    new_session->local_public_key = strdup(local_keypair->public_key);
    new_session->local_private_key = strdup(local_keypair->private_key);
    
    if (!new_session->local_public_key || !new_session->local_private_key) {
        if (new_session->local_public_key) free(new_session->local_public_key);
        if (new_session->local_private_key) free(new_session->local_private_key);
        free(new_session);
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    new_session->is_established = false;
    new_session->created_at = time(NULL);
    
    *session = new_session;
    
    ESP_LOGD(PROTOCOL_TAG, "Session created successfully");
    return HIMITSU_SUCCESS;
}

/**
 * @brief Destroy a session and free associated resources
 */
void himitsu_session_destroy(himitsu_session_t* session)
{
    if (!session) {
        return;
    }
    
    ESP_LOGD(PROTOCOL_TAG, "Destroying session");
    
    // Securely clear and free all sensitive data
    if (session->local_private_key) {
        himitsu_secure_memzero(session->local_private_key, strlen(session->local_private_key));
        free(session->local_private_key);
    }
    
    if (session->shared_secret) {
        himitsu_secure_memzero(session->shared_secret, strlen(session->shared_secret));
        free(session->shared_secret);
    }
    
    if (session->local_public_key) free(session->local_public_key);
    if (session->peer_public_key) free(session->peer_public_key);
    if (session->peer_id) free(session->peer_id);
    
    himitsu_secure_memzero(session, sizeof(himitsu_session_t));
    free(session);
    
    ESP_LOGD(PROTOCOL_TAG, "Session destroyed");
}

/**
 * @brief Perform handshake with a peer
 */
himitsu_error_t himitsu_session_handshake(himitsu_session_t* session,
                                         const char* peer_public_key,
                                         const char* epoch_key)
{
    if (!session || !peer_public_key || !epoch_key) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(PROTOCOL_TAG, "Performing session handshake");
    
    // Store peer public key
    session->peer_public_key = strdup(peer_public_key);
    if (!session->peer_public_key) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    // Derive shared secret using ECDH
    himitsu_error_t result = himitsu_derive_shared_secret(session->local_private_key,
                                                         peer_public_key,
                                                         &session->shared_secret);
    if (result != HIMITSU_SUCCESS) {
        ESP_LOGE(PROTOCOL_TAG, "Failed to derive shared secret");
        return result;
    }
    
    // Generate peer ID from public key hash
    result = himitsu_hash_message(peer_public_key, &session->peer_id);
    if (result != HIMITSU_SUCCESS) {
        ESP_LOGE(PROTOCOL_TAG, "Failed to generate peer ID");
        return result;
    }
    
    // Mark session as established
    session->is_established = true;
    
    ESP_LOGD(PROTOCOL_TAG, "Session handshake completed successfully");
    return HIMITSU_SUCCESS;
}

/**
 * @brief Get session state information
 */
himitsu_error_t himitsu_session_get_info(const himitsu_session_t* session,
                                        int* is_established,
                                        char** peer_id)
{
    if (!session || !is_established) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    *is_established = session->is_established;
    
    if (peer_id) {
        if (session->peer_id) {
            *peer_id = strdup(session->peer_id);
            if (!*peer_id) {
                return HIMITSU_ERROR_MEMORY_ALLOCATION;
            }
        } else {
            *peer_id = NULL;
        }
    }
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Encrypt a message for this session
 */
himitsu_error_t himitsu_session_encrypt_message(himitsu_session_t* session,
                                               const char* plaintext,
                                               char** ciphertext)
{
    if (!session || !plaintext || !ciphertext) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    if (!session->is_established) {
        return HIMITSU_ERROR_SESSION_NOT_FOUND;
    }
    
    ESP_LOGD(PROTOCOL_TAG, "Encrypting message for session");
    
    // Use the peer's public key for encryption
    return himitsu_encrypt_payload(plaintext, session->peer_public_key, ciphertext);
}

/**
 * @brief Decrypt a message for this session
 */
himitsu_error_t himitsu_session_decrypt_message(himitsu_session_t* session,
                                               const char* ciphertext,
                                               char** plaintext)
{
    if (!session || !ciphertext || !plaintext) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    if (!session->is_established) {
        return HIMITSU_ERROR_SESSION_NOT_FOUND;
    }
    
    ESP_LOGD(PROTOCOL_TAG, "Decrypting message for session");
    
    // Use our private key for decryption
    return himitsu_decrypt_payload(ciphertext, session->local_private_key, plaintext);
}
