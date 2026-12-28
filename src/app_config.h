#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <Arduino.h>

// =============================================================================
//  KONFIGURASI SISTEM & HARDWARE ESP32
// =============================================================================

// ---- Sistem ESP32 ----
constexpr uint32_t CPU_FREQ_MHZ        = 80;      // 80 MHz: stabil, dingin (<45°C), hemat daya
constexpr uint32_t WDT_TIMEOUT_MS      = 3000;    // Reset jika task FreeRTOS hang > 3 detik
constexpr uint32_t DEBUG_BAUD          = 115200;  // Serial Monitor debug baud

// ---- RS485 & Modbus RTU ----
constexpr int      RS485_RX_PIN        = 16;
constexpr int      RS485_TX_PIN        = 17;
constexpr uint32_t RS485_BAUD          = 9600;
constexpr uint32_t RS485_CONFIG        = SERIAL_8N1;
constexpr uint8_t  DEFAULT_SLAVE_ID    = 4;       // ID default unit ini (1 s.d. 6)
constexpr uint32_t MODBUS_TIMEOUT_MS   = 60000;   // Timeout komunikasi HMI (60 detik)

// ---- Pengaman Failsafe Offline ----
// Jika komunikasi dengan HMI terputus saat mode AUTO aktif, ESP32 tetap melanjutkan
// siklus shift dosing & irigasi aktif selama maksimal durasi di bawah ini.
// Setelah waktu ini terlampaui tanpa ada pesan dari HMI, seluruh relay dimatikan total.
// (Ubah angka ini di sini jika ingin mengubah batas durasi offline AUTO, 0 = tanpa batas).
constexpr uint32_t OFFLINE_AUTO_MAX_MIN = 60;     // Batas AUTO tanpa HMI (menit)

// ---- Relay ----
// Modul relay 4-channel umumnya bertipe Active-HIGH atau Active-LOW.
// Set RELAY_ACTIVE_LEVEL ke HIGH jika modul relay Anda Active-HIGH.
// Set RELAY_ACTIVE_LEVEL ke LOW jika modul relay Anda Active-LOW (umum pada modul Songle biru).
constexpr uint8_t  RELAY_ACTIVE_LEVEL   = HIGH; // HIGH = Active-HIGH, LOW = Active-LOW
constexpr uint8_t  RELAY_INACTIVE_LEVEL = (RELAY_ACTIVE_LEVEL == HIGH) ? LOW : HIGH;

constexpr uint8_t  RELAY_COUNT          = 4;
constexpr uint8_t  RELAY_PINS[RELAY_COUNT] = {
  18,  // Relay 0: Pupuk A
  19,  // Relay 1: Pupuk B
  22,  // Relay 2: Koreksi pH
  23   // Relay 3: Pompa Irigasi
};

// ---- Pin Sensor ----
constexpr int TDS_PIN                  = 36;  // ADC1_CH0 (Sensor_VP)
constexpr int PH_PIN                   = 39;  // ADC1_CH3 (Sensor_VN)

// ---- Sampling & Filter Sensor ----
constexpr uint8_t  ADC_SAMPLES         = 30;    // Oversampling trimmed-mean per pembacaan
constexpr float    EMA_ALPHA           = 0.2f;  // Koefisien filter EMA
constexpr uint32_t SAMPLE_INTERVAL_MS  = 100;   // Interval sampling sensor & dosing logic (100 ms)
constexpr uint32_t DEBUG_INTERVAL_MS   = 1000;  // Interval log Serial Monitor (1 detik)
constexpr uint32_t FS_DEBOUNCE_MS      = 3000;  // Debounce penulisan LittleFS (3 detik)

// ---- Sensor TDS (Signal Transmitter Board) ----
// Input: 3.3V, Output: 0 ~ 2.3V, TDS Range: 0 ~ 1000 ppm (raw cap 1200 agar tidak clipping sebelum kalibrasi 2-titik)
constexpr float TDS_MAX_PPM            = 1200.0f;
constexpr float TDS_K_VALUE            = 1.0f;
constexpr float TDS_FACTOR             = 0.5f;

// ---- Sensor pH PH-4502C ----
constexpr float PH_NEUTRAL_VOLTAGE     = 2.50f;  // Default tegangan Po saat pH 7.00 (2500 mV)
constexpr float PH_VOLT_PER_PH         = 0.18f;  // Default kemiringan respon (180 mV/pH)
constexpr float PH_DIVIDER_RATIO       = 2.0f;   // 2.0 untuk pembagi tegangan 10k + 10k ke GPIO39

constexpr float TEMP_DEFAULT_C         = 25.0f;  // Suhu kompensasi TDS tetap (sensor suhu tidak dipakai)

#endif // APP_CONFIG_H
