#include "serial_cli.h"

static constexpr size_t CLI_BUF_SIZE = 96;
static char   cliBuf[CLI_BUF_SIZE];
static size_t cliLen       = 0;
static bool   streamOutput = true;

static void resetHmiPhTwoPoint(Settings& s) {
  s.ph_x1 = 4.00f;
  s.ph_y1 = 4.00f;
  s.ph_x2 = 7.00f;
  s.ph_y2 = 7.00f;
}

void serialCliPrintHelp() {
  Serial.println("\n=== PERINTAH KALIBRASI pH SERIAL (Baud 115200, Line Ending: Newline) ===");
  Serial.println("  RAWOFF <mV>       -> Geser bacaan raw ADC dalam mV (-1000 .. +1000)");
  Serial.println("  SETRAW <mV>       -> Samakan bacaan raw modul dengan multimeter (misal: SETRAW 2500)");
  Serial.println("  CAL7              -> Set tegangan raw saat ini sebagai pH 7.00 (reset 2-titik HMI 1:1)");
  Serial.println("  OFFSET <mV>       -> Set manual patokan tegangan pH 7.00 (500 .. 4500 mV)");
  Serial.println("  SLOPE <mV_per_pH> -> Set manual sensitivitas mV/pH (50 .. 400)");
  Serial.println("  CAL <pH>          -> Kalibrasi titik kedua buffer (misal: CAL 4.01 / CAL 9.18)");
  Serial.println("  INFO              -> Lihat parameter kalibrasi pH aktif (Serial + 2-titik HMI)");
  Serial.println("  PAUSE             -> Jeda / lanjutkan tampilan log periodik Serial Monitor");
  Serial.println("  RESET             -> Reset kalibrasi pH ke default (0 mV, 2500 mV, 180 mV/pH, HMI 1:1)");
  Serial.println("  HELP / ?          -> Tampilkan daftar perintah ini");
  Serial.println("========================================================================\n");
}

void serialCliPrintInfo(const Settings& s) {
  Serial.printf("[INFO] pH HW -> RawOff: %+.1f mV | pH7: %.1f mV | Slope: %.2f mV/pH | Div: %.2fx\n",
                s.phRawOffsetMv, s.phNeutralMv, s.phMvPerPh, PH_DIVIDER_RATIO);
  Serial.printf("[INFO] pH HMI 2-Titik -> (%.2f -> %.2f) & (%.2f -> %.2f)\n",
                s.ph_x1, s.ph_y1, s.ph_x2, s.ph_y2);
}

bool serialCliIsStreamEnabled() {
  return streamOutput;
}

static bool handleCommand(String cmd, Settings& settings, const SensorData& sensorData) {
  cmd.trim();
  if (cmd.length() == 0) return false;

  String upperCmd = cmd;
  upperCmd.toUpperCase();

  if (upperCmd == "HELP" || upperCmd == "?") {
    serialCliPrintHelp();
    return false;
  }

  if (upperCmd.startsWith("RAWOFF ")) {
    float val = cmd.substring(7).toFloat();
    if (isfinite(val) && val >= -1000.0f && val <= 1000.0f) {
      settings.phRawOffsetMv = val;
      Serial.printf("[RAWOFF] Geser raw ADC diset ke: %+.1f mV\n", settings.phRawOffsetMv);
      return true;
    }
    Serial.println("[ERR] Masukkan nilai antara -1000 sampai +1000 mV.");
    return false;
  }

  if (upperCmd.startsWith("SETRAW ")) {
    float targetMv = cmd.substring(7).toFloat();
    if (isfinite(targetMv) && targetMv > 0.0f && targetMv < 5000.0f) {
      float newOffset = targetMv - sensorData.phUnshiftedMv;
      if (newOffset >= -1000.0f && newOffset <= 1000.0f) {
        settings.phRawOffsetMv = newOffset;
        Serial.printf("[SETRAW] Raw disamakan ke %.1f mV (RAWOFF otomatis: %+.1f mV)\n",
                      targetMv, settings.phRawOffsetMv);
        return true;
      }
      Serial.printf("[ERR] Selisih offset (%+.1f mV) di luar batas -1000..+1000 mV.\n", newOffset);
      return false;
    }
    Serial.println("[ERR] Masukkan target tegangan mV valid (contoh: SETRAW 2500).");
    return false;
  }

  if (upperCmd == "CAL7") {
    if (sensorData.phShiftedMv > 500.0f && sensorData.phShiftedMv < 4500.0f) {
      settings.phNeutralMv = sensorData.phShiftedMv;
      resetHmiPhTwoPoint(settings);
      Serial.printf("[CAL7] Patokan pH 7.00 diset ke: %.1f mV (kalibrasi 2-titik HMI pH di-reset 1:1)\n",
                    settings.phNeutralMv);
      return true;
    }
    Serial.printf("[ERR] Tegangan saat ini (%.1f mV) di luar rentang 500 - 4500 mV.\n", sensorData.phShiftedMv);
    return false;
  }

  if (upperCmd.startsWith("OFFSET ")) {
    float val = cmd.substring(7).toFloat();
    if (isfinite(val) && val > 500.0f && val < 4500.0f) {
      settings.phNeutralMv = val;
      resetHmiPhTwoPoint(settings);
      Serial.printf("[OFFSET] Patokan pH 7.00 diset ke: %.1f mV (kalibrasi 2-titik HMI pH di-reset 1:1)\n",
                    settings.phNeutralMv);
      return true;
    }
    Serial.println("[ERR] Masukkan 500 - 4500 mV.");
    return false;
  }

  if (upperCmd.startsWith("SLOPE ")) {
    float val = cmd.substring(6).toFloat();
    if (isfinite(val) && val > 50.0f && val < 400.0f) {
      settings.phMvPerPh = val;
      resetHmiPhTwoPoint(settings);
      Serial.printf("[SLOPE] Sensitivitas diset ke: %.2f mV/pH (kalibrasi 2-titik HMI pH di-reset 1:1)\n",
                    settings.phMvPerPh);
      return true;
    }
    Serial.println("[ERR] Masukkan 50 - 400 mV/pH.");
    return false;
  }

  if (upperCmd.startsWith("CAL ")) {
    float targetPh = cmd.substring(4).toFloat();
    if (isfinite(targetPh) && fabsf(targetPh - 7.00f) >= 0.5f && targetPh >= 0.0f && targetPh <= 14.0f) {
      float calculatedSlope = (sensorData.phShiftedMv - settings.phNeutralMv) / (7.00f - targetPh);
      if (calculatedSlope > 50.0f && calculatedSlope < 400.0f) {
        settings.phMvPerPh = calculatedSlope;
        resetHmiPhTwoPoint(settings);
        Serial.printf("[CAL %.2f] Raw: %.1f mV -> Slope: %.2f mV/pH (2-titik HMI pH di-reset 1:1)\n",
                      targetPh, sensorData.phShiftedMv, settings.phMvPerPh);
        return true;
      }
      Serial.printf("[ERR] Hasil slope (%.2f mV/pH) tidak wajar (harus 50 - 400).\n", calculatedSlope);
      return false;
    }
    Serial.println("[ERR] Gunakan buffer jauh dari 7 (misal: CAL 4.01 atau CAL 9.18).");
    return false;
  }

  if (upperCmd == "INFO") {
    serialCliPrintInfo(settings);
    return false;
  }

  if (upperCmd == "PAUSE") {
    streamOutput = !streamOutput;
    Serial.println(streamOutput ? "[INFO] Streaming dilanjutkan." : "[INFO] Streaming dijeda.");
    return false;
  }

  if (upperCmd == "RESET") {
    settings.phRawOffsetMv = 0.0f;
    settings.phNeutralMv   = PH_NEUTRAL_VOLTAGE * 1000.0f;
    settings.phMvPerPh     = PH_VOLT_PER_PH * 1000.0f;
    resetHmiPhTwoPoint(settings);
    Serial.println("[RESET] Kalibrasi pH kembali ke default (RAWOFF 0, OFFSET 2500, SLOPE 180, HMI 1:1).");
    return true;
  }

  Serial.println("[ERR] Perintah tidak dikenal. Ketik HELP.");
  return false;
}

bool serialCliProcess(Settings& settings, const SensorData& sensorData) {
  bool modified = false;

  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (cliLen > 0) {
        cliBuf[cliLen] = '\0';
        cliLen = 0;
        if (handleCommand(String(cliBuf), settings, sensorData)) {
          modified = true;
        }
      }
    } else if (cliLen < CLI_BUF_SIZE - 1) {
      cliBuf[cliLen++] = c;
    }
  }

  return modified;
}
