#include "node_manager.h"
#include "app_config.h"

NodeManager nodeManager;

void NodeManager::begin() {
    memset(_lamps, 0, sizeof(_lamps));
    memset(_lamp_states, 0, sizeof(_lamp_states));
    memset(_sensors, 0, sizeof(_sensors));
    memset(_discovered, 0, sizeof(_discovered));

    loadFromNVS();

    // Sync Slot 0 sensor capabilities into SceneEngine on boot
    sceneEngine.updateNode(0, true, 0, true, false, _sensors[0].label);
}

void NodeManager::initDefaults() {
    memset(_lamps, 0, sizeof(_lamps));
    memset(_sensors, 0, sizeof(_sensors));

    // Slot 0: Primary Ridy-10-Lite Desk Lamp (migrated from AppConfig)
    _lamps[0].enabled = true;
    _lamps[0].transport = TRANSPORT_HTTP;
    strncpy(_lamps[0].label, "Lamp #1 (Ridy)", sizeof(_lamps[0].label) - 1);
    strlcpy(_lamps[0].http_url, appConfig.lampUrl.c_str(), sizeof(_lamps[0].http_url));
    strlcpy(_lamps[0].http_key, appConfig.lampKey.c_str(), sizeof(_lamps[0].http_key));
    _lamps[0].off_delay_sec = appConfig.lampDelaySec;

    for (uint8_t i = 1; i < MAX_LAMPS; i++) {
        _lamps[i].enabled = false;
        _lamps[i].transport = TRANSPORT_NONE;
        snprintf(_lamps[i].label, sizeof(_lamps[i].label), "Lamp #%u", i + 1);
        _lamps[i].off_delay_sec = DEFAULT_LAMP_DELAY;
    }

    // Slot 0: Built-in Station Hub sensors (BH1750 + HLK-LD2410)
    _sensors[0].enabled = true;
    strncpy(_sensors[0].label, "Station Hub", sizeof(_sensors[0].label) - 1);
    _sensors[0].has_lux = true;
    _sensors[0].has_radar = true;

    for (uint8_t i = 1; i < MAX_SENSORS; i++) {
        _sensors[i].enabled = false;
        snprintf(_sensors[i].label, sizeof(_sensors[i].label), "Sensor #%u", i + 1);
    }
}

void NodeManager::loadFromNVS() {
    Preferences prefs;
    if (prefs.begin("core_mesh", true)) {
        size_t l_len = prefs.getBytesLength("lamps_bin");
        size_t s_len = prefs.getBytesLength("sens_bin");
        if (l_len == sizeof(_lamps) && s_len == sizeof(_sensors)) {
            prefs.getBytes("lamps_bin", _lamps, sizeof(_lamps));
            prefs.getBytes("sens_bin", _sensors, sizeof(_sensors));
            for (uint8_t i = 0; i < MAX_LAMPS; i++) {
                _lamps[i].label[sizeof(_lamps[i].label) - 1] = '\0';
                _lamps[i].http_url[sizeof(_lamps[i].http_url) - 1] = '\0';
                _lamps[i].http_key[sizeof(_lamps[i].http_key) - 1] = '\0';
            }
            for (uint8_t i = 0; i < MAX_SENSORS; i++) {
                _sensors[i].label[sizeof(_sensors[i].label) - 1] = '\0';
            }
            prefs.end();
            return;
        }
        prefs.end();
    }
    initDefaults();
    saveToNVS();
}

void NodeManager::saveToNVS() {
    Preferences prefs;
    if (prefs.begin("core_mesh", false)) {
        portENTER_CRITICAL(&_mux);
        LampSlotConfig lampsCopy[MAX_LAMPS];
        SensorSlotConfig sensCopy[MAX_SENSORS];
        memcpy(lampsCopy, _lamps, sizeof(_lamps));
        memcpy(sensCopy, _sensors, sizeof(_sensors));
        portEXIT_CRITICAL(&_mux);

        prefs.putBytes("lamps_bin", lampsCopy, sizeof(lampsCopy));
        prefs.putBytes("sens_bin", sensCopy, sizeof(sensCopy));
        prefs.end();
    }
}

void NodeManager::loopTick() {
    if (_dirtyNvs) {
        _dirtyNvs = false;
        saveToNVS();
    }
}

LampSlotConfig NodeManager::getLampConfig(uint8_t slot) const {
    LampSlotConfig out{};
    if (slot >= MAX_LAMPS) return out;
    portENTER_CRITICAL(&_mux);
    out = _lamps[slot];
    portEXIT_CRITICAL(&_mux);
    return out;
}

void NodeManager::setLampConfig(uint8_t slot, const LampSlotConfig& cfg, bool persist) {
    if (slot >= MAX_LAMPS) return;
    portENTER_CRITICAL(&_mux);
    _lamps[slot] = cfg;
    _lamps[slot].label[sizeof(_lamps[slot].label) - 1] = '\0';
    portEXIT_CRITICAL(&_mux);
    if (persist) _dirtyNvs = true;
}

LampRuntimeState NodeManager::getLampState(uint8_t slot) const {
    LampRuntimeState out{};
    if (slot >= MAX_LAMPS) return out;
    portENTER_CRITICAL(&_mux);
    out = _lamp_states[slot];
    portEXIT_CRITICAL(&_mux);
    return out;
}

void NodeManager::updateLampRuntime(uint8_t slot, const LampRuntimeState& st) {
    if (slot >= MAX_LAMPS) return;
    portENTER_CRITICAL(&_mux);
    _lamp_states[slot] = st;
    _lamp_states[slot].last_seen_ms = millis();
    portEXIT_CRITICAL(&_mux);
}

SensorSlotConfig NodeManager::getSensorConfig(uint8_t slot) const {
    SensorSlotConfig out{};
    if (slot >= MAX_SENSORS) return out;
    portENTER_CRITICAL(&_mux);
    out = _sensors[slot];
    portEXIT_CRITICAL(&_mux);
    return out;
}

void NodeManager::setSensorConfig(uint8_t slot, const SensorSlotConfig& cfg, bool persist) {
    if (slot >= MAX_SENSORS) return;
    portENTER_CRITICAL(&_mux);
    _sensors[slot] = cfg;
    _sensors[slot].label[sizeof(_sensors[slot].label) - 1] = '\0';
    portEXIT_CRITICAL(&_mux);
    if (persist) _dirtyNvs = true;
}

void NodeManager::registerDiscovered(const uint8_t mac[6], uint8_t node_type, uint8_t caps_mask, int8_t rssi, const char* name) {
    portENTER_CRITICAL(&_mux);
    int8_t target = -1;
    uint32_t oldest_ms = UINT32_MAX;
    int8_t oldest_idx = 0;

    for (uint8_t i = 0; i < MAX_DISCOVERED_NODES; i++) {
        if (_discovered[i].valid && memcmp(_discovered[i].mac, mac, 6) == 0) {
            target = i;
            break;
        }
        if (!_discovered[i].valid && target == -1) {
            target = i;
        }
        if (_discovered[i].last_seen_ms < oldest_ms) {
            oldest_ms = _discovered[i].last_seen_ms;
            oldest_idx = i;
        }
    }

    if (target == -1) target = oldest_idx;

    _discovered[target].valid = true;
    memcpy(_discovered[target].mac, mac, 6);
    _discovered[target].node_type = node_type;
    _discovered[target].caps_mask = caps_mask;
    _discovered[target].rssi = rssi;
    _discovered[target].last_seen_ms = millis();
    if (name) {
        strlcpy(_discovered[target].default_name, name, sizeof(_discovered[target].default_name));
    }
    portEXIT_CRITICAL(&_mux);
}

DiscoveredNode NodeManager::getDiscovered(uint8_t idx) const {
    DiscoveredNode out{};
    if (idx >= MAX_DISCOVERED_NODES) return out;
    portENTER_CRITICAL(&_mux);
    out = _discovered[idx];
    portEXIT_CRITICAL(&_mux);
    return out;
}

int8_t NodeManager::findLampSlotByMac(const uint8_t mac[6]) const {
    int8_t found = -1;
    portENTER_CRITICAL(&_mux);
    for (uint8_t i = 0; i < MAX_LAMPS; i++) {
        if (_lamps[i].enabled && _lamps[i].transport == TRANSPORT_ESPNOW && memcmp(_lamps[i].mac, mac, 6) == 0) {
            found = i;
            break;
        }
    }
    portEXIT_CRITICAL(&_mux);
    return found;
}

int8_t NodeManager::findSensorSlotByMac(const uint8_t mac[6]) const {
    int8_t found = -1;
    portENTER_CRITICAL(&_mux);
    for (uint8_t i = 1; i < MAX_SENSORS; i++) {
        if (_sensors[i].enabled && memcmp(_sensors[i].mac, mac, 6) == 0) {
            found = i;
            break;
        }
    }
    portEXIT_CRITICAL(&_mux);
    return found;
}

bool NodeManager::parseMac(const char* str, uint8_t out_mac[6]) {
    if (!str || strlen(str) < 17) return false;
    unsigned int b[6];
    if (sscanf(str, "%02x:%02x:%02x:%02x:%02x:%02x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        out_mac[i] = static_cast<uint8_t>(b[i]);
    }
    return true;
}

void NodeManager::formatMac(const uint8_t mac[6], char out_str[18]) {
    snprintf(out_str, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}