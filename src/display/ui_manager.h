#ifndef UI_MANAGER_H
#define UI_MANAGER_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include "display/display_lgfx.h"
#include "display/display_colors.h"
#include "../config/config.h"

class UIManager {
private:
    LGFX_Sprite _spr;
    uint8_t _current_screen;
    const uint8_t _total_screens;
    volatile uint8_t _screen_mask;

    mutable portMUX_TYPE _mux;

    float _target_indoor_temp;
    float _display_indoor_temp;
    float _indoor_hum;
    volatile bool _is_sleeping;

    float _target_outdoor_temp;
    float _display_outdoor_temp;
    float _outdoor_hum;
    float _outdoor_wind;
    bool _outdoor_dirty;

    float _display_lamp_bri;
    float _current_backlight;
    uint8_t _last_applied_bl;

    char _weather_cond[24];
    char _location_name[32];
    unsigned long _last_anim_time;

    void renderCurrentScreen();
    uint8_t computeTargetBacklight() const;
    void updateAutoBrightness(bool instant = false);
    void applyScreenResetEffects();

public:
    UIManager() : _spr(&lcd), _current_screen(0), _total_screens(SCREEN_COUNT),
                  _screen_mask(DEFAULT_SCREEN_MASK),
                  _mux(portMUX_INITIALIZER_UNLOCKED),
                  _target_indoor_temp(23.0f), _display_indoor_temp(-20.0f), _indoor_hum(45.0f),
                  _is_sleeping(false),
                  _target_outdoor_temp(18.0f), _display_outdoor_temp(-20.0f), _outdoor_hum(78.0f),
                  _outdoor_wind(0.0f), _outdoor_dirty(false), _display_lamp_bri(0.0f),
                  _current_backlight((float)LCD_BL_MAX), _last_applied_bl(LCD_BL_MAX),
                  _last_anim_time(0) {
        strlcpy(_weather_cond, "CLOUDY", sizeof(_weather_cond));
        strlcpy(_location_name, "KYIV", sizeof(_location_name));
    }

    void init();
    void nextScreen();
    void setScreenMask(uint8_t mask);
    uint8_t getScreenMask() const { return _screen_mask; }

    void setPowerSave(bool sleep);
    bool isSleeping() const { return _is_sleeping; }
    void setIndoorData(float temp, float hum, bool force_redraw = false);
    void setOutdoorData(float temp, float hum, float wind_ms, const char* condition = nullptr, const char* location = nullptr);
    
    void tickAnimation();
    uint8_t getCurrentScreen() const { return _current_screen; }
    uint8_t getCurrentBrightness() const { return _last_applied_bl; }
};

extern UIManager ui;

#endif // UI_MANAGER_H