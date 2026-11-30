#pragma once
#include <ArduinoJson.h>
#include <algorithm>
#include <cctype>
#include <string>
#include "MissionApi.h"

namespace BootSettings {
constexpr const char* path="/boot.mission";
// A failed or interrupted staging write must never replace the committed file.
inline bool commit(MissionApi::Storage& fs,const std::string& target,const std::string& data) {
  if(data.size()>MissionApi::MAX_BYTES || data.find('\0')!=std::string::npos) return false;
  std::string current;
  if(fs.read(target,current) && current==data)return true;
  const auto temp=target+".tmp";
  if(!fs.write(temp,data)){fs.remove(temp);return false;}
  std::string check;
  if(!fs.read(temp,check)||check!=data||!fs.rename(temp,target)) {
    fs.remove(temp);return false;
  }
  return true;
}
inline bool portable(int t) {
  return t==400 || t==411 || t==414 || (t>=416 && t<=418) || t==604 || t==809;
}
inline std::string macKey(std::string mac) {
  mac.erase(std::remove(mac.begin(),mac.end(),':'),mac.end());
  for(char& c:mac)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return mac;
}
// Keep the intro, unrelated steps and first occurrence position; remove duplicates.
inline bool upsert(const std::string& original,const std::string& command,std::string& result) {
  JsonDocument target,lineDoc;
  if(original.size()>MissionApi::MAX_BYTES || original.find('\0')!=std::string::npos ||
     command.find_first_of("\r\n")!=std::string::npos ||
     deserializeJson(target,command)||!target["T"].is<int>()) return false;
  auto first=original.find('\n');if(first==std::string::npos)return false;
  result=original.substr(0,first+1);bool replaced=false;
  for(size_t pos=first+1;pos<original.size();) {
    size_t end=original.find('\n',pos);if(end==std::string::npos)end=original.size();
    auto line=original.substr(pos,end-pos);pos=end+1;
    bool match=!deserializeJson(lineDoc,line)&&lineDoc["T"]==target["T"];
    if(match && target["T"]==414)
      match=macKey(lineDoc["mac"]|std::string())==macKey(target["mac"]|std::string());
    if(match){if(!replaced)result+=(lineDoc.as<JsonVariantConst>()==target.as<JsonVariantConst>()?line:command)+'\n';replaced=true;}
    else result+=line+'\n';
  }
  if(!replaced)result+=command+'\n';
  return result.size()<=MissionApi::MAX_BYTES;
}
// Delete the peer and every saved authorization in one committed file replacement.
// No deletion command or tombstone is appended to the startup mission.
inline bool erasePeer(const std::string& original,const std::string& mac,std::string& result) {
  const auto key=macKey(mac);
  if(key.size()!=12 || !std::all_of(key.begin(),key.end(),[](char c){return std::isxdigit(static_cast<unsigned char>(c));}) ||
     original.size()>MissionApi::MAX_BYTES || original.find('\0')!=std::string::npos)return false;
  auto first=original.find('\n');if(first==std::string::npos)return false;
  result=original.substr(0,first+1);
  for(size_t pos=first+1;pos<original.size();) {
    auto end=original.find('\n',pos);if(end==std::string::npos)end=original.size();
    auto line=original.substr(pos,end-pos);pos=end+1;
    JsonDocument entry;
    if(!deserializeJson(entry,line)) {
      if(entry["T"]==414 && macKey(entry["mac"]|std::string())==key)continue;
      if(entry["T"]==416) {
        bool changed=false;
        if(!entry["macs"].isNull()) {
          if(!entry["macs"].is<JsonArray>())return false;
          auto list=entry["macs"].as<JsonArray>();
          for(size_t i=list.size();i>0;--i) {
            if(macKey(list[i-1]|std::string())==key){list.remove(i-1);changed=true;}
          }
        }
        if(macKey(entry["mac"]|std::string())==key) {
          entry.remove("mac");entry.remove("allowed");changed=true;
        }
        if(changed){line.clear();serializeJson(entry,line);}
      }
    }
    result+=line+'\n';
  }
  return result.size()<=MissionApi::MAX_BYTES;
}
inline bool save(MissionApi::Storage& fs,const std::string& target,const std::string& command) {
  std::string original,updated;JsonDocument action;
  if(command.find_first_of("\r\n")!=std::string::npos || command.find('\0')!=std::string::npos ||
     !fs.read(target,original)||deserializeJson(action,command))return false;
  bool ok=action["T"]==422 ? action["mac"].is<const char*>()&&erasePeer(original,action["mac"].as<std::string>(),updated)
                           : upsert(original,command,updated);
  return ok&&commit(fs,target,updated);
}
// Preserve existing settings, and commit all missing defaults in one write.
inline bool defaults(MissionApi::Storage& fs,const std::vector<std::string>& commands) {
  std::string data;
  if(fs.exists(path)) {if(!fs.read(path,data))return false;}
  else data="Lyo-D42 startup settings\n";
  for(const auto& command:commands) {
    JsonDocument wanted; if(deserializeJson(wanted,command))return false;
    bool found=false;
    auto entries=MissionApi::lines(data);
    for(size_t i=1;i<entries.size();++i) {
      JsonDocument entry;
      if(!deserializeJson(entry,entries[i])&&entry["T"]==wanted["T"]){found=true;break;}
    }
    if(!found){std::string updated;if(!upsert(data,command,updated))return false;data=updated;}
  }
  return commit(fs,path,data);
}
// Restore singleton settings using the last occurrence, independent of file order.
inline std::vector<std::string> restorePlan(const std::string& data,bool& valid) {
  auto entries=MissionApi::lines(data);std::vector<std::string> result;
  valid=!entries.empty() && data.find('\0')==std::string::npos;
  for(size_t i=1;i<entries.size();++i) {
    if(entries[i].find_first_not_of(" \t\r")==std::string::npos)continue;
    JsonDocument d;
    if(deserializeJson(d,entries[i])||!d["T"].is<int>()){valid=false;continue;}
  }
  for(int type:{400,410,414,411,417,418,604,741,809,416}) {
    std::string last;
    for(size_t i=1;i<entries.size();++i) {
      JsonDocument d;if(deserializeJson(d,entries[i])||d["T"]!=type)continue;
      if(type==414)result.push_back(entries[i]);else last=entries[i];
    }
    if(!last.empty())result.push_back(last);
  }
  return result;
}
}
