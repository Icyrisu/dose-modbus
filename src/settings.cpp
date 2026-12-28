#include "settings.h"
#include <LittleFS.h>

constexpr const char* SETTINGS_FILE  = "/settings.bin";
constexpr const char* SETTINGS_TMP   = "/settings.tmp";
constexpr uint32_t    SETTINGS_MAGIC = 0x42414241; // "BABA"
constexpr uint16_t    SETTINGS_VER   = 2;

#pragma pack(push, 1)
struct FileHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  uint32_t crc;
};
#pragma pack(pop)

static uint32_t crc32(const uint8_t* data, size_t length) {
  uint32_t crc = 0xFFFFFFFF;
  for (size_t i = 0; i < length; i++) {
    crc ^= data[i];
    for (uint8_t j = 0; j < 8; j++) {
      crc = (crc >> 1) ^ (0xEDB88320 & (-(int32_t)(crc & 1)));
    }
  }
  return ~crc;
}

Settings settingsDefaults() {
  Settings s;
  // Kalibrasi TDS default (linear 1:1)
  s.tds_x1 = 0.0f;
  s.tds_y1 = 0.0f;
  s.tds_x2 = 1000.0f;
  s.tds_y2 = 1000.0f;

  // Kalibrasi pH 2-titik HMI default (murni linear 1:1)
  s.ph_x1 = 4.00f;
  s.ph_y1 = 4.00f;
  s.ph_x2 = 7.00f;
  s.ph_y2 = 7.00f;

  // Kalibrasi hardware pH default (Serial CLI)
  s.phRawOffsetMv = 0.0f;
  s.phNeutralMv   = PH_NEUTRAL_VOLTAGE * 1000.0f; // 2500.0 mV
  s.phMvPerPh     = PH_VOLT_PER_PH * 1000.0f;     // 180.0 mV/pH

  // Setpoint & Toleransi
  s.tdsSetpoint  = 600.0f;
  s.tdsTolerance = 50.0f;
  s.phSetpoint   = 6.50f;
  s.phTolerance  = 0.50f;

  // Tipe pH & Timer
  s.phType       = 0;   // 0 = pH Down (asam)
  s.tdsOnTimer   = 10;  // 10 detik ON
  s.tdsOffTimer  = 30;  // 30 detik OFF
  s.phOnTimer    = 5;   // 5 detik ON
  s.phOffTimer   = 30;  // 30 detik OFF

  return s;
}

bool settingsValidate(const Settings& s) {
  // Cek apakah ada nilai float yang NaN atau Tak Hingga
  if (!isfinite(s.tds_x1) || !isfinite(s.tds_y1) || !isfinite(s.tds_x2) || !isfinite(s.tds_y2)) return false;
  if (!isfinite(s.ph_x1)  || !isfinite(s.ph_y1)  || !isfinite(s.ph_x2)  || !isfinite(s.ph_y2))  return false;
  if (!isfinite(s.phRawOffsetMv) || !isfinite(s.phNeutralMv) || !isfinite(s.phMvPerPh))          return false;
  if (!isfinite(s.tdsSetpoint) || !isfinite(s.tdsTolerance)) return false;
  if (!isfinite(s.phSetpoint)  || !isfinite(s.phTolerance))  return false;

  // Cegah pembagian dengan nol pada kalibrasi
  if (fabsf(s.tds_x2 - s.tds_x1) < 0.001f) return false;
  if (fabsf(s.ph_x2  - s.ph_x1)  < 0.001f) return false;

  // Cek rentang kalibrasi hardware pH
  if (s.phRawOffsetMv < -1000.0f || s.phRawOffsetMv > 1000.0f) return false;
  if (s.phNeutralMv <= 500.0f    || s.phNeutralMv >= 4500.0f)  return false;
  if (s.phMvPerPh <= 50.0f       || s.phMvPerPh >= 400.0f)     return false;

  // Cek rentang nilai fisis yang wajar
  if (s.tdsSetpoint < 0.0f || s.tdsSetpoint > 5000.0f) return false;
  if (s.tdsTolerance < 0.0f || s.tdsTolerance > 1000.0f) return false;
  if (s.phSetpoint < 0.0f || s.phSetpoint > 14.0f) return false;
  if (s.phTolerance < 0.0f || s.phTolerance > 7.0f) return false;

  if (s.phType > 1) return false;

  return true;
}

bool settingsInit() {
  if (!LittleFS.begin(true)) {
    Serial.println("[LITTLEFS] Mount gagal!");
    return false;
  }
  return true;
}

static bool readFile(const char* path, Settings& s) {
  if (!LittleFS.exists(path)) return false;
  File f = LittleFS.open(path, "r");
  if (!f) return false;

  FileHeader hdr;
  if (f.read((uint8_t*)&hdr, sizeof(hdr)) != sizeof(hdr)) {
    f.close();
    return false;
  }

  if (hdr.magic != SETTINGS_MAGIC || hdr.version != SETTINGS_VER || hdr.size != sizeof(Settings)) {
    f.close();
    return false;
  }

  Settings temp;
  if (f.read((uint8_t*)&temp, sizeof(Settings)) != sizeof(Settings)) {
    f.close();
    return false;
  }
  f.close();

  uint32_t calcCrc = crc32((const uint8_t*)&temp, sizeof(Settings));
  if (calcCrc != hdr.crc) {
    Serial.println("[SETTINGS] CRC mismatch!");
    return false;
  }

  if (!settingsValidate(temp)) {
    Serial.println("[SETTINGS] Data corrupt/invalid range!");
    return false;
  }

  s = temp;
  return true;
}

bool settingsLoad(Settings& s) {
  if (readFile(SETTINGS_FILE, s)) {
    Serial.println("[SETTINGS] Loaded dari LittleFS (v2).");
    return true;
  }
  // Fallback: coba dari file .tmp jika pernah mati lampu saat rename
  if (readFile(SETTINGS_TMP, s)) {
    Serial.println("[SETTINGS] Loaded dari file recovery .tmp.");
    return true;
  }

  // Jika belum ada file atau upgrade versi, pakai default & simpan langsung
  s = settingsDefaults();
  Serial.println("[SETTINGS] File belum ada/upgrade versi, memakai default & menyimpan ke LittleFS.");
  return settingsSave(s);
}

bool settingsSave(const Settings& s) {
  if (!settingsValidate(s)) {
    Serial.println("[SETTINGS] Save ditolak: parameter invalid!");
    return false;
  }

  File f = LittleFS.open(SETTINGS_TMP, "w");
  if (!f) {
    Serial.println("[SETTINGS] Gagal membuka file .tmp!");
    return false;
  }

  FileHeader hdr;
  hdr.magic   = SETTINGS_MAGIC;
  hdr.version = SETTINGS_VER;
  hdr.size    = sizeof(Settings);
  hdr.crc     = crc32((const uint8_t*)&s, sizeof(Settings));

  if (f.write((const uint8_t*)&hdr, sizeof(hdr)) != sizeof(hdr) ||
      f.write((const uint8_t*)&s, sizeof(Settings)) != sizeof(Settings)) {
    f.close();
    Serial.println("[SETTINGS] Gagal write ke .tmp!");
    return false;
  }
  f.flush();
  f.close();

  // Operasi atomik: hapus file lama dan rename .tmp menjadi .bin
  if (LittleFS.exists(SETTINGS_FILE)) {
    LittleFS.remove(SETTINGS_FILE);
  }
  if (!LittleFS.rename(SETTINGS_TMP, SETTINGS_FILE)) {
    Serial.println("[SETTINGS] Gagal rename .tmp ke .bin!");
    return false;
  }

  Serial.println("[SETTINGS] Berhasil disimpan ke LittleFS.");
  return true;
}

void settingsToRegs(const Settings& s, uint16_t* regs) {
  writeFloatCDAB(regs, REG_TDS_X1, s.tds_x1);
  writeFloatCDAB(regs, REG_TDS_Y1, s.tds_y1);
  writeFloatCDAB(regs, REG_TDS_X2, s.tds_x2);
  writeFloatCDAB(regs, REG_TDS_Y2, s.tds_y2);

  writeFloatCDAB(regs, REG_PH_X1, s.ph_x1);
  writeFloatCDAB(regs, REG_PH_Y1, s.ph_y1);
  writeFloatCDAB(regs, REG_PH_X2, s.ph_x2);
  writeFloatCDAB(regs, REG_PH_Y2, s.ph_y2);

  writeFloatCDAB(regs, REG_TDS_SP, s.tdsSetpoint);
  writeFloatCDAB(regs, REG_TDS_TOL, s.tdsTolerance);
  writeFloatCDAB(regs, REG_PH_SP, s.phSetpoint);
  writeFloatCDAB(regs, REG_PH_TOL, s.phTolerance);

  regs[REG_PH_TYPE]       = s.phType;
  regs[REG_TDS_ON_TIMER]  = s.tdsOnTimer;
  regs[REG_TDS_OFF_TIMER] = s.tdsOffTimer;
  regs[REG_PH_ON_TIMER]   = s.phOnTimer;
  regs[REG_PH_OFF_TIMER]  = s.phOffTimer;
}

Settings settingsFromRegs(const uint16_t* regs, const Settings& base) {
  // Pertahankan field non-Modbus (kalibrasi hardware pH Serial CLI) dari base
  Settings s = base;

  s.tds_x1 = readFloatCDAB(regs, REG_TDS_X1);
  s.tds_y1 = readFloatCDAB(regs, REG_TDS_Y1);
  s.tds_x2 = readFloatCDAB(regs, REG_TDS_X2);
  s.tds_y2 = readFloatCDAB(regs, REG_TDS_Y2);

  s.ph_x1  = readFloatCDAB(regs, REG_PH_X1);
  s.ph_y1  = readFloatCDAB(regs, REG_PH_Y1);
  s.ph_x2  = readFloatCDAB(regs, REG_PH_X2);
  s.ph_y2  = readFloatCDAB(regs, REG_PH_Y2);

  s.tdsSetpoint  = readFloatCDAB(regs, REG_TDS_SP);
  s.tdsTolerance = readFloatCDAB(regs, REG_TDS_TOL);
  s.phSetpoint   = readFloatCDAB(regs, REG_PH_SP);
  s.phTolerance  = readFloatCDAB(regs, REG_PH_TOL);

  s.phType       = regs[REG_PH_TYPE];
  s.tdsOnTimer   = regs[REG_TDS_ON_TIMER];
  s.tdsOffTimer  = regs[REG_TDS_OFF_TIMER];
  s.phOnTimer    = regs[REG_PH_ON_TIMER];
  s.phOffTimer   = regs[REG_PH_OFF_TIMER];

  return s;
}

bool settingsEqual(const Settings& a, const Settings& b) {
  return (a.tds_x1 == b.tds_x1 && a.tds_y1 == b.tds_y1 &&
          a.tds_x2 == b.tds_x2 && a.tds_y2 == b.tds_y2 &&
          a.ph_x1  == b.ph_x1  && a.ph_y1  == b.ph_y1  &&
          a.ph_x2  == b.ph_x2  && a.ph_y2  == b.ph_y2  &&
          a.phRawOffsetMv == b.phRawOffsetMv &&
          a.phNeutralMv   == b.phNeutralMv   &&
          a.phMvPerPh     == b.phMvPerPh     &&
          a.tdsSetpoint == b.tdsSetpoint && a.tdsTolerance == b.tdsTolerance &&
          a.phSetpoint  == b.phSetpoint  && a.phTolerance  == b.phTolerance  &&
          a.phType == b.phType &&
          a.tdsOnTimer  == b.tdsOnTimer  && a.tdsOffTimer  == b.tdsOffTimer &&
          a.phOnTimer   == b.phOnTimer   && a.phOffTimer   == b.phOffTimer);
}
