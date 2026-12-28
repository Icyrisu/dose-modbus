#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>
#include "app_config.h"
#include "modbus_map.h"

// =============================================================================
//  STRUKTUR DATA PENGATURAN PARAMETER & PERSISTENSI LITTLEFS
// =============================================================================

struct Settings {
  // Kalibrasi TDS 2 Titik (HMI)
  float tds_x1;
  float tds_y1;
  float tds_x2;
  float tds_y2;

  // Kalibrasi pH 2 Titik (HMI)
  float ph_x1;
  float ph_y1;
  float ph_x2;
  float ph_y2;

  // Kalibrasi Hardware pH via Serial CLI (tersimpan di LittleFS)
  float phRawOffsetMv;   // Geser bacaan raw ADC dalam mV (-1000 .. +1000 mV)
  float phNeutralMv;     // Patokan tegangan Po saat pH 7.00 (500 .. 4500 mV)
  float phMvPerPh;       // Sensitivitas mV/pH (50 .. 400 mV/pH)

  // Setpoint & Toleransi
  float tdsSetpoint;
  float tdsTolerance;
  float phSetpoint;
  float phTolerance;

  // Tipe pH & Timer (detik)
  uint16_t phType;       // 0 = pH Down (asam), 1 = pH Up (basa)
  uint16_t tdsOnTimer;   // Detik pompa nutrisi A & B menyala
  uint16_t tdsOffTimer;  // Detik jeda pencampuran nutrisi
  uint16_t phOnTimer;    // Detik pompa koreksi pH menyala
  uint16_t phOffTimer;   // Detik jeda pencampuran pH
};

// Fungsi Operasional Settings
Settings settingsDefaults();
bool settingsValidate(const Settings& s);
bool settingsInit();
bool settingsLoad(Settings& s);
bool settingsSave(const Settings& s);
void settingsToRegs(const Settings& s, uint16_t* regs);
Settings settingsFromRegs(const uint16_t* regs, const Settings& base);
bool settingsEqual(const Settings& a, const Settings& b);

#endif // SETTINGS_H
