#include "tft_display.h"
#include "pins.h"
#include "config.h"

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <string.h>

static Adafruit_ILI9341 tft = Adafruit_ILI9341(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

static char lastSafety[16] = "";
static char lastZone[16] = "";
static int lastRssi = -999;
static char lastFatigue[16] = "";
static char lastFall[24] = "";
static char lastEmerg[20] = "";
static float lastHr = -1.0f;
static float lastAcc = -1.0f;
static int lastMqttState = -1; // -1 = belum digambar, 0 = OFF, 1 = ON

static uint16_t getSafetyColor(const char* status) {
    if (strcmp(status, "DANGER") == 0) return ILI9341_RED;
    if (strcmp(status, "WARNING") == 0) return ILI9341_ORANGE;
    return ILI9341_DARKGREEN;
}

bool initTFTDisplay() {
    tft.begin();
    tft.setRotation(1);
    tft.fillScreen(ILI9341_BLACK);

    // 1. Header Bar
    tft.fillRect(0, 0, 320, 34, ILI9341_NAVY);
    tft.setTextColor(ILI9341_WHITE);
    tft.setTextSize(2);
    tft.setCursor(10, 9);
    tft.print("SAFEWORK");

    tft.setTextColor(ILI9341_CYAN);
    tft.setTextSize(1);
    tft.setCursor(140, 7);
    tft.print(DEVICE_ID);
    tft.setCursor(140, 19);
    tft.print(DATA_SOURCE_LABEL);

    // 2. Kerangka Kotak Metrik 2x2
    tft.drawRect(8, 82, 148, 58, ILI9341_DARKGREY);
    tft.setTextColor(ILI9341_LIGHTGREY);
    tft.setTextSize(1);
    tft.setCursor(16, 89);
    tft.print("HEART RATE (MAX30102)");

    tft.drawRect(164, 82, 148, 58, ILI9341_DARKGREY);
    tft.setCursor(172, 89);
    tft.print("BLE WORK ZONE");

    tft.drawRect(8, 148, 148, 58, ILI9341_DARKGREY);
    tft.setCursor(16, 155);
    tft.print("ACCEL MAG (MPU6050)");

    tft.drawRect(164, 148, 148, 58, ILI9341_DARKGREY);
    tft.setCursor(172, 155);
    tft.print("FATIGUE STATUS");

    // 3. Footer Bar
    tft.drawFastHLine(0, 214, 320, ILI9341_DARKGREY);

    return true;
}

void renderDashboardScreen(const SystemState& state) {
    // Update Indikator Status MQTT di Pojok Kanan Atas Header
    int currentMqtt = state.mqtt_connected ? 1 : 0;
    if (currentMqtt != lastMqttState) {
        lastMqttState = currentMqtt;
        tft.fillRect(236, 6, 78, 22, currentMqtt ? ILI9341_DARKGREEN : ILI9341_MAROON);
        tft.setTextColor(ILI9341_WHITE);
        tft.setTextSize(1);
        tft.setCursor(244, 13);
        tft.print(currentMqtt ? "MQTT: ON" : "MQTT: OFF");
    }

    // Update Banner Status Keselamatan
    if (strcmp(lastSafety, state.safety_status) != 0) {
        strncpy(lastSafety, state.safety_status, sizeof(lastSafety) - 1);
        uint16_t bg = getSafetyColor(state.safety_status);
        tft.fillRect(8, 40, 304, 34, bg);
        tft.setTextColor(ILI9341_WHITE);
        tft.setTextSize(2);
        tft.setCursor(20, 49);
        tft.printf("STATUS: %s", state.safety_status);
    }

    // Update Heart Rate
    if (fabsf(state.heart_rate - lastHr) >= 0.2f) {
        lastHr = state.heart_rate;
        tft.fillRect(14, 105, 136, 28, ILI9341_BLACK);
        tft.setTextColor(ILI9341_GREEN);
        tft.setTextSize(2);
        tft.setCursor(16, 110);
        tft.printf("%.1f BPM", state.heart_rate);
    }

    // Update BLE Zone + Nama Area + RSSI
    if (strcmp(lastZone, state.zone) != 0 || abs(state.rssi - lastRssi) >= 2) {
        strncpy(lastZone, state.zone, sizeof(lastZone) - 1);
        lastRssi = state.rssi;

        tft.fillRect(170, 101, 138, 35, ILI9341_BLACK);
        tft.setTextColor(state.beacon_visible ? ILI9341_CYAN : ILI9341_ORANGE);
        tft.setTextSize(2);
        tft.setCursor(172, 103);
        tft.print(state.beacon_visible ? state.zone : "NO BEACON");

        tft.setTextColor(ILI9341_LIGHTGREY);
        tft.setTextSize(1);
        tft.setCursor(172, 124);
        if (state.beacon_visible) {
            tft.printf("%s (%ddBm)", state.zone_name, state.rssi);
        } else {
            tft.print("Out of Range");
        }
    }

    // Update Accel Magnitude
    if (fabsf(state.acc_mag - lastAcc) >= 0.05f) {
        lastAcc = state.acc_mag;
        tft.fillRect(14, 171, 136, 28, ILI9341_BLACK);
        tft.setTextColor(ILI9341_YELLOW);
        tft.setTextSize(2);
        tft.setCursor(16, 176);
        tft.printf("%.2f m/s2", state.acc_mag);
    }

    // Update Fatigue Status
    if (strcmp(lastFatigue, state.fatigue_status) != 0) {
        strncpy(lastFatigue, state.fatigue_status, sizeof(lastFatigue) - 1);
        tft.fillRect(170, 171, 136, 28, ILI9341_BLACK);
        tft.setTextColor(ILI9341_WHITE);
        tft.setTextSize(2);
        tft.setCursor(172, 176);
        tft.printf("%s", state.fatigue_status);
    }

    // Update Footer
    if (strcmp(lastFall, state.fall_status) != 0 || strcmp(lastEmerg, state.emergency_status) != 0) {
        strncpy(lastFall, state.fall_status, sizeof(lastFall) - 1);
        strncpy(lastEmerg, state.emergency_status, sizeof(lastEmerg) - 1);
        tft.fillRect(0, 218, 320, 22, ILI9341_BLACK);
        tft.setTextColor(strcmp(state.emergency_status, "INACTIVE") == 0 ? ILI9341_LIGHTGREY : ILI9341_YELLOW);
        tft.setTextSize(1);
        tft.setCursor(10, 223);
        tft.printf("FALL: %s | EMRG: %s", state.fall_status, state.emergency_status);
    }
}