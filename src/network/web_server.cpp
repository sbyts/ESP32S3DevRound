#include "web_server.h"
#include "app_config.h"
#include "web_ui.h"
#include "lamp_client.h"
#include "node_manager.h"
#include "espnow_link.h"
#include "../display/ui_manager.h"
#include "../config/scene_engine.h"
#include "../peripherals/sensor_climate.h"
#include "../peripherals/radar_ld2410.h"
#include "../system/sys_logger.h"
#include <WiFi.h>
#include <ArduinoJson.h>

WebAdminServer webAdmin;

String WebAdminServer::formatUptime(uint32_t sec)
{
    uint32_t days = sec / 86400;
    uint32_t hrs = (sec / 3600) % 24;
    uint32_t mins = (sec / 60) % 60;
    uint32_t secs = sec % 60;

    String res = String(days) + "d ";
    res += (hrs < 10 ? "0" : "") + String(hrs) + ":";
    res += (mins < 10 ? "0" : "") + String(mins) + ":";
    res += (secs < 10 ? "0" : "") + String(secs);
    return res;
}

bool WebAdminServer::checkAuth(AsyncWebServerRequest *request)
{
    if (!request->authenticate("admin", appConfig.adminPass.c_str()))
    {
        request->requestAuthentication("Climate Core OS");
        return false;
    }
    return true;
}

void WebAdminServer::begin()
{
    _server.on("/", HTTP_GET, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;

        struct ChunkPart { const char* ptr; size_t len; };
        static const ChunkPart parts[5] = {
            { WEB_HTML_HEAD, sizeof(WEB_HTML_HEAD) - 1 },
            { WEB_CSS,       sizeof(WEB_CSS) - 1 },
            { WEB_HTML_BODY, sizeof(WEB_HTML_BODY) - 1 },
            { WEB_JS,        sizeof(WEB_JS) - 1 },
            { WEB_HTML_FOOT, sizeof(WEB_HTML_FOOT) - 1 }
        };

        struct StreamState { uint8_t partIdx = 0; size_t offset = 0; };
        StreamState* st = new StreamState();

        AsyncWebServerResponse *response = request->beginChunkedResponse("text/html",
            [st](uint8_t *buffer, size_t maxLen, size_t index) -> size_t {
                while (st->partIdx < 5) {
                    size_t rem = parts[st->partIdx].len - st->offset;
                    if (rem > 0) {
                        size_t toCopy = (rem < maxLen) ? rem : maxLen;
                        memcpy_P(buffer, parts[st->partIdx].ptr + st->offset, toCopy);
                        st->offset += toCopy;
                        return toCopy;
                    }
                    st->partIdx++;
                    st->offset = 0;
                }
                delete st;
                return 0;
            });
        request->send(response); });

    _server.on("/api/telemetry", HTTP_GET, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;

        AsyncResponseStream *res = request->beginResponseStream("application/json");
        String ip_str = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
        uint32_t total_kb = ESP.getHeapSize() / 1024;
        uint32_t free_kb  = ESP.getFreeHeap() / 1024;

        res->print("{");
        res->printf("\"ip\":\"%s\",", ip_str.c_str());
        res->printf("\"uptime\":\"%s\",", formatUptime(millis() / 1000).c_str());
        res->printf("\"total_kb\":%u,", total_kb);
        res->printf("\"free_kb\":%u,", free_kb);
        res->printf("\"used_kb\":%u,", total_kb - free_kb);
        res->printf("\"min_kb\":%u,", ESP.getMinFreeHeap() / 1024);
        res->printf("\"cpu\":%u,", ESP.getCpuFreqMHz());
        res->printf("\"temp\":\"%.1f\",", temperatureRead());
        res->printf("\"rssi\":%d,", (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0);
        res->printf("\"boots\":%u,", appConfig.bootCount);
        res->printf("\"room_t\":\"%.1f\",", climateSensor.getTemperature());
        res->printf("\"room_h\":%.0f,", climateSensor.getHumidity());
        res->printf("\"lux\":%.0f,", climateSensor.getLux());
        res->printf("\"sht_ok\":%s,", climateSensor.isShtReady() ? "true" : "false");
        res->printf("\"bh_ok\":%s,", climateSensor.isBhReady() ? "true" : "false");
        res->print("\"logs\":[");

        uint8_t cnt = sys_log.getCount();
        for (uint8_t i = 0; i < cnt; i++)
        {
            LogEntry entry = sys_log.getEntry(i);
            String clean_txt = entry.text;
            clean_txt.replace("\\", "\\\\");
            clean_txt.replace("\"", "'");
            res->printf("{\"txt\":\"%s\",\"lvl\":%d}", clean_txt.c_str(), (int)entry.level);
            if (i + 1 < cnt) res->print(",");
        }
        res->print("]}");
        request->send(res); });

    _server.on("/api/scenes/test", HTTP_ANY, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;
        if (request->hasParam("id")) {
            uint8_t id = request->getParam("id")->value().toInt();
            sceneEngine.triggerTestRule(id, 5000);
            sys_log.log("Test Scene #" + String(id + 1), LOG_INFO);
        }
        request->send(200, "application/json", "{\"ok\":1}"); });

    _server.on("/api/scenes/unlock", HTTP_ANY, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;
        lampClient.requestUnlockOvr();
        request->send(200, "application/json", "{\"ok\":1}"); });

    _server.on("/api/scenes/save", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return; }, NULL, [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total)
               {
        if (!request->authenticate("admin", appConfig.adminPass.c_str())) {
            request->send(401, "application/json", "{\"err\":\"auth\"}");
            return;
        }
        static char bodyBuf[2048];
        if (total >= sizeof(bodyBuf)) { request->send(413); return; }
        memcpy(bodyBuf + index, data, len);
        if (index + len != total) return;
        bodyBuf[total] = '\0';

        JsonDocument doc;
        if (deserializeJson(doc, bodyBuf) == DeserializationError::Ok) {
            if (!doc["auto"].isNull()) sceneEngine.setAutoEnabled((doc["auto"] | 1) == 1, false);
            if (doc["rules"].is<JsonArray>()) sceneEngine.rulesFromJson(doc["rules"].as<JsonArrayConst>(), false);
            sceneEngine.markDirtyForSave();
            request->send(200, "application/json", "{\"ok\":1}");
        } else {
            request->send(400, "application/json", "{\"err\":\"json\"}");
        } });

    _server.on("/api/scenes", HTTP_GET, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;

        static char jsonBuf[2560];
        int pos = snprintf(jsonBuf, sizeof(jsonBuf),
            "{\"auto\":%d,\"active_id\":%d,\"lamp_online\":%s,\"lamp_on\":%s,\"lamp_ovr\":%s,\"rules\":[",
            sceneEngine.isAutoEnabled() ? 1 : 0,
            sceneEngine.getPrimaryActiveRule(),
            lampClient.online ? "true" : "false",
            lampClient.isOn ? "true" : "false",
            lampClient.ovrLocked ? "true" : "false");

        for (uint8_t i = 0; i < MAX_SCENE_RULES; i++) {
            SceneRule r = sceneEngine.getRuleCopy(i);
            r.name[sizeof(r.name) - 1] = '\0';
            pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos,
                "{\"i\":%u,\"e\":%d,\"n\":\"%s\",\"ls\":%u,\"lc\":%u,\"rm\":%u,\"lm\":%u,\"t1\":%u,\"t2\":%u,\"d\":%u,\"lx\":%u,\"hy\":%u,\"m\":%u,\"b\":%u}%s",
                r.id, r.enabled ? 1 : 0, r.name,
                r.lux_sensor_mask, r.lux_combine_mode, r.radar_mask, r.lamp_mask,
                r.start_minute, r.end_minute, r.days_mask,
                r.max_lux, r.lux_hysteresis, r.target_mode, r.target_bri,
                (i + 1 < MAX_SCENE_RULES) ? "," : "");
            if (pos >= (int)sizeof(jsonBuf) - 320) break;
        }

        pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos, "],\"nodes\":[");
        bool firstNode = true;
        for (uint8_t s = 0; s < MAX_SENSORS; s++) {
            SensorSlotConfig scfg = nodeManager.getSensorConfig(s);
            if (!scfg.enabled && s != 0) continue;
            NodeTelemetry nt = sceneEngine.getNodeCopy(s);
            pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos,
                "%s{\"id\":%u,\"on\":%d,\"hl\":%d,\"hr\":%d,\"lux\":%u,\"pr\":%d,\"lbl\":\"%s\"}",
                firstNode ? "" : ",",
                s,
                nt.online ? 1 : 0,
                scfg.has_lux ? 1 : 0,
                scfg.has_radar ? 1 : 0,
                nt.lux,
                nt.presence ? 1 : 0,
                scfg.label);
            firstNode = false;
            if (pos >= (int)sizeof(jsonBuf) - 180) break;
        }

        pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos, "],\"lamps\":[");
        bool firstLamp = true;
        for (uint8_t l = 0; l < MAX_LAMPS; l++) {
            LampSlotConfig lcfg = nodeManager.getLampConfig(l);
            if (!lcfg.enabled && l != 0) continue;
            bool is_on = (l == 0 && lcfg.transport == TRANSPORT_HTTP) ? lampClient.online : nodeManager.getLampState(l).online;
            bool is_ovr = (l == 0 && lcfg.transport == TRANSPORT_HTTP) ? lampClient.ovrLocked : nodeManager.getLampState(l).ovr_locked;
            pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos,
                "%s{\"id\":%u,\"on\":%d,\"ovr\":%d,\"lbl\":\"%s\"}",
                firstLamp ? "" : ",",
                l, is_on ? 1 : 0, is_ovr ? 1 : 0, lcfg.label);
            firstLamp = false;
            if (pos >= (int)sizeof(jsonBuf) - 120) break;
        }
        pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos, "]}");

        request->send(200, "application/json", jsonBuf); });

    // Multi-node Mesh & Lamp management API (register specific subpaths before /api/nodes)
    _server.on("/api/nodes/unlock", HTTP_ANY, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;
        uint8_t slot = request->hasParam("slot") ? request->getParam("slot")->value().toInt() : 0;
        LampSlotConfig lcfg = nodeManager.getLampConfig(slot);
        if (slot == 0 && lcfg.transport == TRANSPORT_HTTP) {
            lampClient.requestUnlockOvr();
        } else {
            espNowLink.requestUnlockLamp(slot);
        }
        request->send(200, "application/json", "{\"ok\":1}"); });

    _server.on("/api/nodes/save", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return; }, NULL, [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total)
               {
        if (!request->authenticate("admin", appConfig.adminPass.c_str())) {
            request->send(401, "application/json", "{\"err\":\"auth\"}");
            return;
        }
        static char bodyBuf[2048];
        if (total >= sizeof(bodyBuf)) { request->send(413); return; }
        memcpy(bodyBuf + index, data, len);
        if (index + len != total) return;
        bodyBuf[total] = '\0';

        JsonDocument doc;
        if (deserializeJson(doc, bodyBuf) == DeserializationError::Ok) {
            if (doc["lamps"].is<JsonArray>()) {
                for (JsonObjectConst o : doc["lamps"].as<JsonArrayConst>()) {
                    uint8_t id = o["id"] | 255;
                    if (id >= MAX_LAMPS) continue;
                    LampSlotConfig cfg = nodeManager.getLampConfig(id);
                    cfg.enabled = (o["en"] | 0) != 0;
                    cfg.transport = o["tr"] | TRANSPORT_NONE;
                    strlcpy(cfg.label, o["lbl"] | "Lamp", sizeof(cfg.label));
                    NodeManager::parseMac(o["mac"] | "", cfg.mac);
                    strlcpy(cfg.http_url, o["url"] | "", sizeof(cfg.http_url));
                    strlcpy(cfg.http_key, o["key"] | "", sizeof(cfg.http_key));
                    cfg.off_delay_sec = o["dly"] | DEFAULT_LAMP_DELAY;
                    nodeManager.setLampConfig(id, cfg, false);

                    // Keep legacy AppConfig synced for Slot 0 HTTP lamp
                    if (id == 0 && cfg.transport == TRANSPORT_HTTP) {
                        appConfig.setLampUrl(cfg.http_url);
                        appConfig.setLampKey(cfg.http_key);
                        appConfig.setLampDelay(cfg.off_delay_sec);
                        lampClient.begin(appConfig.lampUrl, appConfig.lampKey, appConfig.lampDelaySec);
                    }
                }
            }
            if (doc["sensors"].is<JsonArray>()) {
                for (JsonObjectConst o : doc["sensors"].as<JsonArrayConst>()) {
                    uint8_t id = o["id"] | 255;
                    if (id == 0 || id >= MAX_SENSORS) continue; // Slot 0 is built-in Hub
                    SensorSlotConfig scfg = nodeManager.getSensorConfig(id);
                    scfg.enabled = (o["en"] | 0) != 0;
                    strlcpy(scfg.label, o["lbl"] | "Sensor", sizeof(scfg.label));
                    NodeManager::parseMac(o["mac"] | "", scfg.mac);
                    scfg.has_lux = (o["hl"] | 0) != 0;
                    scfg.has_radar = (o["hr"] | 0) != 0;
                    nodeManager.setSensorConfig(id, scfg, false);
                }
            }
            nodeManager.markDirtyForSave();
            request->send(200, "application/json", "{\"ok\":1}");
        } else {
            request->send(400, "application/json", "{\"err\":\"json\"}");
        } });

    _server.on("/api/nodes", HTTP_GET, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;

        static char jsonBuf[2560];
        char macStr[18];
        int pos = snprintf(jsonBuf, sizeof(jsonBuf), "{\"ch\":%u,\"lamps\":[", espNowLink.getActiveChannel());

        for (uint8_t l = 0; l < MAX_LAMPS; l++) {
            LampSlotConfig cfg = nodeManager.getLampConfig(l);
            NodeManager::formatMac(cfg.mac, macStr);
            bool online = (l == 0 && cfg.transport == TRANSPORT_HTTP) ? lampClient.online : nodeManager.getLampState(l).online;
            bool ovr = (l == 0 && cfg.transport == TRANSPORT_HTTP) ? lampClient.ovrLocked : nodeManager.getLampState(l).ovr_locked;

            pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos,
                "%s{\"id\":%u,\"en\":%d,\"tr\":%u,\"lbl\":\"%s\",\"mac\":\"%s\",\"url\":\"%s\",\"key\":\"%s\",\"dly\":%u,\"on\":%d,\"ovr\":%d}",
                (l > 0) ? "," : "", l, cfg.enabled ? 1 : 0, cfg.transport, cfg.label,
                macStr, cfg.http_url, cfg.http_key, cfg.off_delay_sec, online ? 1 : 0, ovr ? 1 : 0);
            if (pos >= (int)sizeof(jsonBuf) - 240) break;
        }

        pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos, "],\"sensors\":[");
        for (uint8_t s = 0; s < MAX_SENSORS; s++) {
            SensorSlotConfig scfg = nodeManager.getSensorConfig(s);
            NodeManager::formatMac(scfg.mac, macStr);
            NodeTelemetry nt = sceneEngine.getNodeCopy(s);
            pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos,
                "%s{\"id\":%u,\"en\":%d,\"lbl\":\"%s\",\"mac\":\"%s\",\"hl\":%d,\"hr\":%d,\"on\":%d,\"lux\":%u,\"pr\":%d}",
                (s > 0) ? "," : "", s, scfg.enabled ? 1 : 0, scfg.label,
                macStr, scfg.has_lux ? 1 : 0, scfg.has_radar ? 1 : 0,
                nt.online ? 1 : 0, nt.lux, nt.presence ? 1 : 0);
            if (pos >= (int)sizeof(jsonBuf) - 200) break;
        }

        pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos, "],\"disc\":[");
        bool firstDisc = true;
        for (uint8_t d = 0; d < MAX_DISCOVERED_NODES; d++) {
            DiscoveredNode dn = nodeManager.getDiscovered(d);
            if (!dn.valid) continue;
            NodeManager::formatMac(dn.mac, macStr);
            pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos,
                "%s{\"mac\":\"%s\",\"type\":%u,\"caps\":%u,\"rssi\":%d,\"lbl\":\"%s\"}",
                firstDisc ? "" : ",", macStr, dn.node_type, dn.caps_mask, dn.rssi, dn.default_name);
            firstDisc = false;
            if (pos >= (int)sizeof(jsonBuf) - 120) break;
        }
        pos += snprintf(jsonBuf + pos, sizeof(jsonBuf) - pos, "]}");

        request->send(200, "application/json", jsonBuf); });

    _server.on("/api/config", HTTP_GET, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;

        AsyncResponseStream *res = request->beginResponseStream("application/json");
        String clean_city = appConfig.city;
        clean_city.replace("\"", "'");
        String clean_lamp_url = appConfig.lampUrl;
        clean_lamp_url.replace("\"", "'");
        String clean_lamp_key = appConfig.lampKey;
        clean_lamp_key.replace("\"", "'");

        res->print("{");
        res->printf("\"city\":\"%s\",", clean_city.c_str());
        res->printf("\"radar_en\":%s,", appConfig.radarEnabled ? "true" : "false");
        res->printf("\"eco_wifi\":%s,", appConfig.ecoWifiOff ? "true" : "false");
        res->printf("\"screen_delay\":%u,", appConfig.screenDelaySec);
        res->printf("\"scr_mask\":%u,", appConfig.screenMask);
        res->printf("\"lamp_url\":\"%s\",", clean_lamp_url.c_str());
        res->printf("\"lamp_key\":\"%s\",", clean_lamp_key.c_str());
        res->printf("\"lamp_delay\":%u,", appConfig.lampDelaySec);
        res->printf("\"lamp_auto\":%s,", appConfig.lampAutoPresence ? "true" : "false");
        res->printf("\"lux_thresh\":%u,", appConfig.luxThreshold);
        res->print("\"networks\":[");

        for (uint8_t i = 0; i < appConfig.netCount; i++)
        {
            String clean_ssid = appConfig.networks[i].ssid;
            clean_ssid.replace("\"", "'");
            res->printf("{\"ssid\":\"%s\"}", clean_ssid.c_str());
            if (i + 1 < appConfig.netCount) res->print(",");
        }
        res->print("]}");
        request->send(res); });

    _server.on("/api/save", HTTP_POST, [this](AsyncWebServerRequest *request)
               {
        if (!checkAuth(request)) return;
        request->send(200, "text/plain", "OK"); }, NULL, [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total)
               {
        if (!request->authenticate("admin", appConfig.adminPass.c_str())) return;

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, data, len);
        if (!err)
        {
            const char* new_city = doc["city"] | "";
            if (strlen(new_city) > 0)
            {
                appConfig.setCity(new_city);
            }

            const char* new_pass = doc["admin_pass"] | "";
            if (strlen(new_pass) > 0)
            {
                appConfig.setAdminPass(new_pass);
            }

            if (!doc["radar_en"].isNull())
            {
                appConfig.setRadarEnabled(doc["radar_en"] | false);
            }

            if (!doc["eco_wifi"].isNull())
            {
                appConfig.setEcoWifiOff(doc["eco_wifi"] | false);
            }

            if (!doc["screen_delay"].isNull())
            {
                appConfig.setScreenDelay(doc["screen_delay"] | DEFAULT_SCREEN_DELAY);
            }

            if (!doc["scr_mask"].isNull())
            {
                uint8_t newMask = doc["scr_mask"] | DEFAULT_SCREEN_MASK;
                appConfig.setScreenMask(newMask);
                ui.setScreenMask(appConfig.screenMask);
            }

            const char* new_lamp_url = doc["lamp_url"] | "";
            if (strlen(new_lamp_url) > 0)
            {
                appConfig.setLampUrl(new_lamp_url);
            }

            const char* new_lamp_key = doc["lamp_key"] | "";
            if (strlen(new_lamp_key) > 0)
            {
                appConfig.setLampKey(new_lamp_key);
            }

            if (!doc["lamp_delay"].isNull())
            {
                appConfig.setLampDelay(doc["lamp_delay"] | DEFAULT_LAMP_DELAY);
            }

            if (!doc["lamp_auto"].isNull())
            {
                appConfig.setLampAuto(doc["lamp_auto"] | true);
            }

            if (!doc["lux_thresh"].isNull())
            {
                appConfig.setLuxThreshold(doc["lux_thresh"] | DEFAULT_LUX_THRESHOLD);
            }

            if (doc["networks"].is<JsonArray>())
            {
                JsonArray arr = doc["networks"].as<JsonArray>();
                WifiCreds updated_nets[AppConfig::MAX_WIFI_NETWORKS];
                uint8_t updated_count = 0;

                for (JsonObject n : arr)
                {
                    if (updated_count < AppConfig::MAX_WIFI_NETWORKS)
                    {
                        String s = String(n["ssid"] | "");
                        String p = String(n["pass"] | "");
                        if (s.length() > 0)
                        {
                            updated_nets[updated_count].ssid = s;
                            if (p.length() > 0)
                            {
                                updated_nets[updated_count].pass = p;
                            }
                            else
                            {
                                String existing_pass = "";
                                for (uint8_t k = 0; k < appConfig.netCount; k++)
                                {
                                    if (appConfig.networks[k].ssid == s)
                                    {
                                        existing_pass = appConfig.networks[k].pass;
                                        break;
                                    }
                                }
                                updated_nets[updated_count].pass = existing_pass;
                            }
                            updated_count++;
                        }
                    }
                }

                appConfig.netCount = updated_count;
                for (uint8_t i = 0; i < appConfig.netCount; i++)
                {
                    appConfig.networks[i] = updated_nets[i];
                }
                appConfig.saveWiFiNetworks();
            }

            sys_log.log("Web config saved. Rebooting...", LOG_NET);
            delay(500);
            ESP.restart();
        } });

    _server.begin();
    sys_log.log("Web Server started (Auth ON)", LOG_INFO);
}
