#include "dosing.h"

void CycleTimer::reset() {
  _phase = IDLE;
  _phaseStartMs = 0;
}

uint16_t CycleTimer::getElapsedSec(uint32_t nowMs) const {
  if (_phase == IDLE) return 0;
  return (uint16_t)((nowMs - _phaseStartMs) / 1000);
}

void CycleTimer::update(bool enabled, uint32_t nowMs, uint16_t onSeconds, uint16_t offSeconds) {
  if (!enabled || onSeconds == 0) {
    reset();
    return;
  }

  if (_phase == IDLE) {
    _phase = ON;
    _phaseStartMs = nowMs;
    return;
  }

  uint32_t elapsedMs = nowMs - _phaseStartMs;
  if (_phase == ON) {
    if (elapsedMs >= (uint32_t)onSeconds * 1000) {
      if (offSeconds > 0) {
        _phase = OFF;
        _phaseStartMs = nowMs;
      } else {
        _phaseStartMs = nowMs; // Loop ON jika offSeconds == 0
      }
    }
  } else if (_phase == OFF) {
    if (elapsedMs >= (uint32_t)offSeconds * 1000) {
      _phase = ON;
      _phaseStartMs = nowMs;
    }
  }
}

void dosingInit(DosingState& state) {
  state.tdsIsActive   = false;
  state.phIsActive    = false;
  state.tdsTimer.reset();
  state.phTimer.reset();
  state.relayA_Out    = false;
  state.relayB_Out    = false;
  state.relayPH_Out   = false;
  state.relayPump_Out = false;
}

void dosingUpdate(DosingState& state,
                  uint16_t mode,
                  bool dosingShiftActive,
                  bool irrigationShiftActive,
                  const SensorData& sensor,
                  const Settings& settings,
                  const bool manualRelays[4],
                  bool offlineFailsafe,
                  uint32_t nowMs) {
  // ---------------------------------------------------------------------------
  // 1. MODE MANUAL (mode == 0)
  // ---------------------------------------------------------------------------
  if (mode == 0) {
    state.tdsTimer.reset();
    state.phTimer.reset();
    state.tdsIsActive = false;
    state.phIsActive  = false;

    if (offlineFailsafe) {
      // Jika di mode manual tapi komunikasi terputus > 60 dtk -> matikan paksa relay
      state.relayA_Out    = false;
      state.relayB_Out    = false;
      state.relayPH_Out   = false;
      state.relayPump_Out = false;
    } else {
      // Ikuti perintah manual dari tombol HMI
      state.relayA_Out    = manualRelays[0];
      state.relayB_Out    = manualRelays[1];
      state.relayPH_Out   = manualRelays[2];
      state.relayPump_Out = manualRelays[3];
    }
    return;
  }

  // ---------------------------------------------------------------------------
  // 2. MODE AUTO (mode == 1)
  // ---------------------------------------------------------------------------
  if (offlineFailsafe) {
    // Batas waktu offline AUTO habis -> hentikan semua output demi keselamatan
    state.tdsTimer.reset();
    state.phTimer.reset();
    state.tdsIsActive   = false;
    state.phIsActive    = false;
    state.relayA_Out    = false;
    state.relayB_Out    = false;
    state.relayPH_Out   = false;
    state.relayPump_Out = false;
    return;
  }

  // A. Komparasi Hysteresis TDS
  float tdsLowerLimit = settings.tdsSetpoint - settings.tdsTolerance;
  if (sensor.finalTdsPpm < tdsLowerLimit) {
    state.tdsIsActive = true;
  } else if (sensor.finalTdsPpm >= settings.tdsSetpoint) {
    state.tdsIsActive = false;
  }

  // B. Komparasi Hysteresis pH
  if (sensor.phSensorFault) {
    // Proteksi: jangan dosing jika sensor pH rusak / lepas
    state.phIsActive = false;
  } else {
    float phLowerLimit = settings.phSetpoint - settings.phTolerance;
    float phUpperLimit = settings.phSetpoint + settings.phTolerance;

    if (settings.phType == 0) {
      // 0 = pH Down (asam): aktif jika pH > batas atas, mati jika pH <= setpoint
      if (sensor.finalPhValue > phUpperLimit) {
        state.phIsActive = true;
      } else if (sensor.finalPhValue <= settings.phSetpoint) {
        state.phIsActive = false;
      }
    } else {
      // 1 = pH Up (basa): aktif jika pH < batas bawah, mati jika pH >= setpoint
      if (sensor.finalPhValue < phLowerLimit) {
        state.phIsActive = true;
      } else if (sensor.finalPhValue >= settings.phSetpoint) {
        state.phIsActive = false;
      }
    }
  }

  // C. Update Siklus Timer
  bool tdsEnable = (dosingShiftActive && state.tdsIsActive);
  state.tdsTimer.update(tdsEnable, nowMs, settings.tdsOnTimer, settings.tdsOffTimer);

  bool phEnable = (dosingShiftActive && state.phIsActive && !sensor.phSensorFault);
  state.phTimer.update(phEnable, nowMs, settings.phOnTimer, settings.phOffTimer);

  // D. Eksekusi Output Relay
  state.relayA_Out    = state.tdsTimer.isOn();
  state.relayB_Out    = state.tdsTimer.isOn();
  state.relayPH_Out   = state.phTimer.isOn();
  state.relayPump_Out = irrigationShiftActive; // Pompa menyala saat jadwal irigasi aktif
}
