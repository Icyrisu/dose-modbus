#ifndef MODBUS_MAP_H
#define MODBUS_MAP_H

#include <Arduino.h>

// =============================================================================
//  PETA REGISTER & COIL MODBUS RTU SLAVE
// =============================================================================

// ---- Jumlah Register & Coil ----
constexpr uint16_t NUM_HOLDING_REGS = 62;
constexpr uint16_t NUM_COILS        = 8;

// ---- Alamat Holding Register (4X) ----
enum HoldingRegAddress : uint16_t {
  // Monitoring / Sensor (Read-Only)
  REG_TDS                 = 0,   // 0-1 : float32 CDAB (ppm)
  REG_PH                  = 2,   // 2-3 : float32 CDAB
  REG_TEMP                = 4,   // 4-5 : float32 CDAB (°C)
  REG_STATUS              = 6,   // 6   : uint16 bitfield status & alarm
  REG_RELAY_STATE         = 7,   // 7   : uint16 status fisik relay aktual (b0=A, b1=B, b2=pH, b3=Pump)
  REG_TDS_ELAPSED         = 8,   // 8   : uint16 detik berjalan timer TDS
  REG_PH_ELAPSED          = 9,   // 9   : uint16 detik berjalan timer pH
  
  // Kontrol Relay Manual (Read/Write)
  REG_RELAY_A             = 10,  // 10  : 0=OFF, 1=ON
  REG_RELAY_B             = 11,  // 11  : 0=OFF, 1=ON
  REG_RELAY_PH            = 12,  // 12  : 0=OFF, 1=ON
  REG_RELAY_PUMP          = 13,  // 13  : 0=OFF, 1=ON
  
  // Raw Sensor untuk Acuan Kalibrasi di Layar HMI
  REG_TDS_RAW             = 14,  // 14-15 : float32 CDAB
  REG_PH_RAW              = 16,  // 16-17 : float32 CDAB
  REG_FW_VERSION          = 18,  // 18    : uint16 (0x0200 = v2.0)
  
  // Kontrol Mode & Shift
  REG_MODE                = 20,  // 20  : 0 = MANUAL, 1 = AUTO
  REG_DOSING_SHIFT_ACTIVE = 21,  // 21  : 1 = Shift Dosing Aktif, 0 = Non-aktif
  REG_IRRIG_SHIFT_ACTIVE  = 22,  // 22  : 1 = Shift Irigasi (Pompa) Aktif, 0 = Non-aktif
  REG_CMD_RESET_DEFAULT   = 24,  // 24  : Tulis 0x5AA5 untuk reset setting ke default
  
  // Parameter Kalibrasi TDS (Read/Write, Tersimpan di LittleFS)
  REG_TDS_X1              = 30,  // 30-31 : float32 CDAB
  REG_TDS_Y1              = 32,  // 32-33 : float32 CDAB
  REG_TDS_X2              = 34,  // 34-35 : float32 CDAB
  REG_TDS_Y2              = 36,  // 36-37 : float32 CDAB
  
  // Parameter Kalibrasi pH (Read/Write, Tersimpan di LittleFS)
  REG_PH_X1               = 38,  // 38-39 : float32 CDAB
  REG_PH_Y1               = 40,  // 40-41 : float32 CDAB
  REG_PH_X2               = 42,  // 42-43 : float32 CDAB
  REG_PH_Y2               = 44,  // 44-45 : float32 CDAB
  
  // Parameter Setpoint & Toleransi (Read/Write, Tersimpan di LittleFS)
  REG_TDS_SP              = 46,  // 46-47 : float32 CDAB
  REG_TDS_TOL             = 48,  // 48-49 : float32 CDAB
  REG_PH_SP               = 50,  // 50-51 : float32 CDAB
  REG_PH_TOL              = 52,  // 52-53 : float32 CDAB
  
  // Parameter Tipe pH & Timer Dosing (Read/Write, Tersimpan di LittleFS)
  REG_PH_TYPE             = 54,  // 54 : 0 = pH Down (asam), 1 = pH Up (basa)
  REG_TDS_ON_TIMER        = 55,  // 55 : Durasi ON pompa pupuk A & B (detik)
  REG_TDS_OFF_TIMER       = 56,  // 56 : Durasi OFF jeda pupuk A & B (detik)
  REG_PH_ON_TIMER         = 57,  // 57 : Durasi ON pompa pH (detik)
  REG_PH_OFF_TIMER        = 58   // 58 : Durasi OFF jeda pH (detik)
};

// ---- Alamat Modbus Coil (0X) ----
// Disediakan khusus untuk tombol tipe data BOOL di HMI Haiwell
enum CoilAddress : uint16_t {
  COIL_RELAY_A            = 0,   // Relay A Manual
  COIL_RELAY_B            = 1,   // Relay B Manual
  COIL_RELAY_PH           = 2,   // Relay pH Manual
  COIL_RELAY_PUMP         = 3,   // Relay Pompa Manual
  COIL_MODE               = 4,   // 0 = MANUAL, 1 = AUTO
  COIL_DOSING_SHIFT       = 5,   // Shift Dosing Aktif
  COIL_IRRIG_SHIFT        = 6    // Shift Irigasi (Pompa) Aktif
};

// ---- Definisi Bit pada Holding Register 6 (REG_STATUS) ----
constexpr uint16_t STATUS_TEMP_ERROR    = (1 << 0);  // Bit 0: DS18B20 Error / Disconnected
constexpr uint16_t STATUS_PH_FAULT      = (1 << 1);  // Bit 1: Sensor pH Fault (<0.1V atau >3.0V)
constexpr uint16_t STATUS_FS_ERROR      = (1 << 2);  // Bit 2: LittleFS Storage Error
constexpr uint16_t STATUS_MASTER_ONLINE = (1 << 3);  // Bit 3: HMI Master Online
constexpr uint16_t STATUS_TDS_ACTIVE    = (1 << 4);  // Bit 4: TDS < (Setpoint - Toleransi)
constexpr uint16_t STATUS_PH_ACTIVE     = (1 << 5);  // Bit 5: pH menyimpang butuh koreksi
constexpr uint16_t STATUS_TDS_ON        = (1 << 6);  // Bit 6: Pompa Pupuk A & B sedang menyemprot
constexpr uint16_t STATUS_TDS_OFF       = (1 << 7);  // Bit 7: Jeda sirkulasi pupuk A & B
constexpr uint16_t STATUS_PH_ON         = (1 << 8);  // Bit 8: Pompa pH sedang menyemprot
constexpr uint16_t STATUS_PH_OFF        = (1 << 9);  // Bit 9: Jeda sirkulasi pH
constexpr uint16_t STATUS_OFFLINE_FAIL  = (1 << 10); // Bit 10: Batas waktu AUTO offline terlampaui

// ---- Helper Konversi Float IEEE-754 Format CDAB (Word-Swap) ----
inline void writeFloatCDAB(uint16_t* regs, uint16_t index, float value) {
  uint32_t raw;
  memcpy(&raw, &value, sizeof(raw));
  regs[index]     = (uint16_t)(raw & 0xFFFF);  // CD (Low Word)
  regs[index + 1] = (uint16_t)(raw >> 16);     // AB (High Word)
}

inline float readFloatCDAB(const uint16_t* regs, uint16_t index) {
  uint32_t raw = ((uint32_t)regs[index + 1] << 16) | (uint32_t)regs[index];
  float value;
  memcpy(&value, &raw, sizeof(value));
  return value;
}

#endif // MODBUS_MAP_H
