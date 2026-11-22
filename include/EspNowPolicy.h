#pragma once
#include <ArduinoJson.h>

namespace EspNowPolicy {
// Some IDF peer queries dereference internal state before checking initialization.
// The callback must never run before successful init or after radio shutdown.
template<class Query>
inline bool peerExists(bool radioReady,bool initialized,Query query) {
  return radioReady && initialized && query();
}

inline bool isCommand(const JsonDocument& frame) {
  return frame["T"].is<int>() && frame["espnow_chat"].isNull();
}
inline bool mayExecute(bool receiving,bool enabled,bool all,bool selected,const JsonDocument& frame) {
  return receiving && enabled && (all || selected) && isCommand(frame);
}
}
