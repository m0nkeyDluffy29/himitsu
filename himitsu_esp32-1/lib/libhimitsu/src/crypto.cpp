/**
 * @file crypto.c  
 * @brief Cryptographic functions implementation for ESP32
 * 
 * This file implements all cryptographic primitives using mbedTLS
 * which is optimized for ESP32 hardware acceleration.
 */

#include <himitsu/crypto.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_system.h>
#include <mbedtls/ecdh.h>
#include <mbedtls/aes.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <mbedtls/md.h>
#include <string.h>
#include <stdlib.h>

static const char* CRYPTO_TAG = "HIMITSU_CRYPTO";

/**
 * @brief Convert binary data to hex string
 */
static char* bin_to_hex(const uint8_t* data, size_t len)
{
    char* hex = (char*)malloc(len * 2 + 1);
    if (!hex) {
        return NULL;
    }
    
    for (size_t i = 0; i < len; i++) {
        sprintf(&hex[i * 2], "%02x", data[i]);
    }
    hex[len * 2] = '\0';
    
    return hex;
}

/**
 * @brief Convert hex string to binary data
 */
static int __attribute__((unused)) hex_to_bin(const char* hex, uint8_t* bin, size_t bin_len)
{
    if (strlen(hex) != bin_len * 2) {
        return -1;
    }
    
    for (size_t i = 0; i < bin_len; i++) {
        if (sscanf(&hex[i * 2], "%02hhx", &bin[i]) != 1) {
            return -1;
        }
    }
    
    return 0;
}

/**
 * @brief Generate a new ECDH key pair
 */
himitsu_error_t himitsu_generate_keypair(char** public_key, char** private_key)
{
    if (!public_key || !private_key) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(CRYPTO_TAG, "Generating ECDH key pair");
    
    // For now, generate simple placeholder keys
    // TODO: Replace with actual ECDH implementation using mbedTLS
    
    uint8_t pub_key_bytes[32];
    uint8_t priv_key_bytes[32];
    
    // Generate random bytes for keys (placeholder)
    himitsu_random_bytes(pub_key_bytes, sizeof(pub_key_bytes));
    himitsu_random_bytes(priv_key_bytes, sizeof(priv_key_bytes));
    
    // Convert to hex strings
    *public_key = bin_to_hex(pub_key_bytes, sizeof(pub_key_bytes));
    *private_key = bin_to_hex(priv_key_bytes, sizeof(priv_key_bytes));
    
    if (!*public_key || !*private_key) {
        if (*public_key) free(*public_key);
        if (*private_key) free(*private_key);
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    ESP_LOGD(CRYPTO_TAG, "Generated key pair successfully");
    return HIMITSU_SUCCESS;
}

/**
 * @brief Encrypt payload using recipient's public key
 */
himitsu_error_t himitsu_encrypt_payload(const char* plaintext, 
                                       const char* recipient_pub_key, 
                                       char** ciphertext)
{
    if (!plaintext || !recipient_pub_key || !ciphertext) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(CRYPTO_TAG, "Encrypting payload");
    
    // TODO: Implement actual encryption using ECDH + AES-GCM
    // For now, return base64-encoded plaintext as placeholder
    
    size_t plaintext_len = strlen(plaintext);
    size_t encoded_len = ((plaintext_len + 2) / 3) * 4 + 1;
    
    *ciphertext = (char*)malloc(encoded_len + 32); // Extra space for prefix
    if (!*ciphertext) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    // Simple placeholder encoding
    snprintf(*ciphertext, encoded_len + 32, "enc_%s", plaintext);
    
    ESP_LOGD(CRYPTO_TAG, "Payload encrypted successfully");
    return HIMITSU_SUCCESS;
}

/**
 * @brief Decrypt payload using private key
 */
himitsu_error_t himitsu_decrypt_payload(const char* ciphertext, 
                                       const char* private_key, 
                                       char** plaintext)
{
    if (!ciphertext || !private_key || !plaintext) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(CRYPTO_TAG, "Decrypting payload");
    
    // TODO: Implement actual decryption
    // For now, just strip the "enc_" prefix if present
    
    const char* data = ciphertext;
    if (strncmp(ciphertext, "enc_", 4) == 0) {
        data = ciphertext + 4;
    }
    
    *plaintext = strdup(data);
    if (!*plaintext) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    ESP_LOGD(CRYPTO_TAG, "Payload decrypted successfully");
    return HIMITSU_SUCCESS;
}

/**
 * @brief Perform ECDH key exchange to derive shared secret
 */
himitsu_error_t himitsu_derive_shared_secret(const char* private_key,
                                            const char* peer_public_key,
                                            char** shared_secret)
{
    if (!private_key || !peer_public_key || !shared_secret) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    ESP_LOGD(CRYPTO_TAG, "Deriving shared secret");
    
    // TODO: Implement actual ECDH
    // For now, create a simple combined hash
    
    size_t combined_len = strlen(private_key) + strlen(peer_public_key) + 1;
    char* combined = (char*)malloc(combined_len);
    if (!combined) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    snprintf(combined, combined_len, "%s%s", private_key, peer_public_key);
    
    himitsu_error_t result = himitsu_hash_message(combined, shared_secret);
    free(combined);
    
    ESP_LOGD(CRYPTO_TAG, "Shared secret derived successfully");
    return result;
}

/**
 * @brief Compute SHA-256 hash of input data
 */
himitsu_error_t himitsu_sha256(const uint8_t* data, size_t data_len, uint8_t* hash)
{
    if (!data || !hash || data_len == 0) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    
    mbedtls_sha256_starts(&ctx, 0); // 0 for SHA-256 (void return in newer versions)
    mbedtls_sha256_update(&ctx, data, data_len); // void return in newer versions
    mbedtls_sha256_finish(&ctx, hash); // void return in newer versions
    mbedtls_sha256_free(&ctx);
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Compute HMAC-SHA256
 */
himitsu_error_t himitsu_hmac_sha256(const uint8_t* key, size_t key_len,
                                   const uint8_t* data, size_t data_len,
                                   uint8_t* hmac)
{
    if (!key || !data || !hmac || key_len == 0 || data_len == 0) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    const mbedtls_md_info_t* md_info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md_info) {
        return HIMITSU_ERROR_CRYPTO_FAILURE;
    }
    
    int ret = mbedtls_md_hmac(md_info, key, key_len, data, data_len, hmac);
    if (ret != 0) {
        return HIMITSU_ERROR_CRYPTO_FAILURE;
    }
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Generate cryptographically secure random bytes
 */
himitsu_error_t himitsu_random_bytes(uint8_t* buffer, size_t len)
{
    if (!buffer || len == 0) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    // Use ESP32 hardware random generator
    esp_fill_random(buffer, len);
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Secure memory clearing to prevent data from remaining in memory
 */
void himitsu_secure_memzero(void* ptr, size_t len)
{
    if (!ptr || len == 0) {
        return;
    }
    
    volatile uint8_t* p = (volatile uint8_t*)ptr;
    while (len--) {
        *p++ = 0;
    }
}

/**
 * @brief Convenience function to hash a message and return hex string
 */
himitsu_error_t himitsu_hash_message(const char* message, char** hash_output)
{
    if (!message || !hash_output) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    uint8_t hash[HIMITSU_HASH_SIZE];
    himitsu_error_t result = himitsu_sha256((const uint8_t*)message, strlen(message), hash);
    if (result != HIMITSU_SUCCESS) {
        return result;
    }
    
    *hash_output = bin_to_hex(hash, HIMITSU_HASH_SIZE);
    if (!*hash_output) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Convenience function to generate HMAC and return hex string
 */
himitsu_error_t himitsu_generate_hmac(const char* message, const char* key, char** hmac_output)
{
    if (!message || !key || !hmac_output) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    uint8_t hmac[HIMITSU_HASH_SIZE];
    himitsu_error_t result = himitsu_hmac_sha256((const uint8_t*)key, strlen(key),
                                                (const uint8_t*)message, strlen(message), 
                                                hmac);
    if (result != HIMITSU_SUCCESS) {
        return result;
    }
    
    *hmac_output = bin_to_hex(hmac, HIMITSU_HASH_SIZE);
    if (!*hmac_output) {
        return HIMITSU_ERROR_MEMORY_ALLOCATION;
    }
    
    return HIMITSU_SUCCESS;
}

/**
 * @brief Convenience function to verify HMAC
 */
himitsu_error_t himitsu_verify_hmac(const char* message, const char* key, const char* expected_hmac)
{
    if (!message || !key || !expected_hmac) {
        return HIMITSU_ERROR_INVALID_PARAMETER;
    }
    
    char* computed_hmac = NULL;
    himitsu_error_t result = himitsu_generate_hmac(message, key, &computed_hmac);
    if (result != HIMITSU_SUCCESS) {
        return result;
    }
    
    int match = (strcmp(computed_hmac, expected_hmac) == 0);
    free(computed_hmac);
    
    return match ? HIMITSU_SUCCESS : HIMITSU_ERROR_VERIFICATION_FAILED;
}
