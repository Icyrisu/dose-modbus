/**
 * =============================================================================
 *  ESP32 Modbus RTU Slave - Dosing & Irrigation Babakan (v2.0)
 * =============================================================================
 *  Fitur:
 *   - Autonomous Edge Controller: Kalibrasi sensor 2-titik, komparasi setpoint
 *     hysteresis, dan timer siklus dosing (ON/OFF) dieksekusi langsung di ESP32.
 *   - LittleFS Storage: Parameter kalibrasi, setpoint, dan timer tersimpan aman
 *     di flash internal dengan verifikasi CRC32 dan penulisan atomik.
 *   - Dual-Core FreeRTOS:
 *       Core 0: TaskModbus (Fast RS-485 Modbus RTU Polling & Coils/Regs Sync)
 *       Core 1: TaskControl (Sampling Sensor, Dosing Logic, Safety Failsafe)
 *   - Kompatibilitas Penuh Haiwell B7HW:
 *       Mendukung Coils (0X) untuk tombol BOOL layar HMI dan Holding Regs (4X).
 * =============================================================================
 */

#include <Arduino.h>
#include <HardwareSerial.h>
#include <ModbusRTUSlave.h>
#include <esp_idf_version.h>
#include <esp_task_wdt.h>

#include "app_config.h"
#include "modbus_map.h"
#include "settings.h"
#include "sensors.h"
#include "dosing.h"
#include "serial_cli.h"

// =============================================================================
//  VARIABEL GLOBAL & OBJEK KOMUNIKASI
// =============================================================================

static HardwareSerial rs485Serial(1);
static ModbusRTUSlave modbus(rs485Serial); // RS485 auto-direction (tanpa dePin)

// Buffer Data Modbus
static uint16_t holdingRegs[NUM_HOLDING_REGS] = {0};
static bool     coils[NUM_COILS]              = {false};

static SemaphoreHandle_t modbusMutex = nullptr;

// Status Komunikasi
static volatile uint32_t lastModbusTraffic = 0;
static volatile bool     masterOnline      = false;
static bool              fsErrorDetected   = false;

// =============================================================================
//  HELPER RELAY FISIK
// =============================================================================
static void applyPhysicalRelays(bool rA, bool rB, bool rPH, bool rPump) {
  digitalWrite(RELAY_PINS[0], rA    ? RELAY_ACTIVE_LEVEL : RELAY_INACTIVE_LEVEL);
  digitalWrite(RELAY_PINS[1], rB    ? RELAY_ACTIVE_LEVEL : RELAY_INACTIVE_LEVEL);
  digitalWrite(RELAY_PINS[2], rPH   ? RELAY_ACTIVE_LEVEL : RELAY_INACTIVE_LEVEL);
  digitalWrite(RELAY_PINS[3], rPump ? RELAY_ACTIVE_LEVEL : RELAY_INACTIVE_LEVEL);
}


// =============================================================================
//  TASK 1: MODBUS FAST POLLING & DATA SYNC (CORE 0)
// =============================================================================
void TaskModbus(void *pvParameters) {
  esp_task_wdt_add(NULL);

  // Buffer sinkronisasi 2-arah antara Coils (0X) dan Holding Registers (4X)
  bool     prevCoils[7] = {false};
  uint16_t prevRegs[7]  = {0};

  for (;;) {
    esp_task_wdt_reset();

    // 1. Eksekusi Polling Modbus RTU
    if (xSemaphoreTake(modbusMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      bool packetHandled = modbus.poll();
      if (packetHandled) {
        lastModbusTraffic = millis();
        if (!masterOnline) {
          masterOnline = true;
          Serial.println("[COMM] Master HMI ONLINE.");
        }
      }

      // 2. Sinkronisasi 2-arah antara Coils (0X) dan Holding Regs (4X)
      //    Memastikan tombol BOOL di HMI dan nilai Integer di Register selalu sejalan
      const uint16_t regTargets[7] = {
        REG_RELAY_A, REG_RELAY_B, REG_RELAY_PH, REG_RELAY_PUMP,
        REG_MODE, REG_DOSING_SHIFT_ACTIVE, REG_IRRIG_SHIFT_ACTIVE
      };

      for (int i = 0; i < 7; i++) {
        uint16_t targetReg = regTargets[i];
        if (coils[i] != prevCoils[i]) {
          // Coil diubah oleh HMI (misal tombol switch BOOL ditekan) -> update register
          holdingRegs[targetReg] = coils[i] ? 1 : 0;
          prevCoils[i] = coils[i];
          prevRegs[i]  = holdingRegs[targetReg];
        } else if (holdingRegs[targetReg] != prevRegs[i]) {
          // Register diubah oleh HMI / Program -> update coil
          coils[i] = (holdingRegs[targetReg] != 0);
          prevCoils[i] = coils[i];
          prevRegs[i]  = holdingRegs[targetReg];
        }
      }

      xSemaphoreGive(modbusMutex);
    }

    vTaskDelay(pdMS_TO_TICKS(1)); // Yield ke IDLE task Core 0
  }
}

// =============================================================================
//  TASK 2: SENSOR SAMPLING, DOSING CONTROL & STORAGE (CORE 1)
// =============================================================================
void TaskControl(void *pvParameters) {
  esp_task_wdt_add(NULL);

  Settings   currentSettings;
  SensorData sensorData = {0};
  DosingState dosingState;

  dosingInit(dosingState);

  // Muat setting dari LittleFS
  if (!settingsLoad(currentSettings)) {
    fsErrorDetected = true;
  } else {
    fsErrorDetected = false;
  }

  serialCliPrintHelp();
  serialCliPrintInfo(currentSettings);

  // Isi holding register dengan setting yang aktif
  if (xSemaphoreTake(modbusMutex, portMAX_DELAY) == pdTRUE) {
    settingsToRegs(currentSettings, holdingRegs);
    holdingRegs[REG_MODE] = 1; // Default boot: mode AUTO
    coils[COIL_MODE]      = true;
    xSemaphoreGive(modbusMutex);
  }

  uint32_t lastSampleMs     = 0;
  uint32_t lastDebugMs      = 0;
  uint32_t lastSettingModMs = 0;
  bool     settingsDirty    = false;

  // Snapshot kontrol persisten (mempertahankan status saat Modbus sedang sibuk)
  uint16_t modeCmd           = 1;
  bool     dosingShiftAct    = false;
  bool     irrigShiftAct     = false;
  bool     manualRelays[4]   = {false, false, false, false};

  for (;;) {
    esp_task_wdt_reset();
    uint32_t now = millis();

    // -------------------------------------------------------------------------
    // A. Proses Perintah Kalibrasi Serial CLI (Non-Blocking)
    // -------------------------------------------------------------------------
    if (serialCliProcess(currentSettings, sensorData)) {
      settingsDirty   = false;
      fsErrorDetected = !settingsSave(currentSettings);
      if (xSemaphoreTake(modbusMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
        settingsToRegs(currentSettings, holdingRegs);
        xSemaphoreGive(modbusMutex);
      }
    }

    // -------------------------------------------------------------------------
    // B. Pembacaan ADC & Eksekusi Dosing tiap 100 ms
    // -------------------------------------------------------------------------
    if (now - lastSampleMs >= SAMPLE_INTERVAL_MS) {
      lastSampleMs = now;

      // 1. Baca ADC, Filter EMA, dan Hitung Nilai Terkalibrasi
      sensorsUpdateAdc(sensorData, currentSettings);

      // 2. Baca snapshot kontrol dari Modbus buffer jika mutex tersedia (timeout 150 ms)
      bool resetDefaultCmd = false;

      if (xSemaphoreTake(modbusMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
        modeCmd         = holdingRegs[REG_MODE];
        dosingShiftAct  = (holdingRegs[REG_DOSING_SHIFT_ACTIVE] != 0);
        irrigShiftAct   = (holdingRegs[REG_IRRIG_SHIFT_ACTIVE] != 0);
        manualRelays[0] = (holdingRegs[REG_RELAY_A] != 0);
        manualRelays[1] = (holdingRegs[REG_RELAY_B] != 0);
        manualRelays[2] = (holdingRegs[REG_RELAY_PH] != 0);
        manualRelays[3] = (holdingRegs[REG_RELAY_PUMP] != 0);

        if (holdingRegs[REG_CMD_RESET_DEFAULT] == 0x5AA5) {
          resetDefaultCmd = true;
          holdingRegs[REG_CMD_RESET_DEFAULT] = 0;
        }

        // Cek apakah parameter setting diubah dari layar HMI
        Settings regSettings = settingsFromRegs(holdingRegs, currentSettings);
        if (!settingsEqual(regSettings, currentSettings)) {
          if (settingsValidate(regSettings)) {
            currentSettings     = regSettings;
            settingsDirty       = true;
            lastSettingModMs    = now;
            Serial.println("[SETTINGS] Nilai baru diterima dari HMI.");
          } else {
            // Tolak nilai tidak valid, kembalikan register ke nilai sebelumnya
            settingsToRegs(currentSettings, holdingRegs);
            Serial.println("[SETTINGS] Parameter dari HMI ditolak (invalid range).");
          }
        }

        xSemaphoreGive(modbusMutex);
      }

      // 3. Tangani Reset Factory Setting jika dipicu
      if (resetDefaultCmd) {
        settingsDirty   = false;
        currentSettings = settingsDefaults();
        fsErrorDetected = !settingsSave(currentSettings);
        if (xSemaphoreTake(modbusMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
          settingsToRegs(currentSettings, holdingRegs);
          xSemaphoreGive(modbusMutex);
        }
        Serial.println("[SETTINGS] Reset ke pengaturan default berhasil.");
      }


      // 4. Debounce Penyimpanan LittleFS (3 detik setelah perubahan terakhir)
      if (settingsDirty && (now - lastSettingModMs >= FS_DEBOUNCE_MS)) {
        settingsDirty = false;
        if (!settingsSave(currentSettings)) {
          fsErrorDetected = true;
        } else {
          fsErrorDetected = false;
        }
      }

      // 5. Evaluasi Failsafe Komunikasi HMI
      uint32_t currentTraffic   = lastModbusTraffic;
      uint32_t silentDurationMs = (now >= currentTraffic) ? (now - currentTraffic) : 0;
      bool     offlineFailsafe  = false;

      if (masterOnline && (silentDurationMs > MODBUS_TIMEOUT_MS)) {
        masterOnline = false;
        Serial.println("[COMM] Master HMI OFFLINE.");
      }

      if (modeCmd == 0) {
        // Mode MANUAL: jika HMI offline > 60 detik -> failsafe aktif (semua relay OFF)
        if (!masterOnline) offlineFailsafe = true;
      } else {
        // Mode AUTO: tetap lanjut shift aktif sampai batas OFFLINE_AUTO_MAX_MIN habis
        if (OFFLINE_AUTO_MAX_MIN > 0 && !masterOnline) {
          if (silentDurationMs > (OFFLINE_AUTO_MAX_MIN * 60UL * 1000UL)) {
            offlineFailsafe = true;
          }
        }
      }

      // 6. Eksekusi Logika Dosing & Irigasi
      dosingUpdate(dosingState, modeCmd, dosingShiftAct, irrigShiftAct,
                   sensorData, currentSettings, manualRelays, offlineFailsafe, now);

      // 7. Output ke Pin Fisik Relay
      applyPhysicalRelays(dosingState.relayA_Out,
                          dosingState.relayB_Out,
                          dosingState.relayPH_Out,
                          dosingState.relayPump_Out);

      // 8. Susun Bit Status & Alarm (Register 6)
      uint16_t statusWord = 0;
      if (sensorData.phSensorFault)   statusWord |= STATUS_PH_FAULT;
      if (fsErrorDetected)            statusWord |= STATUS_FS_ERROR;
      if (masterOnline)               statusWord |= STATUS_MASTER_ONLINE;
      if (dosingState.tdsIsActive)    statusWord |= STATUS_TDS_ACTIVE;
      if (dosingState.phIsActive)     statusWord |= STATUS_PH_ACTIVE;
      if (dosingState.tdsTimer.isOn())  statusWord |= STATUS_TDS_ON;
      if (dosingState.tdsTimer.isOff()) statusWord |= STATUS_TDS_OFF;
      if (dosingState.phTimer.isOn())   statusWord |= STATUS_PH_ON;
      if (dosingState.phTimer.isOff())  statusWord |= STATUS_PH_OFF;
      if (offlineFailsafe)             statusWord |= STATUS_OFFLINE_FAIL;

      // 9. Update Holding Register Status untuk dibaca HMI
      if (xSemaphoreTake(modbusMutex, pdMS_TO_TICKS(150)) == pdTRUE) {
        writeFloatCDAB(holdingRegs, REG_TDS,     sensorData.finalTdsPpm);
        writeFloatCDAB(holdingRegs, REG_PH,      sensorData.finalPhValue);
        writeFloatCDAB(holdingRegs, REG_TEMP,    TEMP_DEFAULT_C);
        writeFloatCDAB(holdingRegs, REG_TDS_RAW, sensorData.rawTdsPpm);
        writeFloatCDAB(holdingRegs, REG_PH_RAW,  sensorData.rawPhValue);

        holdingRegs[REG_STATUS]          = statusWord;
        holdingRegs[REG_RELAY_STATE]     = (dosingState.relayA_Out    ? (1 << 0) : 0) |
                                           (dosingState.relayB_Out    ? (1 << 1) : 0) |
                                           (dosingState.relayPH_Out   ? (1 << 2) : 0) |
                                           (dosingState.relayPump_Out ? (1 << 3) : 0);

        holdingRegs[REG_TDS_ELAPSED]     = dosingState.tdsTimer.getElapsedSec(now);
        holdingRegs[REG_PH_ELAPSED]      = dosingState.phTimer.getElapsedSec(now);
        holdingRegs[REG_FW_VERSION]      = 0x0200; // Firmware v2.0

        xSemaphoreGive(modbusMutex);
      }
    }

    // -------------------------------------------------------------------------
    // C. Debug Monitor Serial Monitor tiap 1000 ms (dapat dijeda via PAUSE)
    // -------------------------------------------------------------------------
    if (serialCliIsStreamEnabled() && (now - lastDebugMs >= DEBUG_INTERVAL_MS)) {
      lastDebugMs = now;

      Serial.printf("[SENSOR] TDS: %.1f ppm (raw: %.1f) | pH: %.2f (raw: %.2f)%s\n",
                    sensorData.finalTdsPpm, sensorData.rawTdsPpm,
                    sensorData.finalPhValue, sensorData.rawPhValue,
                    sensorData.phSensorFault ? " [PH FAULT]" : "");

      Serial.printf("[PH ADC] Pin%d: %.1f mV | Po(asli): %.1f mV | Po(geser): %.1f mV (%.3f V)\n",
                    PH_PIN, sensorData.phPinMv, sensorData.phUnshiftedMv,
                    sensorData.phShiftedMv, sensorData.phShiftedMv / 1000.0f);

      Serial.printf("[RELAY ] A: %d | B: %d | PH: %d | Pump: %d | Mode: %s\n",
                    dosingState.relayA_Out, dosingState.relayB_Out,
                    dosingState.relayPH_Out, dosingState.relayPump_Out,
                    (modeCmd == 0) ? "MANUAL" : "AUTO");

      Serial.printf("[STATUS] Comm: %s | Dosing Shift: %s | Irrig Shift: %s\n",
                    masterOnline ? "ONLINE" : "OFFLINE",
                    dosingShiftAct ? "AKTIF" : "IDLE",
                    irrigShiftAct  ? "AKTIF" : "IDLE");
      Serial.println("---------------------------------------------------------------------");
    }

    vTaskDelay(pdMS_TO_TICKS(10)); // Jeda 10 ms Core 1
  }
}

// =============================================================================
//  SETUP & MAIN
// =============================================================================
void setup() {
  setCpuFrequencyMhz(CPU_FREQ_MHZ);

  // Inisialisasi pin relay fisik (Active-HIGH, set awal LOW demi keselamatan)
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    pinMode(RELAY_PINS[i], OUTPUT);
  }
  applyPhysicalRelays(false, false, false, false);

  Serial.begin(DEBUG_BAUD);
  delay(300);
  Serial.println("\n=====================================================================");
  Serial.printf(" [BOOT] ESP32 Dosing & Irrigation Node (Slave ID: %d)\n", DEFAULT_SLAVE_ID);
  Serial.println("=====================================================================");

  // Inisialisasi LittleFS Flash Storage
  settingsInit();

  // Inisialisasi Sensor (ADC TDS & pH)
  sensorsInit();

  // Inisialisasi Modbus RTU Slave
  modbusMutex = xSemaphoreCreateMutex();
  rs485Serial.begin(RS485_BAUD, RS485_CONFIG, RS485_RX_PIN, RS485_TX_PIN);
  modbus.configureCoils(coils, NUM_COILS);
  modbus.configureHoldingRegisters(holdingRegs, NUM_HOLDING_REGS);
  modbus.begin(DEFAULT_SLAVE_ID, RS485_BAUD, RS485_CONFIG);

  lastModbusTraffic = millis();

  // Inisialisasi Hardware Watchdog Timer (kompatibel ESP-IDF v4 & v5)
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
  esp_task_wdt_config_t wdtConfig = {
    .timeout_ms     = WDT_TIMEOUT_MS,
    .idle_core_mask = (1 << portNUM_PROCESSORS) - 1,
    .trigger_panic  = true
  };
  if (esp_task_wdt_reconfigure(&wdtConfig) == ESP_ERR_INVALID_STATE) {
    esp_task_wdt_init(&wdtConfig);
  }
#else
  esp_task_wdt_init(WDT_TIMEOUT_MS / 1000, true);
#endif

  // Luncurkan Task ke masing-masing Core
  xTaskCreatePinnedToCore(TaskModbus,  "TaskModbus",  4096, NULL, 2, NULL, 0); // Core 0: Khusus RS485
  xTaskCreatePinnedToCore(TaskControl, "TaskControl", 4096, NULL, 1, NULL, 1); // Core 1: Sensor, Dosing, LittleFS

  Serial.printf("[INFO] Dual-Core Ready. RS485 Baud: %u, CPU: %u MHz.\n", RS485_BAUD, getCpuFrequencyMhz());
}

void loop() {
  vTaskDelete(NULL); // Task Arduino default dihapus, digantikan FreeRTOS tasks
}