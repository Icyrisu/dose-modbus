#ifndef SERIAL_CLI_H
#define SERIAL_CLI_H

#include <Arduino.h>
#include "settings.h"
#include "sensors.h"

// =============================================================================
//  SERIAL MONITOR CLI NON-BLOCKING UNTUK KALIBRASI pH (SIMPAN KE LITTLEFS)
// =============================================================================

void serialCliPrintHelp();
void serialCliPrintInfo(const Settings& settings);
bool serialCliIsStreamEnabled();

// Memproses input Serial tanpa blocking.
// Mengembalikan true jika parameter Settings berubah dan perlu disimpan ke LittleFS & disinkron ke Modbus.
bool serialCliProcess(Settings& settings, const SensorData& sensorData);

#endif // SERIAL_CLI_H
