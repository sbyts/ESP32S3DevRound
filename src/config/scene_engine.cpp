#include "scene_engine.h"

SceneEngine sceneEngine;

void SceneEngine::begin()
{
    memset(_nodes, 0, sizeof(_nodes));
    memset(_lamp_cmds, 0, sizeof(_lamp_cmds));
    for (int i = 0; i < MAX_LAMPS; i++)
    {
        _lamp_cmds[i].matched_rule_id = -1;
    }
    strncpy(_nodes[0].label, "Station Hub", sizeof(_nodes[0].label) - 1);
    _nodes[0].label[sizeof(_nodes[0].label) - 1] = '\0';
    _nodes[0].online = true;

    loadFromNVS();
}

void SceneEngine::loadDefaults()
{
    memset(_rules, 0, sizeof(_rules));

    _rules[0].id = 0;
    _rules[0].enabled = true;
    strncpy(_rules[0].name, "Day Focus", 19);
    _rules[0].lux_sensor_mask = 0x01;
    _rules[0].lux_combine_mode = LUX_COMBINE_MIN;
    _rules[0].radar_mask = 0x01;
    _rules[0].lamp_mask = 0x01;
    _rules[0].start_minute = 8 * 60;
    _rules[0].end_minute = 18 * 60;
    _rules[0].days_mask = 0x1F;
    _rules[0].max_lux = 120;
    _rules[0].lux_hysteresis = 30;
    _rules[0].target_mode = 2;
    _rules[0].target_bri = 85;

    _rules[1].id = 1;
    _rules[1].enabled = true;
    strncpy(_rules[1].name, "Evening Relax", 19);
    _rules[1].lux_sensor_mask = 0x01;
    _rules[1].lux_combine_mode = LUX_COMBINE_MIN;
    _rules[1].radar_mask = 0x01;
    _rules[1].lamp_mask = 0x01;
    _rules[1].start_minute = 18 * 60;
    _rules[1].end_minute = 23 * 60 + 30;
    _rules[1].days_mask = 0x7F;
    _rules[1].max_lux = 80;
    _rules[1].lux_hysteresis = 25;
    _rules[1].target_mode = 1;
    _rules[1].target_bri = 55;

    _rules[2].id = 2;
    _rules[2].enabled = true;
    strncpy(_rules[2].name, "Night Dim", 19);
    _rules[2].lux_sensor_mask = 0x00;
    _rules[2].radar_mask = 0x01;
    _rules[2].lamp_mask = 0x01;
    _rules[2].start_minute = 23 * 60 + 30;
    _rules[2].end_minute = 6 * 60 + 30;
    _rules[2].days_mask = 0x7F;
    _rules[2].max_lux = 50;
    _rules[2].lux_hysteresis = 15;
    _rules[2].target_mode = 1;
    _rules[2].target_bri = 15;

    for (int i = 3; i < MAX_SCENE_RULES; i++)
    {
        _rules[i].id = i;
        _rules[i].enabled = false;
        snprintf(_rules[i].name, 20, "Scene #%d", i + 1);
        _rules[i].lux_sensor_mask = 0x01;
        _rules[i].radar_mask = 0x01;
        _rules[i].lamp_mask = 0x01;
        _rules[i].start_minute = 19 * 60;
        _rules[i].end_minute = 22 * 60;
        _rules[i].days_mask = 0x7F;
        _rules[i].max_lux = 100;
        _rules[i].lux_hysteresis = 20;
        _rules[i].target_mode = 3;
        _rules[i].target_bri = 50;
    }
}

void SceneEngine::loadFromNVS()
{
    Preferences prefs;
    if (prefs.begin("core_scenes", true))
    {
        _auto_enabled = prefs.getBool("auto_en", true);
        size_t len = prefs.getBytesLength("rules_bin");
        if (len == sizeof(_rules))
        {
            prefs.getBytes("rules_bin", _rules, sizeof(_rules));
            for (int i = 0; i < MAX_SCENE_RULES; i++)
            {
                _rules[i].name[19] = '\0';
            }
            prefs.end();
            return;
        }
        prefs.end();
    }
    loadDefaults();
    saveToNVS();
}

void SceneEngine::saveToNVS()
{
    Preferences prefs;
    if (prefs.begin("core_scenes", false))
    {
        prefs.putBool("auto_en", _auto_enabled);
        prefs.putBytes("rules_bin", _rules, sizeof(_rules));
        prefs.end();
    }
}

void SceneEngine::loopTick()
{
    if (_dirtyNvs)
    {
        _dirtyNvs = false;
        saveToNVS();
    }
}

void SceneEngine::setAutoEnabled(bool en, bool persist)
{
    _auto_enabled = en;
    if (persist)
        _dirtyNvs = true;
}

void SceneEngine::updateNode(uint8_t node_idx, bool has_lux, uint16_t lux, bool has_radar, bool presence, const char *label)
{
    if (node_idx >= MAX_NODES)
        return;
    _nodes[node_idx].online = true;
    _nodes[node_idx].has_lux = has_lux;
    _nodes[node_idx].lux = lux;
    _nodes[node_idx].has_radar = has_radar;
    _nodes[node_idx].presence = presence;
    _nodes[node_idx].last_seen_ms = millis();
    if (label)
    {
        strncpy(_nodes[node_idx].label, label, 19);
        _nodes[node_idx].label[19] = '\0';
    }
}

void SceneEngine::checkNodeTimeouts(uint32_t timeout_ms)
{
    uint32_t now = millis();
    for (int i = 1; i < MAX_NODES; i++)
    {
        if (_nodes[i].online && (now - _nodes[i].last_seen_ms > timeout_ms))
        {
            _nodes[i].online = false;
            _nodes[i].presence = false;
        }
    }
}

bool SceneEngine::isTimeInRange(uint16_t now, uint16_t start, uint16_t end) const
{
    if (start == end)
        return true;
    if (start < end)
    {
        return (now >= start && now < end);
    }
    else
    {
        return (now >= start || now < end);
    }
}

bool SceneEngine::evaluateSingleRule(const SceneRule &r, uint16_t now_min, uint8_t wday, bool was_active) const
{
    if (!r.enabled)
        return false;
    if ((r.days_mask & (1 << wday)) == 0)
        return false;
    if (!isTimeInRange(now_min, r.start_minute, r.end_minute))
        return false;

    if (r.radar_mask != 0)
    {
        bool any_radar_online = false;
        bool any_presence = false;
        for (int n = 0; n < MAX_NODES; n++)
        {
            if ((r.radar_mask & (1 << n)) && _nodes[n].online && _nodes[n].has_radar)
            {
                any_radar_online = true;
                if (_nodes[n].presence)
                {
                    any_presence = true;
                    break;
                }
            }
        }
        if (any_radar_online && !any_presence)
            return false;
    }
    bool hold_by_presence = (was_active && r.radar_mask != 0 && r.target_bri > 0);
    if (r.lux_sensor_mask != 0 && !hold_by_presence)
    {
        uint32_t lux_sum = 0;
        uint16_t lux_min = 65535;
        uint8_t valid_cnt = 0;

        for (int n = 0; n < MAX_NODES; n++)
        {
            if ((r.lux_sensor_mask & (1 << n)) && _nodes[n].online && _nodes[n].has_lux)
            {
                uint16_t val = _nodes[n].lux;
                if (val < lux_min)
                    lux_min = val;
                lux_sum += val;
                valid_cnt++;
            }
        }

        if (valid_cnt > 0)
        {
            uint16_t effective_lux = (r.lux_combine_mode == LUX_COMBINE_AVG)
                                         ? (uint16_t)(lux_sum / valid_cnt)
                                         : lux_min;
            uint16_t threshold = r.max_lux + (was_active ? r.lux_hysteresis : 0);
            if (effective_lux > threshold)
                return false;
        }
    }

    return true;
}

void SceneEngine::evaluate(uint16_t current_minute, uint8_t current_wday)
{
    bool is_testing = (_test_rule_idx >= 0 && millis() < _test_until_ms);
    if (!is_testing)
        _test_rule_idx = -1;

    for (int l = 0; l < MAX_LAMPS; l++)
    {
        uint8_t lamp_bit = (1 << l);

        if (is_testing)
        {
            const SceneRule &tr = _rules[_test_rule_idx];
            if (tr.lamp_mask & lamp_bit)
            {
                _lamp_cmds[l].active = true;
                _lamp_cmds[l].matched_rule_id = tr.id;
                strncpy(_lamp_cmds[l].scene_name, tr.name, 19);
                _lamp_cmds[l].scene_name[19] = '\0';
                _lamp_cmds[l].power_on = (tr.target_mode != 0);
                _lamp_cmds[l].mode = (tr.target_mode == 0) ? 1 : tr.target_mode;
                _lamp_cmds[l].brightness = tr.target_bri;
                continue;
            }
        }

        if (!_auto_enabled)
        {
            _lamp_cmds[l].active = false;
            _lamp_cmds[l].matched_rule_id = -1;
            continue;
        }

        int8_t matched = -1;
        for (int r_idx = 0; r_idx < MAX_SCENE_RULES; r_idx++)
        {
            if ((_rules[r_idx].lamp_mask & lamp_bit) == 0)
                continue;
            bool was_active = (_lamp_cmds[l].matched_rule_id == r_idx);
            if (evaluateSingleRule(_rules[r_idx], current_minute, current_wday, was_active))
            {
                matched = r_idx;
                break;
            }
        }

        _lamp_cmds[l].active = true;
        _lamp_cmds[l].matched_rule_id = matched;
        if (matched >= 0)
        {
            const SceneRule &mr = _rules[matched];
            strncpy(_lamp_cmds[l].scene_name, mr.name, 19);
            _lamp_cmds[l].power_on = (mr.target_mode != 0);
            _lamp_cmds[l].mode = (mr.target_mode == 0) ? 1 : mr.target_mode;
            if (mr.target_bri == 0 && mr.max_lux > 0)
            {
                static float s_filtLux = -1.0f;
                static uint8_t s_lastAutoBri = 50;
                static unsigned long s_lastStepMs = 0;

                float raw_lx = (float)_nodes[0].lux;
                if (s_filtLux < 0.0f)
                    s_filtLux = raw_lx;
                else
                    s_filtLux = s_filtLux * 0.75f + raw_lx * 0.25f; // Плавний фільтр

                uint16_t cur_lx = (uint16_t)s_filtLux;
                uint8_t target_auto = (cur_lx >= mr.max_lux)
                                          ? 25
                                          : (uint8_t)(25 + ((uint32_t)(mr.max_lux - cur_lx) * 75) / mr.max_lux);
                target_auto = (target_auto / 10) * 10; // Крок 10% (20, 30, 40... 100%)
                if (target_auto < 20)
                    target_auto = 20;

                if (millis() - s_lastStepMs >= 2000UL && abs((int)target_auto - (int)s_lastAutoBri) >= 10)
                {
                    s_lastAutoBri = target_auto;
                    s_lastStepMs = millis();
                }
                _lamp_cmds[l].brightness = s_lastAutoBri;
            }
            else
            {
                _lamp_cmds[l].brightness = mr.target_bri;
            }
        }

        else
        {
            strncpy(_lamp_cmds[l].scene_name, "Idle", 19);
            _lamp_cmds[l].scene_name[19] = '\0';
            _lamp_cmds[l].power_on = false;
        }
    }
}

LampCommand SceneEngine::getLampCommand(uint8_t lamp_idx) const
{
    LampCommand cmd{};
    if (lamp_idx < MAX_LAMPS)
        cmd = _lamp_cmds[lamp_idx];
    return cmd;
}

SceneRule SceneEngine::getRuleCopy(uint8_t idx) const
{
    SceneRule r{};
    if (idx < MAX_SCENE_RULES)
        r = _rules[idx];
    return r;
}

NodeTelemetry SceneEngine::getNodeCopy(uint8_t idx) const
{
    NodeTelemetry n{};
    if (idx < MAX_NODES)
        n = _nodes[idx];
    return n;
}

void SceneEngine::triggerTestRule(uint8_t rule_idx, uint32_t duration_ms)
{
    if (rule_idx >= MAX_SCENE_RULES)
        return;
    _test_rule_idx = rule_idx;
    _test_until_ms = millis() + duration_ms;
}

bool SceneEngine::rulesFromJson(const JsonArrayConst &arr, bool persist)
{
    if (arr.size() != MAX_SCENE_RULES)
        return false;
    SceneRule temp[MAX_SCENE_RULES];
    memset(temp, 0, sizeof(temp));

    int idx = 0;
    for (JsonObjectConst o : arr)
    {
        temp[idx].id = idx;
        temp[idx].enabled = (o["e"] | 0) != 0;
        const char *nm = o["n"] | "Scene";
        strncpy(temp[idx].name, nm, 19);
        temp[idx].name[19] = '\0';
        temp[idx].lux_sensor_mask = o["ls"] | 0x01;
        temp[idx].lux_combine_mode = o["lc"] | 0;
        temp[idx].radar_mask = o["rm"] | 0x01;
        temp[idx].lamp_mask = o["lm"] | 0x01;
        temp[idx].start_minute = o["t1"] | 480;
        temp[idx].end_minute = o["t2"] | 1080;
        temp[idx].days_mask = o["d"] | 0x7F;
        temp[idx].max_lux = o["lx"] | 100;
        temp[idx].lux_hysteresis = o["hy"] | 25;
        temp[idx].target_mode = o["m"] | 1;
        temp[idx].target_bri = constrain((int)(o["b"] | 50), 0, 100);
        idx++;
    }

    memcpy(_rules, temp, sizeof(_rules));
    if (persist)
        _dirtyNvs = true;
    return true;
}
