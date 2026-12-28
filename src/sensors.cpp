#include "sensors.h"

static float filteredTdsVoltage = 0.0f;
static float filteredPhVoltage  = 1.25f; // ~2.50V Po / divider 2.0

float applyLinearCalibration(float raw, float x1, float y1, float x2, float y2) {
  if (fabsf(x2 - x1) < 0.0001f) return raw; // Cegah pembagian nol
  float m = (y2 - y1) / (x2 - x1);
  float c = y2 - (m * x2);
  return (m * raw) + c;
}

// Trimmed-mean non-blocking: buang 1 sampel terkecil & 1 sampel terbesar
static float readAverageVoltage(int pin) {
  uint32_t sumMv  = 0;
  uint32_t minMv  = 0xFFFFFFFF;
  uint32_t maxMv  = 0;

  for (uint8_t i = 0; i < ADC_SAMPLES; i++) {
    uint32_t mv = analogReadMilliVolts(pin);
    sumMv += mv;
    if (mv < minMv) minMv = mv;
    if (mv > maxMv) maxMv = mv;
  }

  float avgMv = (ADC_SAMPLES > 4)
                  ? (float)(sumMv - minMv - maxMv) / (float)(ADC_SAMPLES - 2)
                  : (float)sumMv / (float)ADC_SAMPLES;
  return avgMv / 1000.0f;
}

// Rumus DFRobot Gravity TDS Transmitter (SEN0244) dengan kompensasi suhu tetap
static float calcRawTds(float voltage, float tempC) {
  float v    = voltage;
  float ec   = (133.42f * v * v * v - 255.86f * v * v + 857.39f * v) * TDS_K_VALUE;
  float ec25 = ec / (1.0f + 0.02f * (tempC - 25.0f));
  float tds  = ec25 * TDS_FACTOR;
  return constrain(tds, 0.0f, TDS_MAX_PPM);
}

// Rumus PH-4502C dengan parameter kalibrasi hardware (mV)
static float calcRawPh(float shiftedModuleMv, const Settings& settings) {
  float ph = 7.0f - ((shiftedModuleMv - settings.phNeutralMv) / settings.phMvPerPh);
  return constrain(ph, 0.0f, 14.0f);
}

void sensorsInit() {
  pinMode(TDS_PIN, INPUT);
  pinMode(PH_PIN,  INPUT);

  analogReadResolution(12);
  analogSetPinAttenuation(TDS_PIN, ADC_11db);
  analogSetPinAttenuation(PH_PIN,  ADC_11db);

  filteredTdsVoltage = readAverageVoltage(TDS_PIN);
  filteredPhVoltage  = readAverageVoltage(PH_PIN);
}

void sensorsUpdateAdc(SensorData& data, const Settings& settings) {
  float rawTdsV = readAverageVoltage(TDS_PIN);
  float rawPhV  = readAverageVoltage(PH_PIN);

  // Filter EMA
  filteredTdsVoltage = (EMA_ALPHA * rawTdsV) + ((1.0f - EMA_ALPHA) * filteredTdsVoltage);
  filteredPhVoltage  = (EMA_ALPHA * rawPhV)  + ((1.0f - EMA_ALPHA) * filteredPhVoltage);

  data.rawTdsVoltage = filteredTdsVoltage;
  data.rawPhVoltage  = filteredPhVoltage;
  data.phPinMv       = filteredPhVoltage * 1000.0f;
  data.phUnshiftedMv = data.phPinMv * PH_DIVIDER_RATIO;
  data.phShiftedMv   = data.phUnshiftedMv + settings.phRawOffsetMv;

  // Proteksi kerusakan / probe lepas sensor pH (tegangan pin di luar 0.10V - 3.05V)
  data.phSensorFault = (filteredPhVoltage < 0.10f || filteredPhVoltage > 3.05f);

  // Hitung nilai mentah (kompensasi suhu TDS tetap 25.0°C)
  data.rawTdsPpm   = roundf(calcRawTds(filteredTdsVoltage, TEMP_DEFAULT_C) * 10.0f) / 10.0f;
  data.rawPhValue  = roundf(calcRawPh(data.phShiftedMv, settings) * 100.0f) / 100.0f;

  // Terapkan kalibrasi 2-titik dari HMI
  float calTds = applyLinearCalibration(data.rawTdsPpm, settings.tds_x1, settings.tds_y1, settings.tds_x2, settings.tds_y2);
  float calPh  = applyLinearCalibration(data.rawPhValue, settings.ph_x1, settings.ph_y1, settings.ph_x2, settings.ph_y2);

  data.finalTdsPpm  = roundf(constrain(calTds, 0.0f, 5000.0f) * 10.0f) / 10.0f;
  data.finalPhValue = roundf(constrain(calPh, 0.0f, 14.0f) * 100.0f) / 100.0f;
}
