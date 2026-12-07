#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "../config/config.h"
#include "../config/core_protocol.h"
#include "../config/scene_engine.h"
#include "node_manager.h"

class EspNowLink {
public:
    void begin();
    void process(); // Called from Core 0 NetWorkerTask

    bool isReady() const { return _initialized; }
    uint8_t getActiveChannel() const { return _channel; }
    uint32_t getRxCount() const { return _rx_count; }
    uint32_t getTxCount() const { return _tx_count; }

    // Queue immediate unlock_ovr command for an ESP-NOW lamp slot
    void requestUnlockLamp(uint8_t slot);

private:
    bool _initialized = false;
    uint8_t _channel = 1;
    uint8_t _tx_seq = 0;
    volatile uint32_t _rx_count = 0;
    volatile uint32_t _tx_count = 0;
    volatile uint8_t _unlock_mask = 0;

    // Track last pushed state per lamp slot to avoid redundant RF packets
    int8_t  _last_rule_id[MAX_LAMPS];
    bool    _last_power[MAX_LAMPS];
    uint8_t _last_mode[MAX_LAMPS];
    uint8_t _last_bri[MAX_LAMPS];
    bool    _last_presence[MAX_LAMPS];
    uint32_t _last_sync_ms[MAX_LAMPS];

    bool ensurePeer(const uint8_t mac[6]);
    void sendPacket(const uint8_t mac[6], uint8_t msg_type, uint8_t slot_id, const void* payload, size_t payload_len);
    void handleIncomingPacket(const uint8_t* src_mac, const uint8_t* data, int len, int8_t rssi);

    // ESP-IDF v4.4 / v5.x compatible receive callback signature
#if ESP_IDF_VERSION_MAJOR >= 5
    static void onDataRecvStatic(const esp_now_recv_info_t* info, const uint8_t* data, int len);
#else
    static void onDataRecvStatic(const uint8_t* mac, const uint8_t* data, int len);
#endif
};

extern EspNowLink espNowLink;