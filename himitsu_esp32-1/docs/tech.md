
````markdown
# **Technical Specification: The Himitsu Protocol**
**Version:** 2.0
**Datum:** Wednesday, September 10, 2025
**Origin:** Navi Mumbai, Maharashtra, India

---

## **0. High-Level Overview**

### **0.1. Project Vision 📜**
The purpose of this system is to create a **directed, secure communication network** that allows people to remain anonymous while still being able to speak freely. It is a response to the growing fear of centralized data and servers being open to scrutiny.

The nodes in this network are not servers; they are **gateways**. They create local, hidden, and ephemeral networks—digital sanctuaries where identity is valued and opinions are heard, but without the risk of snooping. This is a system built for user sovereignty.

### **0.2. System Architecture: The 'C Core' Model**
To ensure maximum portability, performance, and logical consistency, the entire system is built around a central, high-performance library written in C, named **`libhimitsu`**. This core library contains the "brain" of the communication protocol—all cryptography, message handling, and state logic.

This single, verified engine is then used by two different types of nodes:
1.  **High-Performance Nodes (Go):** Run on hardware like the Raspberry Pi, capable of handling hundreds of clients with robust TLS security.
2.  **Lightweight Nodes (C):** Run on microcontrollers like the ESP32, providing a portable, low-power gateway to the network.



### **0.3. Modes of Communication & Coexistence**
Nodes form the backbone of the Himitsu network. A user can connect their client application to any nearby node, whether it's a powerful Raspberry Pi in a community space or a portable ESP32 at a small gathering.

* **Interoperability:** Because both node types are built on the same `libhimitsu` core, they are perfectly interoperable. A message can originate from a client on an ESP32 node and be routed (in future mesh implementations) to a client on a Go node without issue.
* **Transport Layer Differences:** The primary difference is the transport security.
    * **Go Nodes (RPi):** Offer **TLS-secured** connections. This is the preferred mode, as it protects metadata and provides defense-in-depth.
    * **ESP32 Nodes:** Offer **raw TCP** connections. Security relies entirely on the client-side `libhimitsu` handshake and E2EE. This mode prioritizes accessibility and low resource usage.

Clients must be designed to handle both connection types.

---

## **Part 1: The Core C Library (`libhimitsu`)**

### **1.1. Introduction & Philosophy**
`libhimitsu` is the heart of the entire protocol. Written in portable C (C99), it is a self-contained library responsible for all security and protocol logic. This ensures that the most critical operations are performant, consistent, and can be audited from a single codebase.

### **1.2. Low-Level Architecture & Components**
`libhimitsu` is designed as a modular library with a clear C API.

* **Crypto Module:** Handles all cryptographic primitives.
    * **E2EE:** Uses a robust public-key cryptography scheme (e.g., ECDH for key exchange + AES-256-GCM for symmetric encryption).
    * **Hashing:** Uses SHA-256 for all hashing operations.
* **Protocol Module:** Implements the logic for the Node-Synchronized Handshake. It is responsible for creating and verifying challenges based on the pairwise secret and the node's Epoch Key.
* **Serialization Module:** Provides functions to convert the system's C `struct`s into the standard newline-delimited JSON format and back. This ensures all clients and nodes speak the exact same language.
* **Data Structures:** Defines the core data types for the protocol.
    ```c
    // Opaque structure for a user's session state
    typedef struct himitsu_session himitsu_session_t;

    // Standardized message structure
    typedef struct {
        char* type;
        char* to;
        char* from;
        // ... other fields as needed
        char* payload;
        char* signature; // Used for various purposes
    } himitsu_message_t;
    ```

### **1.3. API Specification (Illustrative Examples)**
The library will expose a clean C API. All functions will return an error code for robust handling.

```c
// Crypto Module
himitsu_error_t himitsu_generate_keypair(char** public_key, char** private_key);
himitsu_error_t himitsu_encrypt_payload(const char* plaintext, const char* recipient_pub_key, char** ciphertext);
himitsu_error_t himitsu_decrypt_payload(const char* ciphertext, const char* private_key, char** plaintext);

// Protocol Module
himitsu_error_t himitsu_create_handshake_challenge(const char* epoch_key, const char* shared_secret, char** challenge);
himitsu_error_t himitsu_verify_handshake_challenge(const char* received_challenge, const char* epoch_key, const char* shared_secret);

// Serialization Module
himitsu_error_t himitsu_serialize_message(const himitsu_message_t* message, char** json_string);
himitsu_error_t himitsu_deserialize_message(const char* json_string, himitsu_message_t** message);
````

### **1.4. Development Plan & Phases**

1.  **Phase 1: Cryptography & Serialization:** Implement and rigorously test all core cryptographic functions and the JSON serialization/deserialization logic. Use a known-good crypto library (like libsodium or a carefully selected subset of OpenSSL/mbedTLS).
2.  **Phase 2: Protocol Logic:** Implement the full Node-Synchronized Handshake protocol logic. Test this in isolation using mock data.
3.  **Phase 3: API Finalization & Documentation:** Finalize the public API, write comprehensive documentation for every function, and create example usage snippets.
4.  **Phase 4: Hardening & Auditing:** Perform static analysis, fuzzing, and a thorough code review focused on security, especially memory management.

-----

## **Part 2: The Go Node (`himitsu-go` on Raspberry Pi)**

### **2.1. Introduction & Role**

`himitsu-go` is the high-performance node implementation. It leverages Go's powerful concurrency model and the Raspberry Pi's hardware to serve a large number of clients simultaneously, providing the most secure and robust gateway to the Himitsu network.

### **2.2. High-Level Architecture**

The Go application is built in layers, with Go handling the high-level networking and concurrency while deferring to `libhimitsu` for the core protocol logic via `cgo`.

1.  **Networking Layer:** Listens for incoming TCP connections and immediately wraps them in a TLS tunnel using a self-signed certificate.
2.  **Concurrency Manager:** Spawns a new goroutine for each connected client. This allows the node to handle hundreds of clients efficiently without blocking.
3.  **Application Logic:** Manages the overall state of the node, including the client directory, public key registry, and the rotating Epoch Key.
4.  **CGO Bridge:** A dedicated Go package that provides clean, idiomatic Go wrappers around the C functions in `libhimitsu`.

### **2.3. Low-Level Implementation Details**

  * **Networking:** The main function will use `net.Listen` and `tls.NewListener` to start the server. Each client connection (`net.Conn`) is passed to a handler goroutine.
  * **Concurrency:** A typical handler looks like `func handleClient(conn net.Conn) { ... }`. Client state will be managed using concurrent-safe maps (e.g., `map[string]*Client` protected by a `sync.RWMutex`).
  * **CGO Bridge Example:**
    ```go
    // #cgo CFLAGS: -I/path/to/libhimitsu/include
    // #cgo LDFLAGS: -L/path/to/libhimitsu/lib -lhimitsu
    // #include <himitsu.h>
    import "C"
    import "unsafe"

    func createChallenge(epochKey, sharedSecret string) (string, error) {
        cEpochKey := C.CString(epochKey)
        defer C.free(unsafe.Pointer(cEpochKey))
        // ... (similar for sharedSecret)

        var cChallenge *C.char
        errCode := C.himitsu_create_handshake_challenge(cEpochKey, cSharedSecret, &cChallenge)
        if errCode != C.HIMITSU_OK {
            return "", fmt.Errorf("cgo: himitsu_create_handshake_challenge failed with code %d", errCode)
        }
        defer C.free(unsafe.Pointer(cChallenge))

        return C.GoString(cChallenge), nil
    }
    ```
  * **System Service:** A `systemd` service file (`himitsu-go.service`) will be created to ensure the application starts on boot and is managed by the OS.

### **2.4. Development Plan & Phases**

1.  **Phase 1: Scaffolding & Basic Server:** Set up the Go project. Create a basic TCP server that can accept TLS connections.
2.  **Phase 2: CGO Integration:** Build the CGO bridge. Write Go functions that wrap every required function from `libhimitsu` and test them exhaustively.
3.  **Phase 3: Full Node Logic:** Implement the client management, message forwarding, public key registry, and the Epoch Key rotation mechanism.
4.  **Phase 4: Deployment & Optimization:** Create deployment scripts, write the `systemd` service file, and profile the application under heavy load to optimize performance.

-----

## **Part 3: The ESP32 Firmware (`himitsu-esp32`)**

### **3.1. Introduction & Role**

`himitsu-esp32` is the lightweight, portable node. Its purpose is to make the Himitsu network accessible anywhere, running on cheap, low-power hardware. It prioritizes availability and portability over high client counts.

### **3.2. High-Level Architecture**

The firmware is a pure C/C++ application built using the ESP-IDF toolchain. It directly integrates `libhimitsu` as a component of the project.

1.  **Wi-Fi Manager:** Responsible for initializing the ESP32 in Access Point (AP) mode.
2.  **TCP Server Task:** A dedicated FreeRTOS task that listens for incoming TCP connections on a raw socket.
3.  **Client Handler Tasks:** Upon connection, a new FreeRTOS task is spawned to handle communication with that specific client.
4.  **Application Task:** A central task responsible for managing the node's state, such as rotating the Epoch Key.

### **3.3. Low-Level Implementation Details**

  * **Toolchain:** The project will be built using the Espressif IoT Development Framework (ESP-IDF).
  * **Networking:** The LwIP (lightweight IP) stack, integrated into ESP-IDF, will be used for all socket operations. The firmware will handle raw TCP connections without TLS.
  * **`libhimitsu` Integration:** The `libhimitsu` source code will be added to the project's `components` directory, allowing the firmware to call its functions directly and efficiently.
  * **Resource Management:** Careful manual memory management is critical. The number of concurrent client tasks will be limited to prevent stack overflows and heap exhaustion. All dynamically allocated memory must be meticulously freed.

### **3.4. Development Plan & Phases**

1.  **Phase 1: Basic Connectivity:** Use ESP-IDF to create a project that starts a Wi-Fi AP and opens a TCP listening socket. Test connecting to it from a basic client.
2.  **Phase 2: `libhimitsu` Integration:** Compile `libhimitsu` as a component within the ESP-IDF build system. Write a simple task to call a test function from the library to ensure linkage is successful.
3.  **Phase 3: Full Node Logic:** Implement the multi-client handling using FreeRTOS tasks. Implement the message forwarding and Epoch Key logic, calling `libhimitsu` for all protocol operations.
4.  **Phase 4: Stability & Power Optimization:** Conduct long-duration stress tests to find and fix memory leaks. Implement power-saving features if the node is intended to run on battery.

<!-- end list -->

```
```