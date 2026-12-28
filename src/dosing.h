#ifndef DOSING_H
#define DOSING_H

#include <Arduino.h>
#include "settings.h"
#include "sensors.h"

// =============================================================================
//  LOGIKA DOSING (HYSTERESIS & SIKLUS ON/OFF TIMER)
// =============================================================================

class CycleTimer {
public:
  enum Phase : uint8_t { IDLE = 0, ON = 1, OFF = 2 };

  void update(bool enabled, uint32_t nowMs, uint16_t onSeconds, uint16_t offSeconds);
  void reset();

  bool isOn() const { return _phase == ON; }
  bool isOff() const { return _phase == OFF; }
  Phase getPhase() const { return _phase; }
  uint16_t getElapsedSec(uint32_t nowMs) const;

private:
  Phase _phase = IDLE;
  uint32_t _phaseStartMs = 0;
};

struct DosingState {
  bool tdsIsActive;
  bool phIsActive;
  CycleTimer tdsTimer;
  CycleTimer phTimer;

  bool relayA_Out;
  bool relayB_Out;
  bool relayPH_Out;
  bool relayPump_Out;
};

void dosingInit(DosingState& state);
void dosingUpdate(DosingState& state,
                  uint16_t mode,
                  bool dosingShiftActive,
                  bool irrigationShiftActive,
                  const SensorData& sensor,
                  const Settings& settings,
                  const bool manualRelays[4],
                  bool offlineFailsafe,
                  uint32_t nowMs);

#endif // DOSING_H
