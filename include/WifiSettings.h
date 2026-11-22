#pragma once
#include <ArduinoJson.h>
#include <cstring>
inline bool validWifiSettings(const JsonDocument& in) {
  if(!in["mode"].is<int>())return false;
  int mode=in["mode"];if(mode==0)return true;if(mode!=1)return false;
  auto length=[&](const char* key)->size_t{return std::strlen(in[key]|"");};
  return length("ap_ssid")>=1&&length("ap_ssid")<=32&&length("ap_password")>=8&&length("ap_password")<=63&&
         length("sta_ssid")<=32&&length("sta_password")<=63;
  // channel is intentionally not read, including malformed legacy values.
}
