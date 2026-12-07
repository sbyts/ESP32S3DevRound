#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// --- DISPLAY DIMENSIONS ---
#define SCREEN_WIDTH  360
#define SCREEN_HEIGHT 360

// --- DISPLAY SPI & CONTROL PINS (GC9B72) ---
#define LCD_SCLK_PIN  12
#define LCD_MOSI_PIN  11
#define LCD_MISO_PIN  13
#define LCD_DC_PIN    9
#define LCD_CS_PIN    10
#define LCD_RST_PIN   8
#define LCD_BL_PIN    14

// --- DISPLAY BACKLIGHT PWM ---
#define LCD_BL_FREQ   12000  // 12 kHz anti-flicker frequency
#define LCD_BL_CHAN   1      // PWM channel
#define LCD_BL_MIN    35     // Minimum display brightness in darkness (0..255)
#define LCD_BL_MAX    255    // Maximum display brightness in daylight (0..255)

// --- I2C BUS (SHT31 + BH1750) ---
#define I2C_SDA_PIN   15     // Freed from unused RGB LED
#define I2C_SCL_PIN   16     // Freed from unused RGB LED
#define I2C_FREQ_HZ   400000 // 400 kHz Fast-Mode I2C

// --- BUTTON & PRESENCE RADAR ---
#define BUTTON_PIN    18     // Pushbutton (connected to GND, INPUT_PULLUP)
#define PIN_RADAR_OUT 6      // HLK-LD2410 digital presence output

// --- SMART AUTOMATION & LAMP LINK DEFAULTS ---
#define DEFAULT_LAMP_URL      "http://ridy-lamp.local"
#define DEFAULT_LAMP_KEY      "ridy-desk-2026"
#define DEFAULT_LAMP_DELAY    10   // Lamp auto-off delay in seconds
#define DEFAULT_SCREEN_DELAY  15   // Station display sleep delay in seconds
#define DEFAULT_LUX_THRESHOLD 40   // Ambient light threshold (lux) for lamp trigger


// Total number of UI screens and full visibility bitmask
constexpr uint8_t SCREEN_COUNT = 7;
constexpr uint8_t SCREEN_MASK_ALL = (1 << SCREEN_COUNT) - 1; // 0x7F (0b01111111)

// Screen indices (0..6)
enum ScreenId : uint8_t {
    SCR_CLIMATE     = 0, // Screen 1: Dual-Arc Climate Dashboard
    SCR_ANALOG      = 1, // Screen 2: Capsule Analog Watch
    SCR_CHRONO      = 2, // Screen 3: Digital Chronograph
    SCR_NET_SYS     = 3, // Screen 4: System & Network Console
    SCR_CAL_GRID_1  = 4, // Screen 5: Color Calibration Grid #1
    SCR_CAL_GRID_2  = 5, // Screen 6: Color Calibration Grid #2
    SCR_LAMP_LINK   = 6  // Screen 7: Smart Lamp Telemetry
};

// Helper to convert ScreenId enum to bitmask bit
constexpr uint8_t scrBit(ScreenId id) {
    return (1 << static_cast<uint8_t>(id));
}

// Default active screens: main screens enabled, service calibration grids (5 & 6) disabled
constexpr uint8_t DEFAULT_SCREEN_MASK = 
    scrBit(SCR_CLIMATE) | 
    scrBit(SCR_ANALOG)  | 
    scrBit(SCR_CHRONO)  | 
    scrBit(SCR_NET_SYS) | 
    scrBit(SCR_LAMP_LINK); // 0x5F

// Failsafe mask if user disables all screens
constexpr uint8_t FALLBACK_SCREEN_MASK = scrBit(SCR_CLIMATE); // 0x01

// NVS key for persistent screen visibility mask
constexpr const char* NVS_KEY_SCREEN_MASK = "scr_mask";

// Multi-node expansion limits (Phase 3: ESP-NOW Mesh)
#ifndef MAX_LAMPS
constexpr uint8_t MAX_LAMPS   = 8;
#endif

#ifndef MAX_SENSORS
constexpr uint8_t MAX_SENSORS = 8;
#endif

#endif // CONFIG_H