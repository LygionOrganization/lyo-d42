#include <ArduinoJson.h>
#include <atomic>
#include <mutex>
#include <cmath>
#include <cassert>
#include <iostream>
#include "ChassisMath.h"
#include "WifiPolicy.h"
#include "WifiSettings.h"
#include "EspNowPolicy.h"
#define private public
#include "LyoD42.h"
#undef private
#include "../src/LyoD42.cpp"
bool command(LyoD42& c,const char* text,uint32_t at=testClock){JsonDocument in,out;assert(!deserializeJson(in,text));assert(c.handle(in,out,at));return out["ok"].as<bool>();}
void poll(LyoD42& c,int ms=110){testClock+=ms;c.tick();}
static bool persistenceAccepted=false;
static int persistenceCalls=0;
static JsonDocument persistedConfig;
static bool persistConfig(const JsonDocument& candidate){++persistenceCalls;persistedConfig.set(candidate);return persistenceAccepted;}
int main(){
 // Reproduce boot T414 / disabled-radio / failed-init queries without calling IDF.
 {int calls=0;auto driverQuery=[&](){++calls;return true;};
  assert(!EspNowPolicy::peerExists(false,false,driverQuery));
  assert(!EspNowPolicy::peerExists(true,false,driverQuery));
  assert(!EspNowPolicy::peerExists(false,true,driverQuery));assert(calls==0);
  assert(EspNowPolicy::peerExists(true,true,driverQuery));assert(calls==1);
  assert(!EspNowPolicy::peerExists(true,true,[](){return false;}));}

 {JsonDocument config;deserializeJson(config,R"({"T":400,"mode":1,"ap_ssid":"Robot","ap_password":"12345678","channel":{"old":99},"sta_ssid":"Office","sta_password":"password"})");
 assert(validWifiSettings(config));config["ap_password"]="short";assert(!validWifiSettings(config));}

 assert(WifiStartup::transition(1,false,true,7999)==1);
 assert(WifiStartup::transition(1,false,true,8000)==2);
 assert(WifiStartup::transition(1,true,true,100)==3);
 assert(WifiStartup::transition(2,false,true,14999)==2);
 assert(WifiStartup::transition(2,false,true,15000)==3);
 assert(WifiStartup::transition(2,false,false,100)==3);
 assert(WifiStartup::transition(4,false,true,60000)==4);
 { WifiChannelScores scores;assert(scores.best()==1);scores.add(1,-30);assert(scores.best()==6);
   scores.add(6,-30);assert(scores.best()==11);scores.add(11,-30);assert(scores.busy());
   WifiChannelScores overlap;overlap.add(3,-30);assert(overlap.score[0]>0&&overlap.score[1]>0&&overlap.best()==11);
   WebControl::Sequence seq;auto token=WebControl::epoch.load();
   assert(seq.accept(token,1,100,100));assert(!seq.accept(token,1,100,100));assert(!seq.accept(token,2,100,301));
   WebControl::revoke();assert(!seq.accept(token,3,100,100));assert(seq.accept(WebControl::epoch,1,100,100));
 }
 { WebControl::Owner owner;const auto initial=WebControl::epoch.load();
   assert(owner.id==0);assert(owner.claim(10,100));const auto token=WebControl::epoch.load();assert(token!=initial);
   assert(!owner.claim(11,200));owner.release(11);assert(owner.id==10&&WebControl::epoch.load()==token);
   assert(owner.claim(11,1100));assert(owner.id==11&&WebControl::epoch.load()!=token);
   owner.release(10);assert(owner.id==11);owner.release(11);assert(owner.id==0);
   assert(owner.claim(12,UINT32_MAX-500));assert(!owner.claim(13,100));assert(owner.claim(13,600));
 }
 { LyoD42 web;web.begin();
   auto webCommand=[&](){JsonDocument in,out;in["T"]=804;in["v"]=.05;in["w"]=0;in["_web"]=WebControl::epoch.load();web.handle(in,out,testClock);assert(out["ok"]==true);};
   {JsonDocument future,out;future["T"]=804;future["v"]=.05;future["w"]=0;future["_web"]=WebControl::epoch.load();
    web.handle(future,out,testClock+30);assert(out["ok"]==true);poll(web,10);assert(web.enabled_);
    JsonDocument stale,rejected;stale.set(future);web.handle(stale,rejected,testClock-201);
    assert(rejected["ok"]==false&&rejected["error"]=="expired web command");assert(web.enabled_);}
   webCommand();const auto timeoutCount=WebControl::timeouts.load();WebControl::revoke();poll(web,10);
   assert(!web.enabled_&&std::string(web.state_)=="stopped"&&WebControl::timeouts.load()==timeoutCount);
   webCommand();auto beforeTimeout=WebControl::epoch.load();poll(web,501);assert(!web.enabled_);
   assert(WebControl::epoch.load()==beforeTimeout);
   {JsonDocument stale,out;stale["T"]=804;stale["v"]=.05;stale["w"]=0;stale["_web"]=beforeTimeout;web.handle(stale,out,testClock-501);assert(out["ok"]==false&&!web.enabled_);}
   webCommand(); // A fresh command executes on the first attempt after timeout.
   {JsonDocument zero,out;zero["T"]=804;zero["v"]=0;zero["w"]=0;zero["_web"]=WebControl::epoch.load();web.handle(zero,out,testClock);assert(out["ok"]==true);}
   poll(web,501);assert(!web.enabled_&&std::string(web.state_)!="watchdog");
   webCommand();assert(command(web,"{\"T\":804,\"v\":0.04,\"w\":0}"));
   WebControl::revoke();poll(web,501);assert(web.enabled_); // Wired takeover survives web disconnect/timeout.
   command(web,"{\"T\":800}");
   webCommand();auto old=WebControl::epoch.load();web.requestStop();poll(web,10);
   JsonDocument in,out;in["T"]=804;in["v"]=.05;in["w"]=0;in["_web"]=old;web.handle(in,out,testClock);assert(out["ok"]==false&&!web.enabled_);
 }

 assert(std::abs(lyo_d42::stepsPerMeter-54767.7531706)<0.0001);
 assert(lyo_d42::speedRegister(lyo_d42::rpmToMps(60))==237);
 assert(lyo_d42::lightDuty(0,.7)==0&&lyo_d42::lightDuty(.0001,.7)>=716&&lyo_d42::lightDuty(1,.7)==1023);
 double l=.2,r=.1;lyo_d42::limit(l,r,.1);assert(l==.1&&r==.05);
 LyoD42 c;c.begin();assert(c.ready_&&!c.enabled_&&duty==0);
 assert(c.minDuty_==0.10);
 assert(!command(c,"{\"T\":809,\"timeout_ms\":5000}"));assert(c.timeout_==3000);
 JsonDocument telemetry;c.snapshot(telemetry);assert(telemetry["wheels"][0]["temperature_c"]==36 && telemetry["wheels"][1]["temperature_c"]==37);
 assert(command(c,"{\"T\":804,\"v\":0.1,\"w\":0}"));
 command(c,"{\"T\":800}");
 assert(command(c,"{\"T\":801,\"enable\":true}"));
 assert(!command(c,"{\"T\":801,\"enable\":true}"));
 assert(command(c,"{\"T\":804,\"v\":0.05,\"w\":0}"));assert(fake::speed[0]>0&&fake::speed[1]<0);
 assert(!command(c,"{\"T\":804,\"v\":\"0.1\",\"w\":0}"));
 assert(!command(c,"{\"T\":804,\"v\":0.1,\"w\":0}",testClock-3000));
 poll(c,3000);assert(!c.enabled_&&std::string(c.state_)=="watchdog");
 int writes=fake::writes;poll(c);poll(c);assert(fake::writes==writes);
 assert(command(c,"{\"T\":801,\"enable\":true}"));
 assert(command(c,"{\"T\":804,\"v\":0,\"w\":1}"));assert(fake::speed[0]<0&&fake::speed[1]<0);
 c.requestStop();poll(c);assert(!c.enabled_);
 assert(command(c,"{\"T\":801,\"enable\":true}"));
 fake::targets[0]=fake::pos[0]=61000;
 fake::targets[1]=fake::pos[1]=500;
 assert(command(c,"{\"T\":805,\"distance\":0.8,\"speed\":0.03,\"acc\":15}"));
 assert(fake::targets[0]==91000 && fake::targets[1]==-29500);
 assert(!command(c,"{\"T\":804,\"v\":0.1,\"w\":0}"));
 // An idle feedback sample before either wheel starts must not issue the next increment.
 fake::moving[0]=fake::moving[1]=0;
 poll(c,150);assert(c.segment_ && fake::stepWrites[0]==1 && fake::stepWrites[1]==1);
 fake::moving[1]=1;
 fake::pos[0]=fake::targets[0]&0xffff;
 assert(command(c,"{\"T\":810}"));
 assert(!command(c,"{\"T\":805,\"distance\":0.8,\"speed\":0.03}"));
 poll(c,150);assert(fake::stepWrites[0]==1 && fake::stepWrites[1]==1);
 fake::moving[1]=0;
 poll(c,150);assert(c.segment_ && fake::targets[0]==104814 && fake::targets[1]==-43314);
 assert(fake::stepWrites[0]==2 && fake::stepWrites[1]==2);
 fake::pos[0]=fake::targets[0]&0xffff;
 fake::pos[1]=fake::targets[1]&0xffff;
 fake::moving[0]=fake::moving[1]=0;
 poll(c,150);assert(!c.enabled_&&std::string(c.state_)=="completed");
 assert(command(c,"{\"T\":805,\"distance\":-0.8,\"speed\":0.03}"));
 assert(fake::targets[0]==74814 && fake::targets[1]==-13314);
 command(c,"{\"T\":800}");
 assert(command(c,"{\"T\":801,\"enable\":true}"));
 const int turnSteps=int(std::lround(lyo_d42::turnWheelDistance(90)*lyo_d42::stepsPerMeter));
 assert(command(c,"{\"T\":806,\"degrees\":90,\"speed\":0.03}"));
 assert(fake::targets[0]==74814-turnSteps && fake::targets[1]==-13314-turnSteps);
 command(c,"{\"T\":800}");
 assert(command(c,"{\"T\":806,\"degrees\":-90,\"speed\":0.03}"));
 assert(fake::targets[0]==74814 && fake::targets[1]==-13314);
 c.requestStop();poll(c);fake::moving[0]=fake::moving[1]=0;
 const int beforeFailure=fake::stepWrites[0];
 fake::stepUnsupportedId=41;
 assert(!command(c,"{\"T\":805,\"distance\":0.1,\"speed\":0.03}"));
 assert(!c.enabled_ && c.errorId_==41 && fake::stepWrites[0]==beforeFailure);
 fake::stepUnsupportedId=0;
 fake::lostStepAckId=41;
 assert(!command(c,"{\"T\":805,\"distance\":0.1,\"speed\":0.03}"));
 poll(c);assert(!c.enabled_ && fake::torque[0]==0 && fake::torque[1]==0);
 assert(fake::stepWrites[0]==beforeFailure+1 && fake::stepWrites[1]==beforeFailure+1);
 fake::lostStepAckId=0;
 assert(command(c,"{\"T\":805,\"distance\":0.1,\"speed\":0.03}"));
 assert(fake::lastStepWord[0]==0x1565 && fake::lastStepWord[1]==0x9565);
 command(c,"{\"T\":800}");
 assert(command(c,"{\"T\":805,\"distance\":-0.1,\"speed\":0.03}"));
 assert(fake::lastStepWord[0]==0x9565 && fake::lastStepWord[1]==0x1565);
 command(c,"{\"T\":800}");
 assert(command(c,"{\"T\":805,\"distance\":0.01,\"speed\":0.03}"));
 fake::moving[0]=fake::moving[1]=0;
 ++fake::pos[0];  // Only the left wheel responded.
 for(int pollCount=0;pollCount<30 && c.enabled_;++pollCount){assert(command(c,"{\"T\":810}"));poll(c,200);}
 assert(!c.enabled_);
 assert(std::string(c.state_)=="position_timeout" && c.errorId_==41);
 assert(std::string(c.motorError_)=="step_motion_unconfirmed");
 assert(command(c,"{\"T\":801,\"enable\":true}"));fake::status[0]=4;poll(c);assert(!c.enabled_);fake::status[0]=16;
 assert(command(c,"{\"T\":801,\"enable\":true}"));fake::failId=41;poll(c);assert(!c.enabled_);fake::failId=0;
 testClock=0xfffffff0U;assert(command(c,"{\"T\":801,\"enable\":true}"));poll(c,3000);assert(!c.enabled_);
 assert(command(c,"{\"T\":807,\"brightness\":0.001}"));assert(duty==103);
 assert(command(c,"{\"T\":807,\"brightness\":1}"));assert(duty==1023);
 assert(command(c,"{\"T\":807,\"brightness\":0}"));assert(duty==0);
 assert(!command(c,"{\"T\":807,\"brightness\":1.1}"));
 LyoD42 bad;fake::phase=16;bad.begin();assert(bad.ready_&&fake::phase==16);
 assert(bad.errorId_==0);
 assert(command(bad,"{\"T\":803,\"left\":0,\"right\":0.03}"));
 assert(fake::torque[0]==0&&fake::torque[1]==1);
 command(bad,"{\"T\":800}");assert(fake::torque[0]==0&&fake::torque[1]==0);fake::phase=0;
 assert(command(bad,"{\"T\":801,\"enable\":true}")); // explicit retry after fixing configuration
 command(bad,"{\"T\":800}");
 // Only ID41 and ID42 exist in this fake. Every unicast asserts that invariant.
 for(int id:{41,42}) {
   fake::failId=id; LyoD42 late; late.begin();
   assert(!late.ready_&&!late.enabled_&&late.errorId_==id);
   assert(!command(late,"{\"T\":801,\"enable\":true}"));
   fake::failId=0; poll(late); assert(!late.enabled_); // no automatic resume
   assert(command(late,"{\"T\":801,\"enable\":true}"));
   assert(late.ready_&&late.errorId_==0&&fake::speed[0]==0&&fake::speed[1]==0);
   command(late,"{\"T\":800}");
 }
 fake::multiplier=0; LyoD42 config; config.begin();config.setSettingsPersistence([](const JsonDocument&){return true;});
 assert(!command(config,"{\"T\":801,\"enable\":true}"));
 assert(std::string(config.motorError_)=="acceleration_multiplier_zero");fake::multiplier=1;
 fake::status[1]=4;assert(!command(config,"{\"T\":801,\"enable\":true}"));
 assert(config.errorId_==41&&std::string(config.motorError_)=="driver_fault");fake::status[1]=16;
 assert(command(config,"{\"T\":801,\"enable\":true}"));command(config,"{\"T\":800}");
 config.requestStop();assert(!command(config,"{\"T\":801,\"enable\":true}"));poll(config);
 fake::ioDelay=350;assert(!command(config,"{\"T\":801,\"enable\":true}"));fake::ioDelay=0;
 assert(!config.enabled_&&fake::torque[0]==0&&fake::torque[1]==0);
 taskResult=0;LyoD42 noTask;noTask.begin();taskResult=1;
 assert(!command(noTask,"{\"T\":801,\"enable\":true}"));
 assert(std::string(noTask.state_)=="task_start_failed");
 assert(command(config,"{\"T\":811,\"hold\":true}"));
 assert(config.hold_&&fake::holdCurrent==60);poll(config,1000);assert(config.enabled_);
 assert(command(config,"{\"T\":804,\"v\":0.03,\"w\":0}"));
 assert(config.holdEnabled_&&!config.hold_&&!config.position_&&fake::speed[0]>0&&fake::speed[1]<0);
 assert(command(config,"{\"T\":811,\"hold\":true}"));assert(!config.hold_&&config.left_>0);
 assert(command(config,"{\"T\":811,\"hold\":false}"));assert(config.enabled_&&!config.holdEnabled_&&config.left_>0);
 assert(command(config,"{\"T\":811,\"hold\":true}"));
 assert(command(config,"{\"T\":804,\"v\":0,\"w\":0}"));
 assert(config.hold_&&config.holdEnabled_&&fake::holdCurrent==60&&fake::torque[0]==1&&fake::torque[1]==1);
 int holdWrites=fake::writes;
 assert(command(config,"{\"T\":804,\"v\":0,\"w\":0}"));assert(fake::writes==holdWrites);
 assert(command(config,"{\"T\":805,\"distance\":0.1,\"speed\":0.03}"));
 assert(!config.hold_&&config.segment_&&fake::holdCurrent==200);
 fake::pos[0]=fake::targets[0];fake::pos[1]=fake::targets[1];fake::moving[0]=fake::moving[1]=0;
 poll(config,150);assert(config.hold_&&fake::holdCurrent==60&&std::string(config.state_)=="completed");

 assert(command(config,"{\"T\":811,\"hold\":false}"));assert(!config.enabled_);
 assert(command(config,"{\"T\":804,\"v\":0.03,\"w\":0}"));
 assert(command(config,"{\"T\":804,\"v\":0,\"w\":0}"));assert(!config.enabled_);
 config.releaseForDebug();assert(config.debug_);assert(command(config,"{\"T\":804,\"v\":0.03,\"w\":0}"));assert(!config.debug_);
 command(config,"{\"T\":800}");
 assert(command(config,"{\"T\":809,\"timeout_ms\":1000}"));assert(config.timeout_==1000);
 assert(!command(config,"{\"T\":809,\"timeout_ms\":99}"));
 assert(!command(config,"{\"T\":809,\"timeout_ms\":60001}"));
 assert(command(config,"{\"T\":811,\"hold\":true}"));
 poll(config,999);assert(config.enabled_);
 assert(command(config,"{\"T\":810}"));poll(config,999);assert(config.enabled_);
 assert(command(config,"{\"T\":808}"));poll(config,1);assert(!config.enabled_);
 assert(lyo_d42::speedRegister(10)==547&&lyo_d42::speedRegister(-10)==-547);
 assert(std::abs(lyo_d42::maxSpeed-0.50)<0.0001);

 const int readsBeforeIdle=fake::currentReads;
 LyoD42 ramp;ramp.begin();
 JsonDocument amps,readStatus;readStatus["T"]=808;
 auto assertZeroCurrent=[&]{
   amps.clear();assert(ramp.handle(readStatus,amps,testClock)&&amps["ok"]==true);
   for(int i=0;i<2;++i)assert(amps["wheels"][i]["current_valid"]==true && amps["wheels"][i]["current_raw"]==0);
 };
 assertZeroCurrent();poll(ramp,500);assertZeroCurrent();
 assert(fake::currentReads==readsBeforeIdle); // Ignore the driver's retained 150 with outputs off.
 assert(!command(ramp,"{\"T\":804,\"v\":0.1,\"w\":0,\"accel_mps2\":0}"));
 assert(!command(ramp,"{\"T\":804,\"v\":0.1,\"w\":0,\"accel_mps2\":0.2,\"acc\":15}"));
 assert(command(ramp,"{\"T\":803,\"left\":0.1,\"right\":0.05,\"accel_mps2\":0.2}"));
 poll(ramp,50);assert(std::abs(ramp.appliedLeft_-.01)<1e-6 && std::abs(ramp.appliedRight_-.005)<1e-6);
 for(int i=0;i<10;++i)poll(ramp,50);assert(std::abs(ramp.appliedLeft_-.1)<1e-6);
 ramp.snapshot(amps);assert(amps["wheels"][0]["current_raw"]==123 && amps["wheels"][1]["current_raw"]==-45);
 assert(command(ramp,"{\"T\":804,\"v\":0,\"w\":0,\"accel_mps2\":0.2,\"soft_stop\":true}"));
 poll(ramp,50);assert(ramp.enabled_&&ramp.appliedLeft_>.08);
 for(int i=0;i<12;++i)poll(ramp,50);assert(!ramp.enabled_&&fake::torque[0]==0&&fake::torque[1]==0);assertZeroCurrent();
 assert(command(ramp,"{\"T\":811,\"hold\":true}"));
 assert(command(ramp,"{\"T\":804,\"v\":0.1,\"w\":0,\"accel_mps2\":0.2}"));
 for(int i=0;i<12;++i)poll(ramp,50);
 assert(command(ramp,"{\"T\":804,\"v\":0,\"w\":0,\"accel_mps2\":0.2}"));
 for(int i=0;i<12;++i)poll(ramp,50);assert(ramp.hold_&&fake::holdCurrent==60);
 ramp.snapshot(amps);assert(amps["wheels"][0]["current_valid"]==true && amps["wheels"][0]["current_raw"]==123);
 fake::reenableOnTarget=true;assert(command(ramp,"{\"T\":811,\"hold\":false}"));
 assert(!ramp.releasePending_&&fake::torque[0]==0&&fake::torque[1]==0);assertZeroCurrent();fake::reenableOnTarget=false;
 assert(command(ramp,"{\"T\":804,\"v\":0.1,\"w\":0,\"accel_mps2\":0.2}"));poll(ramp,50);
 fake::ignoreDisable=true;command(ramp,"{\"T\":800}");assert(ramp.releasePending_);
 ramp.snapshot(amps);assert(amps["wheels"][0]["current_valid"]==false && amps["wheels"][0]["current_raw"].isNull());
 fake::ignoreDisable=false;fake::failTorqueReadId=41;poll(ramp,110);assert(ramp.releasePending_);
 ramp.snapshot(amps);assert(amps["wheels"][0]["current_valid"]==true && amps["wheels"][0]["current_raw"]==0);
 assert(amps["wheels"][1]["current_valid"]==false && amps["wheels"][1]["current_raw"].isNull());
 fake::failTorqueReadId=0;poll(ramp,110);assert(!ramp.releasePending_&&fake::torque[0]==0&&fake::torque[1]==0);assertZeroCurrent();
 fake::currentUnsupported=true;poll(ramp,600);assertZeroCurrent();
 assert(command(ramp,"{\"T\":804,\"v\":0.1,\"w\":0}"));poll(ramp,110);ramp.snapshot(amps);
 assert(amps["wheels"][0]["current_valid"]==false && amps["wheels"][0]["current_raw"].isNull());
 assert(ramp.enabled_);fake::currentUnsupported=false;
 assert(command(ramp,"{\"T\":804,\"v\":0.1,\"w\":0,\"accel_mps2\":0.01}"));poll(ramp,50);
 poll(ramp,3000);assert(!ramp.enabled_&&!ramp.ramp_); // Watchdog bypasses a slow ramp.
 assert(command(ramp,"{\"T\":804,\"v\":0.1,\"w\":0,\"accel_mps2\":0.2}"));poll(ramp,50);
 assert(command(ramp,"{\"T\":804,\"v\":0,\"w\":0,\"accel_mps2\":0.2,\"soft_stop\":false}"));
 assert(!ramp.enabled_&&!ramp.ramp_&&fake::torque[0]==0&&fake::torque[1]==0);

 assert(lyo_d42::speedMps(lyo_d42::speedRegister(1))<=0.50);
 assert(!command(ramp,"{\"T\":809,\"max_speed\":0.501}"));
 // The default is 0.50 m/s; lower saved limits still bound quantization.
 { LyoD42 fast;fast.begin();fast.setSettingsPersistence([](const JsonDocument&){return true;});assert(fast.maxSpeed_==.50);assert(command(fast,"{\"T\":809,\"max_speed\":0.45}"));
   assert(lyo_d42::speedRegister(.5,.45)==492&&lyo_d42::speedRegister(-.5,.45)==-492);
   assert(command(fast,"{\"T\":804,\"v\":0.5,\"w\":0}"));assert(std::abs(fast.left_-.45)<1e-6&&fake::speed[0]==492&&fake::speed[1]==-492);
   command(fast,"{\"T\":800}");assert(command(fast,"{\"T\":809,\"max_speed\":0.5}"));
   assert(command(fast,"{\"T\":804,\"v\":0.5,\"w\":0}"));assert(fast.left_==.5&&fast.right_==.5&&fake::speed[0]==547&&fake::speed[1]==-547);
   command(fast,"{\"T\":800}");assert(command(fast,"{\"T\":805,\"distance\":0.1,\"speed\":0.5}"));
   assert(fast.moveSpeed_==.5);command(fast,"{\"T\":800}");
   assert(command(fast,"{\"T\":806,\"degrees\":90,\"speed\":0.5}"));command(fast,"{\"T\":800}");
   assert(!command(fast,"{\"T\":809,\"max_speed\":0.501}"));
 }
 LyoD42 settings;settings.begin();settings.setSettingsPersistence(persistConfig);
 assert(!command(settings,"{\"T\":809,\"can_id\":7,\"timeout_ms\":5500}"));
 assert(settings.canId()==1&&settings.timeout_==3000);assert(persistenceCalls==1);
 persistenceAccepted=true;
 assert(command(settings,"{\"T\":809,\"can_id\":7,\"timeout_ms\":5500}"));
 assert(settings.canId()==7&&settings.timeout_==5500&&persistenceCalls==2);
 assert(persistedConfig["max_speed"]==settings.maxSpeed_&&persistedConfig["current"]==settings.current_);
 assert(persistedConfig["min_duty"]==0.10);
 assert(command(settings,"{\"T\":809,\"min_duty\":0.25}"));
 assert(persistedConfig["min_duty"]==0.25&&settings.minDuty_==0.25);
 assert(command(settings,"{\"T\":807,\"brightness\":0.0001}"));assert(duty==256);
 assert(!settings.enabled_);
 LyoD42 notice;notice.begin();assert(command(notice,"{\"T\":807,\"brightness\":0.25}"));
 const int baseDuty=duty;notice.receiveNotice();poll(notice,10);assert(duty!=baseDuty);poll(notice,100);assert(duty==baseDuty);
 assert(!notice.enabled_); // Notification never enables motors or changes heartbeat.
 std::cout<<"PASS production chassis: units/direction, limits, input validation, disabled startup, watchdog/wrap, stop dedup, segmented position, rotation, faults, missing motor, LED\n";
}
