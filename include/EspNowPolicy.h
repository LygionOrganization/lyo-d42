#pragma once
#include <ArduinoJson.h>

namespace EspNowPolicy {
inline bool isCommand(const JsonDocument& frame) {
  return frame["T"].is<int>() && frame["espnow_chat"].isNull();
}
inline bool mayExecute(bool receiving,bool enabled,bool all,bool selected,const JsonDocument& frame) {
  return receiving && enabled && (all || selected) && isCommand(frame);
}
}
