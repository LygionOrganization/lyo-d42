#pragma once
#include <atomic>
#include <cstdint>
// External control traffic only; cached HTTP telemetry does not use the motor bus.
inline std::atomic<uint32_t> lastControlActivity{0};
inline bool displayRefreshDue(uint32_t now,uint32_t refreshed,uint32_t activity,
                              bool networkChanged,bool radioChanged,bool missionRunning) {
  if(radioChanged) return true;
  return !missionRunning && uint32_t(now-activity)>=1000 &&
         (networkChanged || uint32_t(now-refreshed)>=60000);
}
