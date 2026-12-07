#include <Arduino.h>
#include "config/config.h"
#include "config/scene_engine.h"
#include "display/display_lgfx.h"
#include "display/ui_manager.h"
#include "network/net_manager.h"
#include "network/node_manager.h"
#include "network/lamp_client.h"
#include "peripherals/sensor_climate.h"
#include "peripherals/radar_ld2410.h"
#include "system/sys_logger.h"

LGFX_GC9B72 lcd;
LampClient lampClient;

static bool last_btn_state = HIGH;
static unsigned long last_debounce_time = 0;
const unsigned long DEBOUNCE_DELAY = 50;

void handlePhysicalButton() {
    bool reading = digitalRead(BUTTON_PIN);

    if (reading != last_btn_state) {
        last_debounce_time = millis();
    }

    if ((millis() - last_debounce_time) > DEBOUNCE_DELAY) {
        static bool stable_btn_state = HIGH;
        if (reading != stable_btn_state) {
            stable_btn_state = reading;

            if (stable_btn_state == LOW) {
                bool was_sleeping = ui.isSleeping() || radar.isEcoActive();
                radar.manualWake();
                if (!was_sleeping) {
                    ui.nextScreen();
                }
            }
        }
    }
    last_btn_state = reading;
}

void setup() {
    Serial.begin(115200);
    delay(200);

    sys_log.log("Booting Climate Core OS...", LOG_INFO);

    pinMode(BUTTON_PIN, INPUT_PULLUP);

    ui.init();
    sys_log.log("Display GC9B72 (8-bit) OK", LOG_INFO);

    climateSensor.init();

    sceneEngine.begin();

    net_service.init();

    // Initialize multi-node registry after appConfig.load() inside net_service.init()
    nodeManager.begin();
}

void loop() {
    radar.update();

    lampClient.updatePresence(digitalRead(PIN_RADAR_OUT) == HIGH);

    handlePhysicalButton();

    climateSensor.update();

    static unsigned long last_scene_eval_ms = 0;
    if (millis() - last_scene_eval_ms >= 500UL) {
        last_scene_eval_ms = millis();

        bool has_lux = climateSensor.isBhReady();
        uint16_t lux_val = has_lux ? (uint16_t)climateSensor.getLux() : 0;
        bool has_rad = radar.isEnabled();
        bool pres_val = lampClient.userPresent;

        // Update built-in Hub sensors (Slot 0) and mark stale remote nodes offline
        sceneEngine.updateNode(0, has_lux, lux_val, has_rad, pres_val);
        sceneEngine.checkNodeTimeouts(30000UL);

        struct tm timeinfo;
        if (getLocalTime(&timeinfo, 0)) {
            uint16_t now_min = timeinfo.tm_hour * 60 + timeinfo.tm_min;
            uint8_t wday = (timeinfo.tm_wday == 0) ? 6 : (timeinfo.tm_wday - 1);
            sceneEngine.evaluate(now_min, wday);
        }

        // Commit deferred NVS writes safely on Core 1
        sceneEngine.loopTick();
        nodeManager.loopTick();
    }

    ui.tickAnimation();
    // Yield 1ms to FreeRTOS scheduler on Core 1 so async_tcp & IDLE1 never starve
    delay(1);
}