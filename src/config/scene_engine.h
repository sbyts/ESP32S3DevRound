#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <ArduinoJson.h>

#define MAX_SCENE_RULES 8
#define MAX_NODES       8
#define MAX_LAMPS       8

enum LuxCombineMode : uint8_t {
    LUX_COMBINE_MIN = 0,
    LUX_COMBINE_AVG = 1
};

struct __attribute__((packed)) SceneRule {
    uint8_t id;
    bool enabled;
    char name[20];

    uint8_t lux_sensor_mask;
    uint8_t lux_combine_mode;
    uint8_t radar_mask;
    uint8_t lamp_mask;

    uint16_t start_minute;
    uint16_t end_minute;
    uint8_t days_mask;

    uint16_t max_lux;
    uint8_t lux_hysteresis;

    uint8_t target_mode;
    uint8_t target_bri;
};

struct NodeTelemetry {
    bool online;
    bool has_lux;
    bool has_radar;
    uint16_t lux;
    bool presence;
    uint32_t last_seen_ms;
    char label[20];
};

struct LampCommand {
    bool active;
    int8_t matched_rule_id;
    char scene_name[20];
    bool power_on;
    uint8_t mode;
    uint8_t brightness;
};

class SceneEngine {
public:
    void begin();
    void loadFromNVS();
    void saveToNVS();
    void loadDefaults();
    void loopTick();
    void markDirtyForSave() { _dirtyNvs = true; }

    void updateNode(uint8_t node_idx, bool has_lux, uint16_t lux, bool has_radar, bool presence, const char* label = nullptr);
    void checkNodeTimeouts(uint32_t timeout_ms = 60000);

    void evaluate(uint16_t current_minute, uint8_t current_wday);

    LampCommand getLampCommand(uint8_t lamp_idx) const;
    int8_t getPrimaryActiveRule() const { return _lamp_cmds[0].matched_rule_id; }
    SceneRule getRuleCopy(uint8_t idx) const;
    NodeTelemetry getNodeCopy(uint8_t idx) const;

    void triggerTestRule(uint8_t rule_idx, uint32_t duration_ms = 5000);

    bool rulesFromJson(const JsonArrayConst& arr, bool persist = true);

    bool isAutoEnabled() const { return _auto_enabled; }
    void setAutoEnabled(bool en, bool persist = true);

private:
    SceneRule _rules[MAX_SCENE_RULES];
    NodeTelemetry _nodes[MAX_NODES];
    LampCommand _lamp_cmds[MAX_LAMPS];
    bool _auto_enabled = true;
    volatile bool _dirtyNvs = false;

    int8_t _test_rule_idx = -1;
    uint32_t _test_until_ms = 0;

    bool isTimeInRange(uint16_t now, uint16_t start, uint16_t end) const;
    bool evaluateSingleRule(const SceneRule& r, uint16_t now_min, uint8_t wday, bool was_active) const;
};

extern SceneEngine sceneEngine;
