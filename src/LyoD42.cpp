#include "LyoD42.h"
#include "BusGuard.h"
#include <WiFi.h>

LyoD42 chassis;
namespace {
constexpr uint8_t stepMode = 3;
void turnaround() { Serial1.flush(); delayMicroseconds(2000); }
bool number(const JsonDocument& d,const char* key,double low,double high) {
  return d[key].is<double>() && std::isfinite(d[key].as<double>()) && d[key].as<double>()>=low && d[key].as<double>()<=high;
}
bool integer(const JsonDocument& d,const char* key,int low,int high) {
  return d[key].is<int>() && d[key].as<int>()>=low && d[key].as<int>()<=high;
}
}
bool LyoD42::good(int result) { return result>0 && driver_.getLastError()==0; }

void LyoD42::setTorqueState(int wheel,bool enabled) {
  if(torque_[wheel]!=enabled) {
    torque_[wheel]=enabled;
    currentValid_[wheel]=false;
    currentSampled_=false;
  }
}

void LyoD42::begin() {
  ledcAttach(21,20000,10); ledcWrite(21,0);
  driver_.pSerial=&Serial1; driver_.IOTimeOut=15;
  {
    BusGuard bus;
    ready_=prepareMotors();
    stop(ready_?"disabled":"initialization_failed");
  }
  taskRunning_=xTaskCreatePinnedToCore([](void* arg){
    auto* self=static_cast<LyoD42*>(arg);
    for(;;) { self->tick(); vTaskDelay(pdMS_TO_TICKS(10)); }
  },"Lyo-D42",6144,this,3,nullptr,1)==pdPASS;
  if(!taskRunning_) {
    ready_=false; state_="task_start_failed";
  }
}

bool LyoD42::motorError(int id,const char* reason) {
  // Keep the first failure so cleanup cannot hide the original diagnosis.
  if(!errorId_) { errorId_=id; motorError_=reason; }
  return false;
}
bool LyoD42::prepareMotors() {
  errorId_=0; motorError_="";
  // The product has exactly two required bus devices. Never scan or require a Node.
  if(!setMode(1)) return false;
  for(int i=0;i<2;++i) {
    turnaround(); accMultiplier_[i]=driver_.readByte(lyo_d42::wheelIds[i],86);
    if(driver_.getLastError()!=0 || accMultiplier_[i]<0) return motorError(lyo_d42::wheelIds[i],"acceleration_read_failed");
    if(accMultiplier_[i]==0) return motorError(lyo_d42::wheelIds[i],"acceleration_multiplier_zero");
  }
  return readFeedback();
}
bool LyoD42::setMode(uint8_t mode) {
  bool ok=true;
  for(int index=0;index<2;++index) {
    const int i=lyo_d42::wheelIds[index];
    turnaround(); if(!good(driver_.EnableTorque(i,0))) { ok=motorError(i,"disable_ack_failed"); continue; }
    setTorqueState(index,false);
    // Lock before changing mode: runtime changes must not wear EEPROM.
    turnaround(); if(!good(driver_.LockEprom(i))) { ok=motorError(i,"lock_ack_failed"); continue; }
    turnaround(); if(!good(driver_.SetMode(i,mode))) { ok=motorError(i,"mode_ack_failed"); continue; }
    if(mode==stepMode) {
      // Older drivers must not interpret a signed increment as an absolute position.
      turnaround();
      if(driver_.readByte(i,LY_TTLSD_MODE)!=stepMode || driver_.getLastError()!=0)
        ok=motorError(i,"step_mode_not_confirmed");
    }
  }
  return ok;
}
bool LyoD42::speed(double left,double right,uint8_t acceleration) {
  if(left==0 && right==0 && stopSent_) return true;
  u8 ids[]={lyo_d42::wheelIds[0],lyo_d42::wheelIds[1]},a[]={acceleration,acceleration};
  s16 v[]={lyo_d42::speedRegister(left,maxSpeed_),s16(-lyo_d42::speedRegister(right,maxSpeed_))};
  u16 c[]={uint16_t(v[0]?current_:0),uint16_t(v[1]?current_:0)};
  // A driver may interpret velocity 0 as maximum speed. Disable each zero
  // wheel before transmitting targets; only enable wheels with nonzero targets.
  for(int i=0;i<2;++i) if(v[i]==0 && torque_[i]) {
    turnaround(); if(!good(driver_.EnableTorque(lyo_d42::wheelIds[i],0))) return motorError(lyo_d42::wheelIds[i],"disable_ack_failed");
    setTorqueState(i,false);
  }
  const bool active[]={v[0]!=0,v[1]!=0};
  turnaround(); driver_.SyncWriteSpe(ids,2,v,a,c);
  for(int i=0;i<2;++i) if(active[i] && !torque_[i]) {
    turnaround(); if(!good(driver_.EnableTorque(lyo_d42::wheelIds[i],1))) return motorError(lyo_d42::wheelIds[i],"enable_failed");
    setTorqueState(i,true);
  }
  for(int i=0;i<2;++i) if(!active[i]) {
    turnaround();if(!good(driver_.EnableTorque(lyo_d42::wheelIds[i],0))) return motorError(lyo_d42::wheelIds[i],"disable_ack_failed");
    setTorqueState(i,false);
  }
  appliedLeft_=left;appliedRight_=right;
  stopSent_=left==0 && right==0;
  return true;
}
bool LyoD42::disableOutputs() {
  bool ok=true;
  for(int i=0;i<2;++i) {
    turnaround();bool ack=good(driver_.EnableTorque(lyo_d42::wheelIds[i],0));
    turnaround();const int actual=driver_.readByte(lyo_d42::wheelIds[i],LY_TTLSD_TORQUE_ENABLE);
    const bool confirmed=ack && driver_.getLastError()==0 && actual==0;
    if(!confirmed) {ok=false;motorError(lyo_d42::wheelIds[i],"release_not_confirmed");}
    else setTorqueState(i,false);
    // The torque readback establishes zero output even if the optional current register retains a value.
    currentRaw_[i]=0;
    currentValid_[i]=confirmed;
  }
  releasePending_=!ok;releaseAt_=millis();currentReadAt_=releaseAt_;currentSampled_=true;return ok;
}
bool LyoD42::finishStop() {
  ramp_=false;appliedLeft_=appliedRight_=0;
  if(holdEnabled_) return enterHold();
  stop("stopped");return !releasePending_;
}
bool LyoD42::rampStep(uint32_t now) {
  if(!ramp_) return true;
  // Cap catch-up after bus stalls: never make a large instantaneous speed jump.
  double dt=std::min(uint32_t(now-rampAt_),uint32_t(50))/1000.0;
  if(dt<0.01) return true;
  rampAt_=now;
  double dl=left_-appliedLeft_,dr=right_-appliedRight_;
  double peak=std::max(std::abs(dl),std::abs(dr));
  double scale=peak>0?std::min(1.0,rampAcceleration_*dt/peak):1.0;
  double l=appliedLeft_+dl*scale,r=appliedRight_+dr*scale;
  if(scale==1 && left_==0 && right_==0) return finishStop();
  // The ESP32 supplies the ramp; native acceleration=0 avoids a second ramp.
  if(!speed(l,r,0)) {stop("motion_io_failed");return false;}
  if(scale==1) ramp_=false;
  return true;
}
void LyoD42::stop(const char* reason,bool disable) {
  if(webOwner_ && strcmp(reason,"stopped")!=0){WebControl::revoke();webOwner_=0;}
  // Position mode must be cancelled before a zero-speed command can be used.
  if(position_) { if(!setMode(1)) ready_=false; position_=segment_=false; }
  // Disable first even if a previous diagnostic command changed zero semantics.
  for(int index=0;index<2;++index) { const int id=lyo_d42::wheelIds[index];turnaround();driver_.EnableTorque(id,0);setTorqueState(index,false);}
  ramp_=false;
  speed(0,0,50);
  disableOutputs(); // Final write is disable, and readback must confirm it.
  appliedLeft_=appliedRight_=0;left_=right_=remaining_=0;
  if(disable) {
    enabled_=false;
  }
  hold_=false; holdEnabled_=false; state_=reason;
}
// The switch is a parking policy; hold_ describes actual position holding.
bool LyoD42::enterHold() {
  ramp_=false;
  if(hold_) return true; // Repeated zero targets must not recapture the position.
  if(!setMode(0)) { stop("hold_failed"); return false; }
  position_=true;
  if(!readFeedback()) { stop("hold_failed"); return false; }
  u8 ids[]={lyo_d42::wheelIds[0],lyo_d42::wheelIds[1]},a[]={50,50};
  u16 targets[]={u16(pos_[0]),u16(pos_[1])},speeds[]={1,1},currents[]={60,60};
  turnaround(); driver_.SyncWritePosEx(ids,2,targets,speeds,a,currents);
  for(int index=0;index<2;++index) { const int id=lyo_d42::wheelIds[index];
    turnaround();
    if(!good(driver_.EnableTorque(id,1))) { motorError(id,"hold_enable_failed");stop("hold_failed");return false; }
    setTorqueState(index,true);
  }
  appliedLeft_=appliedRight_=0;left_=right_=remaining_=0;
  hold_=true;enabled_=true;segment_=false;stopSent_=false;state_="hill_hold";
  return true;
}
bool LyoD42::leaveHold() {
  if(!hold_) return true;
  if(!setMode(1)) { stop("mode_failed");return false; }
  hold_=false;position_=false;stopSent_=false;
  return true;
}
bool LyoD42::readFeedback() {
  bool ok=true;
  const bool pollCurrent=!currentSampled_ || uint32_t(millis()-currentReadAt_)>=500;
  for(int i=0;i<2;++i) {
    uint8_t data[12]={}; turnaround();
    bool valid=driver_.Read(lyo_d42::wheelIds[i],56,data,sizeof(data))==sizeof(data) && driver_.getLastError()==0;
    valid_[i]=valid;
    if(!valid) { currentValid_[i]=false;ok=motorError(lyo_d42::wheelIds[i],"feedback_read_failed");continue; }
    pos_[i]=data[0]|(data[1]<<8); velocity_[i]=lyo_d42::decodeSpeed(data[2],data[3])*(i==0?1:-1);
    voltage_[i]=data[6]; temperature_[i]=data[7]; fault_[i]=data[9]; moving_[i]=data[10]; feedbackAt_[i]=millis();
    // Treat a disabled output as zero only after a successful torque readback.
    if(pollCurrent) {
      turnaround();
      if(torque_[i]) {
        currentRaw_[i]=driver_.ReadCurrent(lyo_d42::wheelIds[i]);
        currentValid_[i]=driver_.getLastError()==0;
      } else {
        const int actual=driver_.readByte(lyo_d42::wheelIds[i],LY_TTLSD_TORQUE_ENABLE);
        currentRaw_[i]=0;
        currentValid_[i]=driver_.getLastError()==0 && actual==0;
      }
    }
    if(fault_[i]&0xEF) ok=motorError(lyo_d42::wheelIds[i],"driver_fault"); // bit4 is normal automatic current limiting.
  }
  if(pollCurrent) {currentReadAt_=millis();currentSampled_=true;}
  return ok;
}
bool LyoD42::nextSegment() {
  // Each mode 3 write adds steps to the driver's queued motion.
  const int steps=std::min(30000,int(std::llround(remaining_*lyo_d42::stepsPerMeter)));
  if(steps<=0) {
    if(holdEnabled_) { if(!enterHold()) return false;state_="completed"; }
    else stop("completed");
    return true;
  }
  segmentDistance_=steps/lyo_d42::stepsPerMeter;
  // Mode 3 uses bit 15 for reverse and the low 15 bits for the step count.
  // The mirrored right motor has the opposite physical direction.
  const uint16_t stepWords[]={
    uint16_t(steps | (leftSign_<0 ? 0x8000 : 0)),
    uint16_t(steps | (rightSign_>0 ? 0x8000 : 0))
  };
  u8 a[]={acc_,acc_};
  if(positionAcceleration_>0) for(int i=0;i<2;++i)
    a[i]=uint8_t(std::clamp(std::lround(positionAcceleration_*lyo_d42::stepsPerMeter/(100.0*accMultiplier_[i])),1L,254L));
  const u16 speed=u16(lyo_d42::speedRegister(moveSpeed_,maxSpeed_));
  for(int i=0;i<2;++i) {
    segmentStartPos_[i]=pos_[i];
    segmentMoved_[i]=false;
    if(torque_[i]) continue;
    const int id=lyo_d42::wheelIds[i];
    turnaround();
    if(!good(driver_.EnableTorque(id,1))) return motorError(id,"step_enable_failed");
    turnaround();
    if(driver_.readByte(id,LY_TTLSD_TORQUE_ENABLE)!=1 || driver_.getLastError()!=0)
      return motorError(id,"step_enable_not_confirmed");
    setTorqueState(i,true);
  }
  for(int i=0;i<2;++i) {
    const int id=lyo_d42::wheelIds[i];
    // Require a reply per wheel. A lost ACK must stop the move, never replay it.
    turnaround();
    if(!good(driver_.WritePosEx(id,stepWords[i],speed,a[i],current_)))
      return motorError(id,"step_write_failed");
  }
  const double v=speed*lyo_d42::speedUnit;
  const double acceleration=100.0*std::min(int(a[0])*accMultiplier_[0],int(a[1])*accMultiplier_[1]);
  segmentLimit_=uint32_t(1000*(steps/v+v/acceleration+3));
  segmentAt_=millis(); segment_=true; state_="position"; stopSent_=false;
  return true;
}
void LyoD42::applyLightLocked() {
  const bool pulse = int32_t(noticeUntil_.load()-millis()) > 0;
  const auto duty = lyo_d42::lightDuty(pulse ? (light_>0.5 ? 0.0 : 1.0) : light_, minDuty_);
  if (duty != lastDuty_) {
    ledcWrite(21, duty);
    lastDuty_ = duty;
  }
}

void LyoD42::tick() {
  {
    std::lock_guard<std::mutex> lightLock(lightMutex_);
    applyLightLocked();
  }
  // Acquire the physical bus before state, consistently with handle().
  BusGuard bus; std::lock_guard<std::mutex> lock(mutex_);
  const uint32_t now=millis();
  if(urgentStop_.exchange(false)) { webOwner_=0;stop("stopped"); return; }
  if(!enabled_ && !ramp_ && !releasePending_)webOwner_=0; // A completed stop is not a heartbeat fault.
  if(webOwner_ && webOwner_!=WebControl::epoch.load()) {
    webOwner_=0;stop("stopped");return; // Release/revocation is not a heartbeat timeout.
  }
  if(webOwner_ && uint32_t(now-lastHeartbeat_)>=500) {
    // Timeout stops outputs; fresh sequenced targets may resume immediately.
    // Disconnect, explicit stop and faults still invalidate the session.
    webOwner_=0;++WebControl::timeouts;stop("watchdog");return;
  }
  if(debug_) return;
  if(releasePending_) {
    if(uint32_t(now-releaseAt_)>=100) disableOutputs();
    return;
  }
  if(enabled_ && uint32_t(now-lastHeartbeat_)>=timeout_) { stop("watchdog"); return; }
  if(!rampStep(now)) return;
  if(uint32_t(now-lastPoll_)<(enabled_?100:500)) return;
  lastPoll_=now;
  if(!readFeedback()) {
    if(enabled_) stop("feedback_fault");
    return;
  }
  if(position_ && segment_) {
    for(int i=0;i<2;++i) {
      // Short moves can finish between polls. A changed counter also confirms activity.
      if(moving_[i]==1 || velocity_[i]!=0 || pos_[i]!=segmentStartPos_[i]) segmentMoved_[i]=true;
    }
    if(uint32_t(now-segmentAt_)>segmentLimit_) {
      for(int i=0;i<2;++i) if(!segmentMoved_[i]) motorError(lyo_d42::wheelIds[i],"step_motion_unconfirmed");
      stop("position_timeout");
      return;
    }
    if(uint32_t(now-segmentAt_)>=100 && segmentMoved_[0] && segmentMoved_[1] &&
       moving_[0]==0 && moving_[1]==0 && velocity_[0]==0 && velocity_[1]==0) {
      remaining_=std::max(0.0,remaining_-segmentDistance_);
      if(!nextSegment()) stop("position_io_failed");
    }
  }
}
void LyoD42::releaseForDebug() {
  BusGuard bus; std::lock_guard<std::mutex> lock(mutex_);
  if(!debug_) stop("debug");
  debug_=true;ready_=false;
}
bool LyoD42::startMotion(uint32_t received) {
  if(releasePending_ && !disableOutputs()) return false;
  if(!taskRunning_) {motorError_="task_start_failed";return false;}
  debug_=false; ready_=prepareMotors();
  if(!ready_) {stop("enable_failed");return false;}
  if(urgentStop_.load() || uint32_t(millis()-received)>=timeout_) {stop("stopped");motorError_="expired_or_cancelled";return false;}
  position_=false;stopSent_=false;speed(0,0,50);

  enabled_=true;state_="idle";return true;
}
bool LyoD42::idleDisplaySnapshot(float& batteryVoltage) {
  std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);
  if(!lock.owns_lock() || enabled_ || debug_ || releasePending_ || urgentStop_.load()) return false;
  batteryVoltage=-1;
  for(int i=0;i<2;++i) if(valid_[i] && uint32_t(millis()-feedbackAt_[i])<1000 && voltage_[i]>0) {
    batteryVoltage=voltage_[i]*0.1f;break;
  }
  return true;
}
void LyoD42::snapshot(JsonDocument& out) {
  std::lock_guard<std::mutex> lock(mutex_);
  out["T"]=808; out["ok"]=true; out["ready"]=ready_; out["enabled"]=enabled_; out["state"]=state_;
  out["release_pending"]=releasePending_;
  out["hill_hold"]=holdEnabled_; out["holding"]=hold_; out["debug"]=debug_;
  out["motor_error"]=motorError_; out["motor_id"]=errorId_;
  out["left_mps"]=left_; out["right_mps"]=right_; out["remaining_m"]=remaining_;
  {
    std::lock_guard<std::mutex> lightLock(lightMutex_);
    out["led"]=light_; out["min_duty"]=minDuty_;
  }
  out["max_speed"]=maxSpeed_;
  out["can_id"]=canId_.load(); out["timeout_ms"]=timeout_; out["current"]=current_;
  for(int i=0;i<2;++i) {
    auto w=out["wheels"][i].to<JsonObject>();
    w["id"]=lyo_d42::wheelIds[i]; w["valid"]=valid_[i] && uint32_t(millis()-feedbackAt_[i])<1000;
    if(w["valid"].as<bool>()) {
      w["current_valid"]=!debug_ && currentValid_[i] && uint32_t(millis()-currentReadAt_)<1500;
      if(w["current_valid"].as<bool>()) w["current_raw"]=currentRaw_[i];
      w["mps"]=lyo_d42::speedMps(velocity_[i]);
      w["temperature_c"]=temperature_[i]; w["voltage"]=voltage_[i]*0.1; w["status"]=fault_[i];
    }
  }
  if(WiFi.status()==WL_CONNECTED) out["sta_rssi"]=WiFi.RSSI();
  else out["sta_rssi"]=nullptr;
  out["ap_clients"]=WiFi.softAPgetStationNum();
}
bool LyoD42::handle(const JsonDocument& in,JsonDocument& out,uint32_t received) {
  int t=in["T"]|-1;
  if(t<800||t>811) return false;
  if(t==808) { snapshot(out); if(in["rid"].is<uint32_t>()) out["rid"]=in["rid"]; return true; }
  out["T"]=t; out["ok"]=false; if(in["rid"].is<uint32_t>()) out["rid"]=in["rid"];

  auto fail=[&](const char* e){out["error"]=e;return true;};
  const uint32_t web=in["_web"]|0U;
  auto invalidWeb = [&] {
    if(web && web!=WebControl::epoch.load()) {++WebControl::dropped;return fail("expired web session");}
    if(web && !WebControl::fresh(received,millis())) {++WebControl::dropped;return fail("expired web command");}
    return false;
  };
  if(t==807) {
    std::lock_guard<std::mutex> lightLock(lightMutex_);
    if(invalidWeb()) return true;
    if(!number(in,"brightness",0,1)) return fail("brightness must be 0..1");
    light_=in["brightness"].as<double>();
    applyLightLocked();
    out["ok"]=true;
    return true;
  }
  BusGuard bus; std::lock_guard<std::mutex> lock(mutex_);
  if(invalidWeb()) return true;
  // The tolerated clock lead must not underflow watchdog age.
  if(web && int32_t(received-millis())>0)received=millis();
  if(t==800) { WebControl::revoke();webOwner_=0;stop("stopped"); out["ok"]=true; return true; }
  struct Ownership {
    uint32_t& owner;uint32_t web;int t;JsonDocument& out;
    ~Ownership(){if(WebControl::motion(t)&&out["ok"]==true){if(!web&&owner)WebControl::revoke();owner=web;}}
  } ownership{webOwner_,web,t,out};
  if(t==801 && in["enable"].is<bool>() && !in["enable"].as<bool>()) {stop("disabled");out["ok"]=true;return true;}
  if(t==809) {
    if(enabled_) return fail("disable chassis before configuration");
    if((!in["can_id"].isNull()&&!integer(in,"can_id",1,127)) ||
       (!in["max_speed"].isNull()&&!number(in,"max_speed",0.01,lyo_d42::maxSpeed)) ||
       (!in["min_duty"].isNull()&&!number(in,"min_duty",0.01,1)) ||
       (!in["timeout_ms"].isNull()&&!integer(in,"timeout_ms",100,60000)) ||
       (!in["current"].isNull()&&!integer(in,"current",1,1000)))
      return fail("can_id 1..127, max_speed .01.. 0.50, min_duty .01..1, timeout_ms 100..60000, current 1..1000");
    JsonDocument candidate;candidate["T"]=809;
    candidate["can_id"]=in["can_id"]|int(canId_.load());
    candidate["max_speed"]=in["max_speed"]|maxSpeed_;
    candidate["min_duty"]=in["min_duty"]|minDuty_;
    candidate["timeout_ms"]=in["timeout_ms"]|int(timeout_);
    candidate["current"]=in["current"]|int(current_);
    if(!persistSettings_)return fail("settings_storage_unavailable");
    if(!persistSettings_(candidate))return fail("boot_save_failed_settings_unchanged");
    canId_=candidate["can_id"].as<int>();maxSpeed_=candidate["max_speed"];
    timeout_=candidate["timeout_ms"];current_=candidate["current"];
    out["saved"]=true;
    {
      std::lock_guard<std::mutex> lightLock(lightMutex_);
      minDuty_=candidate["min_duty"];
      applyLightLocked();
    }
  } else {
    if(uint32_t(millis()-received)>=timeout_) return fail("expired command");
    if(urgentStop_.load()) return fail("stop pending");
    if(t==801) {
      if(!in["enable"].is<bool>()) return fail("enable must be boolean");
      if(!in["enable"].as<bool>()) { stop("disabled"); out["ok"]=true; return true; }
      if(enabled_) return fail("already enabled; stop before re-enabling");
      if(!startMotion(received)) { out["motor_id"]=errorId_; return fail(motorError_); }
    } else if(t==811) {
      if(!in["hold"].is<bool>()) return fail("hold must be boolean");
      holdEnabled_=in["hold"].as<bool>();
      if(holdEnabled_) {
        // Arming while driving must not interrupt the current target.
        if(!segment_ && !ramp_ && left_==0 && right_==0) {
          if(!enabled_ && !startMotion(received)) return fail(motorError_);
          if(!enterHold()) return fail(motorError_);
        }
      } else if(hold_ || (!segment_ && !ramp_ && left_==0 && right_==0)) stop("stopped");
    } else if(t==810) {
      if(!enabled_) return fail("chassis disabled");
    } else {
      const bool physical=!in["accel_mps2"].isNull();
      if(physical && (!number(in,"accel_mps2",0.01-1e-8,5+1e-7) || !in["acc"].isNull()))
        return fail("accel_mps2 must be .01..5 m/s^2; do not combine with legacy acc");
      if(!in["soft_stop"].isNull() && !in["soft_stop"].is<bool>()) return fail("soft_stop must be boolean");
      if((in["soft_stop"]|false) && !physical) return fail("soft_stop requires accel_mps2");
      uint8_t acceleration=15;
      if(!in["acc"].isNull()) { if(!integer(in,"acc",1,254)) return fail("acc must be 1..254"); acceleration=in["acc"]; }
      if(t>=802&&t<=804) {
        double l=0,r=0;
        if(t==802||t==803) {
          if(!number(in,"left",-1000,1000)||!number(in,"right",-1000,1000)) return fail("finite left and right required");
          l=in["left"];r=in["right"]; if(t==802) {l=lyo_d42::rpmToMps(l);r=lyo_d42::rpmToMps(r);}
        } else {
          if(!number(in,"v",-10,10)||!number(in,"w",-100,100)) return fail("v (m/s) and w (rad/s) required");
          l=in["v"].as<double>()-in["w"].as<double>()*lyo_d42::track/2;
          r=in["v"].as<double>()+in["w"].as<double>()*lyo_d42::track/2;
        }
        if(position_ && !hold_) return fail("stop and re-enable before switching out of position motion");
        const bool zero=l==0 && r==0;
        const bool smooth=physical && (in["soft_stop"]|true);
        if(zero && (!smooth || (appliedLeft_==0 && appliedRight_==0))) {
          if(holdEnabled_ && !enabled_ && !startMotion(received)) return fail(motorError_);
          if(!finishStop()) return fail(motorError_);
          lastHeartbeat_=received;out["ok"]=true;return true;
        }
        if(!leaveHold()) return fail(motorError_);
        if(!enabled_ && !startMotion(received)) {out["motor_id"]=errorId_;return fail(motorError_);}
        lyo_d42::limit(l,r,maxSpeed_);left_=l;right_=r;
        if(physical) {
          if(!ramp_) rampAt_=millis();
          rampAcceleration_=std::clamp(in["accel_mps2"].as<double>(),0.01,5.0);ramp_=true;
          state_=zero?"decelerating":"velocity";
        } else {
          ramp_=false;
          if(!speed(l,r,acceleration)){stop("motion_io_failed");return fail(motorError_);}
          state_="velocity";
        }
        out["left_mps"]=lyo_d42::speedMps(lyo_d42::speedRegister(l,maxSpeed_));out["right_mps"]=lyo_d42::speedMps(lyo_d42::speedRegister(r,maxSpeed_));
      } else if(t==805||t==806) {
        if(!hold_ && (ramp_||position_||std::abs(velocity_[0])+std::abs(velocity_[1])>0||left_!=0||right_!=0)) return fail("position move requires stationary wheels");
        const char* key=t==805?"distance":"degrees";
        if(!number(in,key,t==805?-100:-36000,t==805?100:36000)||!number(in,"speed",0.005,maxSpeed_)) return fail("distance/degrees and speed .005..max_speed required");
        if(!enabled_ && !startMotion(received)) return fail(motorError_);
        hold_=false;
        double distance=in[key]; if(t==806) distance=lyo_d42::turnWheelDistance(distance);
        remaining_=std::abs(distance); rightSign_=distance>=0?1:-1;leftSign_=t==805?rightSign_:-rightSign_;
        positionAcceleration_=physical?in["accel_mps2"].as<double>():0;
        moveSpeed_=in["speed"];acc_=acceleration;
        position_=true;
        if(!setMode(stepMode)) { stop("mode_failed"); return fail("mode change failed"); }
        if(!readFeedback()) { stop("feedback_fault"); return fail(motorError_); }
        if(!nextSegment()) { stop("position_io_failed"); return fail("position start failed"); }
        out["completed"]=!segment_;
      }
    }
    lastHeartbeat_=received;
  }
  out["ok"]=true; return true;
}
