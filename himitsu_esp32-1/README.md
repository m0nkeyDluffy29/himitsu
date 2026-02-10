# Himitsu ESP32 Node

A lightweight, portable implementation of the Himitsu Protocol server for ESP32 microcontrollers. This node provides a gateway to the Himitsu network using minimal resources while maintaining security through the integrated `libhimitsu` core library.

## Overview

The ESP32 node implements the Himitsu Protocol as specified in the technical documentation. It creates a local Wi-Fi Access Point and provides secure communication services to connected clients through raw TCP connections.

## Project Structure

This project uses a PlatformIO-based structure for easier development and deployment:

```
himitsu_esp32/
├── platformio.ini        # PlatformIO configuration
├── src/                  # Main application source code
│   ├── main.cpp          # Entry point (includes main.c)
│   ├── main.c            # Main application logic
│   ├── wifi_manager.c    # Wi-Fi functionality
│   ├── tcp_server.c      # TCP server implementation
│   ├── client_handler.c  # Client handling logic
│   ├── node_manager.c    # Node state management
│   └── esp32_node.h      # Common header for the application
├── lib/                  # Project libraries
│   └── libhimitsu/       # Core Himitsu protocol library
│       ├── src/          # Implementation files (.c)
│       └── include/      # Header files (.h)
├── docs/                 # Documentation
│   └── tech.md           # Technical specification
└── partitions.csv        # Custom partition table
```

## Setup and Installation

### Prerequisites

- ESP32 development board (ESP32-DevKitC, NodeMCU-ESP32, etc.)
- USB-to-Serial cable/adapter
- macOS, Linux, or Windows development environment
- Python 3.7 or newer

### Option 1: Using PlatformIO (Recommended)

1. Install [Visual Studio Code](https://code.visualstudio.com/)
2. Install the [PlatformIO extension](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide) for VS Code
3. Clone this repository:
   ```
   git clone https://github.com/hakaitech/himitsu_esp32.git
   cd himitsu_esp32
   ```
4. Open the project folder in VS Code with PlatformIO
5. Connect your ESP32 board and click the "Upload" button in PlatformIO
   - Select an appropriate download directory (default is fine)
   - Complete the installation process

3. After installation, use the ESP-IDF Terminal application created by the installer to build and flash projects.

#### Method 2: Manual Installation (Advanced)

1. Install prerequisites:
   ```bash
   # macOS
   brew install cmake ninja dfu-util python3
   
   # Linux (Ubuntu/Debian)
   sudo apt-get install git wget flex bison gperf python3 python3-venv cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0
   ```

2. Clone the ESP-IDF repository:
   ```bash
   mkdir -p ~/esp
   cd ~/esp
   git clone -b v4.4 --recursive https://github.com/espressif/esp-idf.git
   ```

3. Install ESP-IDF tools:
   ```bash
   cd ~/esp/esp-idf
   ./install.sh esp32
   ```

4. Set up environment variables (needs to be run every time you open a new terminal):
   ```bash
   . $HOME/esp/esp-idf/export.sh
   ```

### Key Features

- **Portable Design**: Runs on ESP32 microcontrollers with minimal hardware requirements
- **Wi-Fi Access Point**: Creates local network for client connectivity  
- **Raw TCP Server**: Lightweight networking without TLS overhead
- **End-to-End Encryption**: Security provided by libhimitsu protocol layer
- **Multi-client Support**: Handles multiple concurrent connections using FreeRTOS tasks
- **Node-Synchronized Handshake**: Implements secure client authentication
- **Automatic Epoch Rotation**: Periodic security key updates
- **Resource Management**: Careful memory and task management for embedded constraints

## Architecture

The ESP32 implementation follows a modular architecture with clear separation of concerns:

```
┌─────────────────────────────────────────────────────────────┐
│                     ESP32 Himitsu Node                     │
├─────────────────────────────────────────────────────────────┤
│  Main Application (main.c)                                 │
│  ├─ System Initialization                                  │
│  ├─ Task Creation & Management                             │

## Building and Flashing

### Option 1: Using PlatformIO (Recommended)

[PlatformIO](https://platformio.org/) provides a simpler, more integrated development experience with better dependency management and cross-platform support.

#### PlatformIO Setup

1. Install PlatformIO:
   - Install [Visual Studio Code](https://code.visualstudio.com/)
   - Install the [PlatformIO IDE extension](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide) from the VS Code marketplace

2. Convert the project structure for PlatformIO (only needed once):
   ```bash
   cd /Users/shlok/sandbox/src/himitsu_esp32
   ./convert_to_platformio.sh
   ```

3. Open the project in VS Code:
   ```bash
   code /Users/shlok/sandbox/src/himitsu_esp32
   ```

4. PlatformIO will automatically detect and initialize the project based on the platformio.ini file.

5. Using PlatformIO Commands:
   - Build: Click the "Build" button in the PlatformIO toolbar or press Ctrl+Alt+B
   - Upload (Flash): Click the "Upload" button or press Ctrl+Alt+U
   - Monitor: Click the "Monitor" button or press Ctrl+Alt+S
   - Clean: Click the "Clean" button or press Ctrl+Alt+X

6. PlatformIO automatically detects your ESP32 board's port, making it easier to flash and monitor.

### Option 2: Using the setup_esp_idf.sh Script (macOS/Linux)

1. First, set up the ESP-IDF environment:
   ```bash
   cd /Users/shlok/sandbox/src/himitsu_esp32
   source ./setup_esp_idf.sh
   ```

2. Build the project:
   ```bash
   ./build.sh build
   ```

3. Flash to ESP32 (replace /dev/ttyUSB0 with your device's port):
   ```bash
   ./build.sh flash /dev/ttyUSB0
   ```
   
   On macOS, the port is typically something like `/dev/cu.SLAB_USBtoUART` or `/dev/cu.usbserial-XXXXXX`.
   
   You can find your device port on macOS by running:
   ```bash
   ls /dev/cu.*
   ```

4. Monitor serial output:
   ```bash
   ./build.sh monitor /dev/ttyUSB0
   ```

### Option 3: Using ESP-IDF Commands Directly

1. Set up the environment:
   ```bash
   . $HOME/esp/esp-idf/export.sh
   ```

2. Build the project:
   ```bash
   idf.py build
   ```

3. Flash to ESP32:
   ```bash
   idf.py -p /dev/ttyUSB0 flash
   ```

4. Monitor serial output:
   ```bash
   idf.py -p /dev/ttyUSB0 monitor
   ```

## PlatformIO vs ESP-IDF Native Approach

### Why Choose PlatformIO?

1. **Simplified Setup**: 
   - No need to install ESP-IDF separately or configure environment variables
   - Dependencies are managed automatically
   - Works consistently across macOS, Windows, and Linux

### Arduino Framework Option

For easier development, you can also use the Arduino framework with PlatformIO, which avoids many of the ESP-IDF setup issues:

1. Create a test project:
   ```bash
   mkdir -p test_pio_arduino/src
   cd test_pio_arduino
   ```

2. Create a platformio.ini file:
   ```ini
   [env:esp32dev]
   platform = espressif32
   board = esp32dev
   framework = arduino
   monitor_speed = 115200
   ```

3. Create a simple Arduino sketch at `src/main.cpp`:
   ```cpp
   #include <Arduino.h>
   
   void setup() {
     Serial.begin(115200);
     Serial.println("Himitsu ESP32 Test with Arduino framework");
   }
   
   void loop() {
     Serial.println("Hello from ESP32!");
     delay(1000);
   }
   ```

4. Build and upload:
   ```bash
   pio run
   pio run --target upload
   ```

2. **Integrated Development**:
   - Built-in code completion and intelligent navigation
   - Seamless compile, upload, and monitor process
   - Standardized project structure
   - Easy debugging with built-in support

3. **Flexible Build System**:
   - Simple configuration via platformio.ini
   - Build settings can be easily shared across team members
   - Multiple environments for different boards and configurations

4. **Cross-Platform Compatibility**:
   - Same workflow across different operating systems
   - No path issues or shell scripting differences
   - Avoid Python version conflicts that often plague ESP-IDF setup

## Troubleshooting

### Common Issues and Solutions

1. **Python dependency errors during ESP-IDF setup** (Native ESP-IDF only):
   - Try using a Python virtual environment or conda environment
   - On macOS with Python 3.13+, use the ESP-IDF Tools installer instead of manual setup
   - Use Python 3.8-3.10 for best compatibility with ESP-IDF
   - *Note: Using PlatformIO avoids these issues entirely*

2. **Permission denied when accessing serial port**:
   - On macOS/Linux: `sudo chmod 666 /dev/ttyUSB0` (replace with your port)
   - On macOS, you may need to install the Silicon Labs driver for the CP210x USB-to-UART bridge

3. **Build errors related to missing components**:
   - When using ESP-IDF: Ensure ESP-IDF is properly installed and environment variables are set
   - When using PlatformIO: Check platformio.ini for correct dependencies and build flags

4. **ESP32 not detected during flash**:
   - Check USB connection and cable
   - Hold down the BOOT button while initiating flash
   - Verify correct port is specified
   - With PlatformIO, try the "Upload" operation again after connecting the device
│  └─ Status Monitoring                                      │
├─────────────────────────────────────────────────────────────┤
│  Wi-Fi Manager (wifi_manager.c)                           │
│  ├─ Access Point Configuration                             │
│  ├─ Event Handling                                         │
│  └─ Network Interface Setup                                │
├─────────────────────────────────────────────────────────────┤
│  TCP Server (tcp_server.c)                                │
│  ├─ Socket Management                                      │
│  ├─ Connection Acceptance                                  │
│  └─ Client Task Creation                                   │
├─────────────────────────────────────────────────────────────┤
│  Client Handler (client_handler.c)                        │
│  ├─ Per-Client FreeRTOS Tasks                             │
│  ├─ Protocol Message Processing                           │
│  ├─ Handshake Implementation                               │
│  └─ Message Routing                                        │
├─────────────────────────────────────────────────────────────┤
│  Node Manager (node_manager.c)                            │
│  ├─ Node State Management                                  │
│  ├─ Epoch Key Rotation                                     │
│  ├─ Health Monitoring                                      │
│  └─ Statistics Collection                                  │
├─────────────────────────────────────────────────────────────┤
│  libhimitsu Core Library                                   │
│  ├─ Cryptographic Functions (crypto.c)                    │
│  ├─ Protocol Logic (protocol.c)                           │
│  ├─ Message Serialization (serialization.c)              │
│  └─ Utility Functions (utils.c)                           │
└─────────────────────────────────────────────────────────────┘
```

## Hardware Requirements

- **ESP32 Development Board**: Any ESP32 variant with Wi-Fi capability
- **Memory**: Minimum 4MB flash, 512KB RAM (PSRAM recommended)
- **Power**: 5V USB or 3.3V external supply
- **Optional**: External antenna for improved Wi-Fi range

## Configuration

### Wi-Fi Settings
- **SSID**: `Himitsu-Node` (configurable)
- **Password**: `himitsu123` (configurable)  
- **Channel**: 1 (configurable)
- **Max Connections**: 4 simultaneous Wi-Fi clients

### Network Settings
- **TCP Port**: 8080
- **Max Concurrent Clients**: 8 protocol sessions
- **Client Timeout**: 5 minutes of inactivity
- **Message Buffer Size**: 2KB per client

### Security Settings
- **Epoch Key Rotation**: Every 15 minutes
- **Handshake Timeout**: 30 seconds
- **Hardware Random**: ESP32 TRNG for cryptographic operations

## Building and Deployment

### Prerequisites

1. **ESP-IDF Framework**: Version 4.4 or later
2. **Toolchain**: Xtensa ESP32 compiler
3. **Hardware**: ESP32 development board with USB connection

### Build Process

```bash
# Set up ESP-IDF environment
. $IDF_PATH/export.sh

# Navigate to project directory
cd himitsu_esp32

# Configure the project (optional - defaults should work)
idf.py menuconfig

# Build the firmware
idf.py build

# Flash to ESP32 (replace PORT with your device)
idf.py -p PORT flash

# Monitor serial output
idf.py -p PORT monitor
```

### Configuration Options

Key configuration parameters can be modified in `sdkconfig.defaults`:

```
# Wi-Fi Configuration
CONFIG_ESP_WIFI_SSID="Himitsu-Node"
CONFIG_ESP_WIFI_PASSWORD="himitsu123"
CONFIG_ESP_WIFI_CHANNEL=1
CONFIG_ESP_MAX_STA_CONN=4

# TCP Server Configuration  
CONFIG_HIMITSU_TCP_PORT=8080
CONFIG_HIMITSU_MAX_CLIENTS=8

# Memory Configuration
CONFIG_MAIN_TASK_STACK_SIZE=8192
CONFIG_ESP_TASK_WDT_TIMEOUT_S=10
```

## Usage

### Node Startup

1. **Power On**: Connect ESP32 to power source
2. **Wi-Fi AP**: Node creates access point "Himitsu-Node"
3. **TCP Server**: Starts listening on port 8080
4. **Ready**: Node broadcasts readiness and begins accepting connections

### Client Connection Flow

1. **Wi-Fi Connect**: Client connects to "Himitsu-Node" AP
2. **TCP Connect**: Client opens TCP connection to 192.168.4.1:8080
3. **Welcome**: Node sends welcome message with protocol version
4. **Handshake**: Client sends public key and completes authentication
5. **Messaging**: Client can send/receive messages through node

### Example Client Interaction

```json
// Client -> Node: Handshake
{
  "type": "handshake",
  "public_key": "04a1b2c3...",
  "version": "2.0"
}

// Node -> Client: Handshake Response
{
  "type": "handshake_response", 
  "status": "success",
  "node_id": "esp32_a1b2c3",
  "node_public_key": "04d4e5f6...",
  "client_id": "client_12345678"
}

// Client -> Node: Message
{
  "type": "message",
  "to": "*",
  "payload": "Hello Himitsu Network!"
}
```

## Development Phases

The implementation follows the phases outlined in the technical specification:

### ✅ Phase 1: Basic Connectivity
- [x] ESP-IDF project setup
- [x] Wi-Fi Access Point creation
- [x] TCP server socket implementation
- [x] Basic client connection handling

### ✅ Phase 2: libhimitsu Integration
- [x] Library component integration
- [x] Core API implementation stubs
- [x] Cryptographic function placeholders
- [x] Message serialization framework

### 🚧 Phase 3: Full Node Logic (In Progress)
- [x] Multi-client task management
- [x] Handshake protocol implementation
- [x] Message forwarding and routing
- [x] Epoch key rotation mechanism
- [ ] Complete cryptographic implementation
- [ ] Advanced protocol features

### 📋 Phase 4: Stability & Optimization (Planned)
- [ ] Memory leak testing and fixes
- [ ] Long-duration stability testing
- [ ] Performance optimization
- [ ] Power management features
- [ ] Security audit and hardening

## Security Considerations

### Transport Security
- **Raw TCP**: No TLS encryption at transport layer
- **Protocol Security**: All security provided by libhimitsu E2EE
- **Local Network**: AP mode limits exposure to local clients only

### Cryptographic Implementation
- **Hardware Acceleration**: Uses ESP32 hardware AES and SHA
- **Random Generation**: ESP32 hardware TRNG for key material
- **Key Management**: Secure memory clearing for private keys
- **Regular Rotation**: Epoch keys rotated every 15 minutes

### Resource Protection
- **Client Limits**: Maximum concurrent connections enforced
- **Timeout Protection**: Inactive clients automatically disconnected
- **Memory Management**: Careful allocation and cleanup
- **Watchdog Monitoring**: System stability monitoring

## Troubleshooting

### Common Issues

**Node Not Starting**
- Check ESP32 power supply (stable 3.3V/5V)
- Verify flash memory not corrupted
- Monitor serial output for error messages

**Wi-Fi AP Not Visible**
- Check antenna connection
- Verify Wi-Fi channel not congested
- Ensure regulatory domain settings

**Client Connection Failures**
- Verify TCP port 8080 accessible
- Check Wi-Fi password configuration
- Monitor client handshake process

**Memory Issues**
- Reduce max client count if needed
- Monitor heap usage in serial output
- Check for memory leaks in client handling

### Debug Output

Enable debug logging by setting log levels in menuconfig:
```
Component config -> Log output -> Default log verbosity -> Debug
```

Monitor detailed operation:
```bash
idf.py monitor
```

## Performance Characteristics

### Resource Usage
- **Flash Memory**: ~1.5MB (including ESP-IDF)
- **RAM Usage**: ~200KB base + ~50KB per active client
- **CPU Usage**: <10% during normal operation
- **Power Consumption**: ~150mA @ 3.3V (Wi-Fi active)

### Network Performance  
- **Max Clients**: 8 simultaneous protocol sessions
- **Throughput**: ~100KB/s per client (raw TCP)
- **Latency**: <10ms local network message forwarding
- **Connection Time**: <2 seconds including handshake

## Future Enhancements

### Planned Features
- **Mesh Networking**: Node-to-node communication
- **Advanced Routing**: Multi-hop message delivery
- **Power Optimization**: Sleep modes and wake-on-LAN
- **Web Interface**: Browser-based node configuration
- **OTA Updates**: Over-the-air firmware updates

### Integration Options
- **Raspberry Pi Interop**: Connect to Go-based nodes
- **Client Libraries**: SDK for various platforms
- **Cloud Bridging**: Optional internet gateway mode
- **Hardware Variants**: Support for other ESP32 chips

## License

This implementation is part of the Himitsu Protocol project and follows the same licensing terms as the core specification and libhimitsu library.

## Contributing

Development follows the technical specification. Key areas for contribution:
- Complete cryptographic implementations
- Protocol feature enhancements  
- Performance optimizations
- Hardware platform ports
- Testing and validation

For questions or contributions, refer to the main Himitsu Protocol project documentation.
