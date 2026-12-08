#include <cassert>
#include <map>
#include <iostream>
#include "MissionApi.h"
#include "BootSettings.h"
#include "EspNowPolicy.h"
#include "SyncCommandValidation.h"
struct MemoryStorage : MissionApi::Storage {
  std::map<std::string, std::string> files;
  bool failWrite = false, failRename = false, corruptWrite=false, failStagingRead=false;
  int writes=0;
  bool read(const std::string& p, std::string& out) override {
    if (failStagingRead && p.size()>4 && p.substr(p.size()-4)==".tmp") return false;
    if (!files.count(p) || files[p].size() > MissionApi::MAX_BYTES) return false;
    out = files[p]; return true;
  }
  bool write(const std::string& p, const std::string& data) override {
    ++writes;
    if (failWrite) {files[p]=data.substr(0,data.size()/2);return false;}
    files[p] = corruptWrite ? data+"corrupt" : data; return true;
  }
  bool exists(const std::string& p) override { return files.count(p) != 0; }
  bool remove(const std::string& p) override { return files.erase(p) != 0; }
  bool rename(const std::string& a, const std::string& b) override {
    if (failRename || !files.count(a)) return false;
    files[b] = files[a]; files.erase(a); return true;
  }
  std::vector<std::string> names() override {
    std::vector<std::string> result;
    for (auto& item : files)
      if (item.first.size() > 9 && item.first.substr(item.first.size()-8) == ".mission")
        result.push_back(item.first.substr(1,item.first.size()-9));
    return result;
  }
};
int main() {
  std::string boot="intro\n{\"T\":411,\"mode\":1}\n{\"T\":740}\n{\"T\":411,\"mode\":1}\n", updated;
  assert(BootSettings::upsert(boot,R"({"T":411,"mode":0})",updated));
  assert(updated=="intro\n{\"T\":411,\"mode\":0}\n{\"T\":740}\n");
  boot=updated;assert(BootSettings::upsert(boot,R"({"T":411,"mode":0})",updated));assert(boot==updated);
  boot="intro\n{\"T\":414,\"mac\":\"aa:bb:cc:dd:ee:ff\"}\n{\"T\":414,\"mac\":\"112233445566\"}\n{\"T\":414,\"mac\":\"AABBCCDDEEFF\"}\n";
  assert(BootSettings::upsert(boot,R"({"T":414,"mac":"AA:BB:CC:DD:EE:FF"})",updated));
  assert(updated=="intro\n{\"T\":414,\"mac\":\"AA:BB:CC:DD:EE:FF\"}\n{\"T\":414,\"mac\":\"112233445566\"}\n");
  assert(!BootSettings::upsert("missing intro newline","{}",updated));
  assert(BootSettings::portable(809)&&!BootSettings::portable(803)&&!BootSettings::portable(419));
  assert(!BootSettings::portable(422)); // Deletion is applied, never replayed/exported.
  const std::string peersBoot="intro\n"
    "{\"T\":414,\"mac\":\"aa:bb:cc:dd:ee:ff\"}\n"
    "{\"T\":414,\"mac\":\"112233445566\"}\n"
    "{\"T\":414,\"mac\":\"AABBCCDDEEFF\"}\n"
    "{\"T\":416,\"enable\":true,\"allow_all\":false,\"macs\":[\"AA:BB:CC:DD:EE:FF\",\"112233445566\",\"aabbccddeeff\"]}\n"
    "{\"T\":416,\"enable\":true,\"allow_all\":true,\"mac\":\"AABBCCDDEEFF\",\"allowed\":true}\n"
    "{\"T\":411,\"mode\":1}\n";
  assert(BootSettings::erasePeer(peersBoot,"aabbccddeeff",updated));
  assert(updated.find("AA:BB:CC:DD:EE:FF")==std::string::npos&&updated.find("aabbccddeeff")==std::string::npos);
  auto remaining=MissionApi::lines(updated);JsonDocument remainingPeer,policy;
  assert(!deserializeJson(remainingPeer,remaining[1])&&remainingPeer["T"]==414&&remainingPeer["mac"]=="112233445566");
  assert(!deserializeJson(policy,remaining[2])&&policy["enable"]==true&&policy["allow_all"]==false);
  assert(policy["macs"].size()==1&&policy["macs"][0]=="112233445566");
  assert(!deserializeJson(policy,remaining[3])&&policy["allow_all"]==true&&policy["mac"].isNull()&&policy["allowed"].isNull());
  assert(updated.find("{\"T\":411,\"mode\":1}")!=std::string::npos);
  std::string again;assert(BootSettings::erasePeer(updated,"AA:BB:CC:DD:EE:FF",again)&&again==updated);
  assert(!BootSettings::erasePeer(peersBoot,"bad",again));
  MemoryStorage deleteStore;deleteStore.files[BootSettings::path]=peersBoot;
  const auto deletion=R"({"T":422,"mac":"AA:BB:CC:DD:EE:FF"})";
  for(auto fault:{&MemoryStorage::failWrite,&MemoryStorage::corruptWrite,&MemoryStorage::failStagingRead,&MemoryStorage::failRename}) {
    deleteStore.*fault=true;
    assert(!BootSettings::save(deleteStore,BootSettings::path,deletion));
    assert(deleteStore.files[BootSettings::path]==peersBoot);deleteStore.*fault=false;
  }
  assert(BootSettings::save(deleteStore,BootSettings::path,deletion));
  assert(deleteStore.files[BootSettings::path]==updated&&updated.find("422")==std::string::npos);
  auto deleteWrites=deleteStore.writes;
  assert(BootSettings::save(deleteStore,BootSettings::path,deletion)&&deleteStore.writes==deleteWrites);
  assert(BootSettings::save(deleteStore,BootSettings::path,R"({"T":422,"mac":"FFFFFFFFFFFF"})")&&deleteStore.writes==deleteWrites);
  std::cout<<"PASS peer deletion: duplicate MAC normalization, all saved grants removed, other settings preserved, atomic fault handling, idempotence and no tombstone growth\n";
  JsonDocument frame;deserializeJson(frame,R"({"T":803,"left":0.1,"right":0.1})");
  assert(!EspNowPolicy::mayExecute(true,false,true,true,frame));
  assert(!EspNowPolicy::mayExecute(false,true,true,true,frame));
  assert(!EspNowPolicy::mayExecute(true,true,false,false,frame));
  assert(EspNowPolicy::mayExecute(true,true,false,true,frame));
  assert(EspNowPolicy::mayExecute(true,true,true,false,frame));
  frame["espnow_chat"]=1;frame["text"]="text that resembles a command";
  assert(!EspNowPolicy::mayExecute(true,true,true,true,frame));
  std::cout<<"PASS boot settings: in-place update, singleton/peer dedup, idempotence, safe export; ESP-NOW default deny, allowlist, receive gate and chat isolation\n";

  MemoryStorage persistent;
  const std::vector<std::string> startup={R"({"T":400,"mode":0})",R"({"T":411,"mode":0})",R"({"T":416,"enable":false,"allow_all":false,"macs":[]})"};
  assert(BootSettings::defaults(persistent,startup));assert(persistent.writes==1);
  const auto committed=persistent.files[BootSettings::path];
  assert(BootSettings::defaults(persistent,startup));assert(persistent.writes==1);
  // Key order and whitespace do not wear flash when the setting is unchanged.
  assert(BootSettings::save(persistent,BootSettings::path,R"({"mode":0, "T":411})"));assert(persistent.writes==1);
  persistent.failWrite=true;
  assert(!BootSettings::save(persistent,BootSettings::path,R"({"T":411,"mode":1})"));
  assert(persistent.files[BootSettings::path]==committed);persistent.failWrite=false;
  persistent.corruptWrite=true;
  assert(!BootSettings::save(persistent,BootSettings::path,R"({"T":411,"mode":1})"));
  assert(persistent.files[BootSettings::path]==committed);persistent.corruptWrite=false;
  persistent.failStagingRead=true;
  assert(!BootSettings::save(persistent,BootSettings::path,R"({"T":411,"mode":1})"));
  assert(persistent.files[BootSettings::path]==committed);persistent.failStagingRead=false;
  persistent.failRename=true;
  assert(!BootSettings::save(persistent,BootSettings::path,R"({"T":411,"mode":1})"));
  assert(persistent.files[BootSettings::path]==committed);persistent.failRename=false;
  // Simulate a reboot with an interrupted temporary file: never promote it.
  persistent.files[std::string(BootSettings::path)+".tmp"]="incomplete new settings";
  assert(BootSettings::defaults(persistent,startup));assert(persistent.files[BootSettings::path]==committed);
  assert(!BootSettings::save(persistent,BootSettings::path,std::string(MissionApi::MAX_BYTES+1,'x')));
  bool planValid=false;
  MemoryStorage calibrationStore;
  assert(BootSettings::defaults(calibrationStore,startup));
  auto noCalibration=BootSettings::restorePlan(calibrationStore.files[BootSettings::path],planValid);
  assert(planValid && noCalibration.size()==startup.size());
  const auto initialLevel=R"({"T":741,"roll_deg":3,"pitch_deg":-4})";
  const auto updatedLevel=R"({"T":741,"roll_deg":-1,"pitch_deg":2})";
  assert(BootSettings::save(calibrationStore,BootSettings::path,initialLevel));
  const auto initialFile=calibrationStore.files[BootSettings::path];
  calibrationStore.failRename=true;
  assert(!BootSettings::save(calibrationStore,BootSettings::path,updatedLevel));
  assert(calibrationStore.files[BootSettings::path]==initialFile);
  calibrationStore.failRename=false;
  calibrationStore.files[BootSettings::path]+=std::string(initialLevel)+'\n';
  assert(BootSettings::save(calibrationStore,BootSettings::path,updatedLevel));
  const auto calibrationPlan=BootSettings::restorePlan(calibrationStore.files[BootSettings::path],planValid);
  assert(planValid && calibrationPlan.size()==startup.size()+1);
  assert(calibrationStore.files[BootSettings::path]==committed+updatedLevel+'\n');
  assert(calibrationPlan[2]==updatedLevel);
  auto plan=BootSettings::restorePlan("intro\n{\"T\":416,\"enable\":true}\n\n{\"T\":414,\"mac\":\"112233445566\"}\n{\"T\":400,\"mode\":0}\n{\"T\":803,\"left\":0.1}\n{\"T\":416,\"enable\":false}\n",planValid);
  assert(planValid&&plan.size()==3);
  JsonDocument first,last;deserializeJson(first,plan.front());deserializeJson(last,plan.back());
  assert(first["T"]==400&&last["T"]==416&&last["enable"]==false);
  plan=BootSettings::restorePlan("intro\n{broken\n{\"T\":411,\"mode\":0}\n",planValid);
  assert(!planValid&&plan.size()==1); // Bad lines do not hide later saved settings.
  std::cout<<"PASS persistence fault injection: short/corrupt writes, readback/rename errors, interrupted staging, wear avoidance, atomic defaults, ordered boot restoration and motion exclusion\n";

  auto sync = [](const char* input) {
    JsonDocument command; assert(!deserializeJson(command, input));
    return validSyncCommand(command);
  };
  assert(sync(R"({"T":16,"idn":2,"id":[1,2],"pos":[2047,2047],"spd":[100,100],"acc":[10,10]})"));
  assert(!sync(R"({"T":17,"idn":100000,"id":[1],"pos":[2047]})"));
  assert(!sync(R"({"T":17,"idn":2,"id":[1,2],"pos":[2047]})"));
  assert(!sync(R"({"T":17,"idn":2,"id":[1,1],"pos":[2047,2047]})"));
  assert(!sync(R"({"T":37,"idn":1,"id":[1],"pos":[4095]})"));
  assert(!sync(R"({"T":26,"idn":1,"id":[1],"pos":[2047],"spd":[0],"acc":[10],"tor":[150]})"));
  MemoryStorage fs;
  auto call = [&](const char* json, bool running = false) {
    JsonDocument in, out;
    assert(!deserializeJson(in, json));
    assert(MissionApi::handle(fs, in, out, running));
    return out;
  };
  auto out = call(R"({"T":301,"name":"demo","intro":"example","rid":42})");
  assert(out["ok"] && out["rid"] == 42);
  assert(!call(R"({"T":301,"name":"demo","intro":"other"})")["ok"]);
  for (auto name : {"../boot", "boot", "a/b", "", "a.mission"}) assert(!MissionApi::validName(name));
  assert(!call(R"({"T":302,"name":"boot"})")["ok"]);
  assert(!call(R"({"T":301,"name":"x","intro":"bad\nintro"})")["ok"]);
  assert(call(R"({"T":303,"name":"demo","json":"{\"T\":732,\"id\":1}"})")["ok"]);
  assert(!call(R"({"T":303,"name":"demo","json":"{\"T\":308,\"name\":\"demo\"}"})")["ok"]);
  assert(!call(R"({"T":303,"name":"demo","json":"{\"T\":740,\"rid\":1}"})")["ok"]);
  assert(!MissionApi::validStep(R"({"T":740,"rid":null})"));
  assert(!call(R"({"T":306,"name":"demo","step":0})")["ok"]);
  auto old = fs.files["/demo.mission"];
  fs.failWrite = true;
  assert(!call(R"({"T":305,"name":"demo","step":1,"json":"{\"T\":740}"})")["ok"]);
  assert(fs.files["/demo.mission"] == old); fs.failWrite = false;
  fs.failRename = true;
  assert(!call(R"({"T":305,"name":"demo","step":1,"json":"{\"T\":740}"})")["ok"]);
  assert(fs.files["/demo.mission"] == old); fs.failRename = false;
  assert(call(R"({"T":304,"name":"demo","step":1,"json":"{\"T\":51,\"delay\":10}"})")["ok"]);
  assert(call(R"({"T":302,"name":"demo"})")["total"] == 2);
  assert(call(R"({"T":306,"name":"demo","step":1})")["ok"]);
  assert(call(R"({"T":308,"name":"demo","interval":0,"loop":-1})")["status"] == "started");
  assert(!call(R"({"T":308,"name":"demo","interval":0,"loop":0})")["ok"]);
  assert(!call(R"({"T":309,"name":"demo"})", true)["ok"]);
  assert(call(R"({"T":301,"name":"draft_new","intro":"replacement"})")["ok"]);
  assert(call(R"({"T":303,"name":"draft_new","json":"{\"T\":740}"})")["ok"]);
  assert(!call(R"({"T":310,"source":"draft_new","name":"demo"})")["ok"]);
  fs.failRename = true;
  assert(!call(R"({"T":310,"source":"draft_new","name":"demo","overwrite":true})")["ok"]);
  assert(fs.files["/demo.mission"] == old); fs.failRename = false;
  assert(call(R"({"T":310,"source":"draft_new","name":"demo","overwrite":true})")["ok"]);
  assert(!fs.exists("/draft_new.mission"));
  assert(call(R"({"T":302,"name":"demo"})")["intro"] == "replacement");
  fs.files["/boot.mission"] = "secret configuration\n";
  assert(call(R"({"T":300})")["total"] == 1);
  assert(!call(R"({"T":302,"name":"demo","offset":2147483647})")["ok"]);
  for (int i = 0; i < 63; ++i) assert(call(R"({"T":303,"name":"demo","json":"{\"T\":740}"})")["ok"]);
  assert(!call(R"({"T":303,"name":"demo","json":"{\"T\":740}"})")["ok"]);
  assert(call(R"({"T":302,"name":"demo"})")["steps"].size() == 8);
  assert(call(R"({"T":302,"name":"demo"})")["next"] == 8);
  assert(call(R"({"T":309,"name":"demo"})")["ok"]);
  std::cout << "PASS mission CRUD, bounded pagination, validation, protected boot, atomic draft commit, write/rename failures and running guard\n";
}
