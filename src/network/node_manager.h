#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include "../config/config.h"
#include "../config/scene_engine.h"
#include "../config/core_protocol.h"

enum TransportType : uint8_t {
    TRANSPORT_NONE    = 0,
    TRANSPORT_HTTP    = 1, // Legacy/Wi-Fi REST link (e.g., Ridy-10-Lite /api/link)
    TRANSPORT_ESPNOW  = 2  // Direct low-latency peer-to-peer ESP-NOW
};

struct __attribute__((packed)) LampSlotConfig {
    bool     enabled;
    uint8_t  transport;     // TransportType
    uint8_t  mac[6];        // Peer MAC address for ESP-NOW
    char     label[20];     // User-friendly name ("Desk Lamp", "Floor Lamp")
    char     http_url[48];  // Optional HTTP endpoint for HTTP-mode lamps
    char     http_key[24];  // Optional X-Link-Key
    uint16_t off_delay_sec; // Auto-off delay when room is empty
};

struct __attribute__((packed)) SensorSlotConfig {
    bool     enabled;
    uint8_t  mac[6];        // Peer MAC address (zeros for built-in Slot 0)
    char     label[20];     // User-friendly name ("Station Hub", "Hallway")
    bool     has_lux;
    bool     has_radar;
};

struct LampRuntimeState {
    bool     online;
    bool     is_on;
    uint8_t  mode;
    uint8_t  brightness;
    bool     sync_enabled;
    bool     ovr_locked;
    uint32_t last_seen_ms;
    int8_t   rssi;
};

struct DiscoveredNode {
    bool     valid;
    uint8_t  mac[6];
    uint8_t  node_type;     // CoreNodeType
    uint8_t  caps_mask;
    int8_t   rssi;
    uint32_t last_seen_ms;
    char     default_name[16];
};

constexpr uint8_t MAX_DISCOVERED_NODES = 4;

class NodeManager {
public:
    void begin();
    void loadFromNVS();
    void saveToNVS();
    void loopTick(); // Commits deferred NVS writes safely on Core 1
    void markDirtyForSave() { _dirtyNvs = true; }

    // Lamp configuration & live state accessors
    LampSlotConfig getLampConfig(uint8_t slot) const;
    void setLampConfig(uint8_t slot, const LampSlotConfig& cfg, bool persist = true);
    LampRuntimeState getLampState(uint8_t slot) const;
    void updateLampRuntime(uint8_t slot, const LampRuntimeState& st);

    // Sensor satellite configuration accessors
    SensorSlotConfig getSensorConfig(uint8_t slot) const;
    void setSensorConfig(uint8_t slot, const SensorSlotConfig& cfg, bool persist = true);

    // Discovery & Pairing helpers (for future ESP32-C3 / Mini nodes)
    void registerDiscovered(const uint8_t mac[6], uint8_t node_type, uint8_t caps_mask, int8_t rssi, const char* name);
    DiscoveredNode getDiscovered(uint8_t idx) const;
    int8_t findLampSlotByMac(const uint8_t mac[6]) const;
    int8_t findSensorSlotByMac(const uint8_t mac[6]) const;

    // MAC string conversion utilities ("AA:BB:CC:DD:EE:FF")
    static bool parseMac(const char* str, uint8_t out_mac[6]);
    static void formatMac(const uint8_t mac[6], char out_str[18]);

private:
    LampSlotConfig   _lamps[MAX_LAMPS];
    LampRuntimeState _lamp_states[MAX_LAMPS];
    SensorSlotConfig _sensors[MAX_SENSORS];
    DiscoveredNode   _discovered[MAX_DISCOVERED_NODES];

    mutable portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;
    volatile bool _dirtyNvs = false;

    void initDefaults();
};

extern NodeManager nodeManager;