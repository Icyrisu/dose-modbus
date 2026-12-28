#ifndef SENSORS_H
#define SENSORS_H

#include <Arduino.h>
#include "app_config.h"
#include "settings.h"

// =============================================================================
//  STRUKTUR DATA & DRIVER SENSOR
// =============================================================================

struct SensorData {
  float rawTdsVoltage;  // Tegangan pin TDS setelah EMA (V)
  float rawPhVoltage;   // Tegangan pin pH setelah EMA (V, sebelum dikali divider)
  float phPinMv;        // Tegangan pin pH setelah EMA (mV)
  float phUnshiftedMv;  // Tegangan modul pH = phPinMv * PH_DIVIDER_RATIO (mV)
  float phShiftedMv;    // Tegangan modul pH + phRawOffsetMv (mV)
  float rawTdsPpm;      // TDS mentah sebelum kalibrasi 2-titik HMI
  float rawPhValue;     // pH mentah (sudah pakai kalibrasi hardware Serial CLI)
  float finalTdsPpm;    // TDS hasil kalibrasi 2-titik HMI
  float finalPhValue;   // pH hasil kalibrasi 2-titik HMI
  bool  phSensorFault;
};

void sensorsInit();
void sensorsUpdateAdc(SensorData& data, const Settings& settings);
float applyLinearCalibration(float raw, float x1, float y1, float x2, float y2);

#endif // SENSORS_H
