#pragma once
#include <Arduino.h>

// Magic signature to filter out foreign ESP-NOW traffic ("CC" = Climate Core)
constexpr uint16_t CORE_PROTO_MAGIC   = 0x4343;
constexpr uint8_t  CORE_PROTO_VERSION = 1;

enum CoreNodeType : uint8_t {
    NODE_TYPE_STATION     = 0, // Main Round Climate Station Hub
    NODE_TYPE_LAMP        = 1, // Smart Lamp (e.g., Ridy-10-Lite)
    NODE_TYPE_SENSOR      = 2, // External Lux / Radar Satellite (ESP32-C3 / Mini)
    NODE_TYPE_COMBO       = 3  // Combined Lamp + Sensor node
};

enum CoreMsgType : uint8_t {
    MSG_BEACON_PAIR       = 1, // Unpaired node announces MAC & capabilities to Hub
    MSG_PAIR_ACK          = 2, // Hub assigns slot_id & confirms pairing
    MSG_SENSOR_TELEMETRY  = 3, // Sensor -> Hub: lux, presence, battery
    MSG_LAMP_COMMAND      = 4, // Hub -> Lamp: power, mode, bri, presence, unlock_ovr
    MSG_LAMP_STATUS       = 5  // Lamp -> Hub: actual power, mode, bri, ovr_locked
};

// Packed binary header (8 bytes)
struct __attribute__((packed)) CorePacketHeader {
    uint16_t magic;        // CORE_PROTO_MAGIC (0x4343)
    uint8_t  version;      // CORE_PROTO_VERSION
    uint8_t  msg_type;     // CoreMsgType
    uint8_t  node_type;    // CoreNodeType
    uint8_t  slot_id;      // Assigned slot (0..7) or 0xFF if unpaired
    uint8_t  seq;          // Rolling sequence counter
    uint8_t  crc8;         // XOR/CRC8 checksum of payload
};

// Payload: MSG_BEACON_PAIR (Node -> Hub discovery)
struct __attribute__((packed)) CoreBeaconPayload {
    uint8_t  caps_mask;    // Bit 0: has_lux, Bit 1: has_radar, Bit 2: is_lamp
    uint8_t  wifi_channel; // Current RF channel of sender
    char     default_name[16];
};

// Payload: MSG_SENSOR_TELEMETRY (Satellite -> Hub)
struct __attribute__((packed)) CoreSensorPayload {
    uint16_t lux;          // Ambient illuminance (0..65535 lx)
    uint8_t  presence;     // 1 = human detected, 0 = room empty
    int16_t  temp_x10;     // Optional temp * 10 (INT16_MIN if unavailable)
    uint8_t  hum;          // Optional humidity % (255 if unavailable)
    uint16_t batt_mv;      // Battery voltage in mV (0 if USB/mains powered)
};

// Payload: MSG_LAMP_COMMAND (Hub -> Lamp)
struct __attribute__((packed)) CoreLampCmdPayload {
    uint8_t  power_on;     // 1 = ON, 0 = OFF
    uint8_t  mode;         // 1 = Warm 3000K, 2 = Cool 6000K, 3 = Mix 4500K
    uint8_t  brightness;   // 10..100%
    uint8_t  presence;     // Live room presence flag (1/0)
    uint16_t off_delay_s;  // Auto-off delay in seconds when presence == 0
    uint8_t  unlock_ovr;   // 1 = clear manual touch override lock
    char     scene_name[16];
};

// Payload: MSG_LAMP_STATUS (Lamp -> Hub feedback)
struct __attribute__((packed)) CoreLampStatusPayload {
    uint8_t  power_on;     // Actual lamp power state (1/0)
    uint8_t  mode;         // Actual active color mode (1..3)
    uint8_t  brightness;   // Actual brightness (10..100%)
    uint8_t  sync_enabled; // 1 = Station Sync active, 0 = Local Standalone
    uint8_t  ovr_locked;   // 1 = Manual touch override active
};

// Simple deterministic CRC8 helper for packet validation
inline uint8_t coreCalcCrc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0x5A;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++) {
            crc = (crc & 0x80) ? ((crc << 1) ^ 0x07) : (crc << 1);
        }
    }
    return crc;
}