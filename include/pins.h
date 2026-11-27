#ifndef PINS_H
#define PINS_H

// --- I2C Bus (MPU6050: 0x68, MAX30102: 0x57) ---
#define PIN_I2C_SDA         21
#define PIN_I2C_SCL         22
#define I2C_ADDR_MPU6050    0x68
#define I2C_ADDR_MAX30102   0x57

// --- SPI TFT Display (ST7789 hardware / ILI9341 Wokwi) ---
#define PIN_TFT_SCLK        18
#define PIN_TFT_MOSI        23
#define PIN_TFT_MISO        19
#define PIN_TFT_CS          5
#define PIN_TFT_DC          16
#define PIN_TFT_RST         4

// --- Emergency & Feedback ---
#define PIN_BTN_SOS         27
#define PIN_BTN_CANCEL      14
#define PIN_VIBRATION_LED   25
#define PIN_BUZZER          26

// --- Input Kontrol Simulasi Wokwi (ADC1 - Aman saat Wi-Fi aktif) ---
#define PIN_SIM_HR_POT      34
#define PIN_SIM_ZONE_POT    35

#endif // PINS_H