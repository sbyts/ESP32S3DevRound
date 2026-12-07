#include "espnow_link.h"
#include "../system/sys_logger.h"

EspNowLink espNowLink;

void EspNowLink::begin() {
    if (_initialized) return;

    memset(_last_rule_id, -2, sizeof(_last_rule_id));
    memset(_last_power, 0, sizeof(_last_power));
    memset(_last_mode, 0, sizeof(_last_mode));
    memset(_last_bri, 0, sizeof(_last_bri));
    memset(_last_presence, 0, sizeof(_last_presence));
    memset(_last_sync_ms, 0, sizeof(_last_sync_ms));

    // Read active RF channel (either router's STA channel or SoftAP channel)
    uint8_t primary_chan = 1;
    wifi_second_chan_t second_chan = WIFI_SECOND_CHAN_NONE;
    esp_wifi_get_channel(&primary_chan, &second_chan);
    _channel = (primary_chan >= 1 && primary_chan <= 14) ? primary_chan : 1;

    if (esp_now_init() != ESP_OK) {
        sys_log.log("ESP-NOW init failed!", LOG_ERR);
        return;
    }

    esp_now_register_recv_cb(onDataRecvStatic);
    _initialized = true;
    sys_log.log("ESP-NOW ready on CH " + String(_channel), LOG_NET);
}

bool EspNowLink::ensurePeer(const uint8_t mac[6]) {
    if (esp_now_is_peer_exist(mac)) {
        return true;
    }
    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, mac, 6);
    peer.channel = _channel;
    peer.encrypt = false;
    peer.ifidx = (WiFi.getMode() == WIFI_AP) ? WIFI_IF_AP : WIFI_IF_STA;

    return (esp_now_add_peer(&peer) == ESP_OK);
}

void EspNowLink::sendPacket(const uint8_t mac[6], uint8_t msg_type, uint8_t slot_id, const void* payload, size_t payload_len) {
    if (!_initialized) return;
    if (sizeof(CorePacketHeader) + payload_len > 250) return;

    if (!ensurePeer(mac)) return;

    uint8_t buf[250];
    CorePacketHeader* hdr = reinterpret_cast<CorePacketHeader*>(buf);
    hdr->magic     = CORE_PROTO_MAGIC;
    hdr->version   = CORE_PROTO_VERSION;
    hdr->msg_type  = msg_type;
    hdr->node_type = NODE_TYPE_STATION;
    hdr->slot_id   = slot_id;
    hdr->seq       = ++_tx_seq;
    hdr->crc8      = (payload && payload_len > 0)
                       ? coreCalcCrc8(reinterpret_cast<const uint8_t*>(payload), payload_len)
                       : 0;

    if (payload && payload_len > 0) {
        memcpy(buf + sizeof(CorePacketHeader), payload, payload_len);
    }

    if (esp_now_send(mac, buf, sizeof(CorePacketHeader) + payload_len) == ESP_OK) {
        _tx_count++;
    }
}

void EspNowLink::requestUnlockLamp(uint8_t slot) {
    if (slot < MAX_LAMPS) {
        _unlock_mask |= (1 << slot);
    }
}

void EspNowLink::process() {
    if (!_initialized) return;

    // Keep track of RF channel changes if Wi-Fi roamed to another AP
    uint8_t cur_chan = 1;
    wifi_second_chan_t sec = WIFI_SECOND_CHAN_NONE;
    esp_wifi_get_channel(&cur_chan, &sec);
    if (cur_chan >= 1 && cur_chan <= 14 && cur_chan != _channel) {
        _channel = cur_chan;
    }

    uint32_t now = millis();

    // Check aggregated presence across active Hub/Satellite sensors
    NodeTelemetry hub_node = sceneEngine.getNodeCopy(0);
    bool global_presence = hub_node.presence;
    for (uint8_t s = 1; s < MAX_SENSORS; s++) {
        NodeTelemetry sn = sceneEngine.getNodeCopy(s);
        if (sn.online && sn.has_radar && sn.presence) {
            global_presence = true;
            break;
        }
    }

    // Iterate over all ESP-NOW configured lamps and push state changes or periodic heartbeat
    for (uint8_t l = 0; l < MAX_LAMPS; l++) {
        LampSlotConfig cfg = nodeManager.getLampConfig(l);
        if (!cfg.enabled || cfg.transport != TRANSPORT_ESPNOW) continue;

        LampCommand cmd = sceneEngine.getLampCommand(l);
        bool force_unlock = (_unlock_mask & (1 << l)) != 0;
        if (force_unlock) {
            _unlock_mask &= ~(1 << l);
        }

        bool state_changed = force_unlock ||
            (cmd.matched_rule_id != _last_rule_id[l]) ||
            (cmd.power_on != _last_power[l]) ||
            (cmd.mode != _last_mode[l]) ||
            (cmd.brightness != _last_bri[l]) ||
            (global_presence != _last_presence[l]);

        // Push immediately on change, or send keepalive sync every 3000 ms
        if (state_changed || (now - _last_sync_ms[l] >= 3000UL)) {
            CoreLampCmdPayload pkt{};
            pkt.power_on    = cmd.active ? (cmd.power_on ? 1 : 0) : 0;
            pkt.mode        = cmd.active ? cmd.mode : 1;
            pkt.brightness  = cmd.active ? cmd.brightness : 50;
            pkt.presence    = global_presence ? 1 : 0;
            pkt.off_delay_s = cfg.off_delay_sec;
            pkt.unlock_ovr  = force_unlock ? 1 : 0;
            strlcpy(pkt.scene_name, cmd.active ? cmd.scene_name : "Idle", sizeof(pkt.scene_name));

            sendPacket(cfg.mac, MSG_LAMP_COMMAND, l, &pkt, sizeof(pkt));

            _last_rule_id[l] = cmd.matched_rule_id;
            _last_power[l]   = cmd.power_on;
            _last_mode[l]    = cmd.mode;
            _last_bri[l]     = cmd.brightness;
            _last_presence[l]= global_presence;
            _last_sync_ms[l] = now;
        }

        // Mark lamp offline if no status response received for > 12 seconds
        LampRuntimeState st = nodeManager.getLampState(l);
        if (st.online && (now - st.last_seen_ms > 12000UL)) {
            st.online = false;
            nodeManager.updateLampRuntime(l, st);
        }
    }
}

void EspNowLink::handleIncomingPacket(const uint8_t* src_mac, const uint8_t* data, int len, int8_t rssi) {
    if (!src_mac || !data || len < (int)sizeof(CorePacketHeader)) return;

    const CorePacketHeader* hdr = reinterpret_cast<const CorePacketHeader*>(data);
    if (hdr->magic != CORE_PROTO_MAGIC || hdr->version != CORE_PROTO_VERSION) return;

    const uint8_t* payload = data + sizeof(CorePacketHeader);
    size_t payload_len = len - sizeof(CorePacketHeader);

    if (payload_len > 0) {
        uint8_t calc_crc = coreCalcCrc8(payload, payload_len);
        if (calc_crc != hdr->crc8) return;
    }

    _rx_count++;

    // 1. Discovery beacon from any unpaired or booting node
    if (hdr->msg_type == MSG_BEACON_PAIR && payload_len >= sizeof(CoreBeaconPayload)) {
        const CoreBeaconPayload* b = reinterpret_cast<const CoreBeaconPayload*>(payload);
        nodeManager.registerDiscovered(src_mac, hdr->node_type, b->caps_mask, rssi, b->default_name);

        // If already paired in NVS, reply with assigned slot_id immediately
        int8_t l_slot = nodeManager.findLampSlotByMac(src_mac);
        int8_t s_slot = nodeManager.findSensorSlotByMac(src_mac);
        uint8_t assigned = (l_slot >= 0) ? (uint8_t)l_slot : ((s_slot >= 0) ? (uint8_t)s_slot : 0xFF);
        if (assigned != 0xFF) {
            sendPacket(src_mac, MSG_PAIR_ACK, assigned, nullptr, 0);
        }
        return;
    }

    // 2. Telemetry packet from an external sensor satellite
    if (hdr->msg_type == MSG_SENSOR_TELEMETRY && payload_len >= sizeof(CoreSensorPayload)) {
        int8_t slot = nodeManager.findSensorSlotByMac(src_mac);
        if (slot >= 1 && slot < MAX_SENSORS) {
            const CoreSensorPayload* sp = reinterpret_cast<const CoreSensorPayload*>(payload);
            SensorSlotConfig scfg = nodeManager.getSensorConfig(slot);
            sceneEngine.updateNode(
                (uint8_t)slot,
                scfg.has_lux,
                sp->lux,
                scfg.has_radar,
                sp->presence != 0,
                scfg.label
            );
        } else {
            // Unpaired sensor sending telemetry -> register in discovery list
            nodeManager.registerDiscovered(src_mac, NODE_TYPE_SENSOR, 0x03, rssi, "Sensor Node");
        }
        return;
    }

    // 3. Feedback status from an ESP-NOW smart lamp
    if (hdr->msg_type == MSG_LAMP_STATUS && payload_len >= sizeof(CoreLampStatusPayload)) {
        int8_t slot = nodeManager.findLampSlotByMac(src_mac);
        if (slot >= 0 && slot < MAX_LAMPS) {
            const CoreLampStatusPayload* ls = reinterpret_cast<const CoreLampStatusPayload*>(payload);
            LampRuntimeState rt{};
            rt.online       = true;
            rt.is_on        = (ls->power_on != 0);
            rt.mode         = ls->mode;
            rt.brightness   = ls->brightness;
            rt.sync_enabled = (ls->sync_enabled != 0);
            rt.ovr_locked   = (ls->ovr_locked != 0);
            rt.rssi         = rssi;
            nodeManager.updateLampRuntime((uint8_t)slot, rt);
        }
        return;
    }
}

#if ESP_IDF_VERSION_MAJOR >= 5
void EspNowLink::onDataRecvStatic(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    if (!info) return;
    int8_t rssi = (info->rx_ctrl) ? (int8_t)info->rx_ctrl->rssi : -100;
    espNowLink.handleIncomingPacket(info->src_addr, data, len, rssi);
}
#else
void EspNowLink::onDataRecvStatic(const uint8_t* mac, const uint8_t* data, int len) {
    espNowLink.handleIncomingPacket(mac, data, len, -50);
}
#endif