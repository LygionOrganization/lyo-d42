#include <cassert>
#include <cmath>
#include <iostream>
#include "BusDevices.h"
#include "ImuTilt.h"
#include "UsbOutput.h"

int main() {
  const std::string payload(256, 'x');
  auto started = millis();
  assert(usbOutput.write(reinterpret_cast<const uint8_t*>(payload.data()), payload.size()) == 64);
  assert(millis() - started == 10); // Host not reading: bounded wait, no oversized core write.
  nativeCdc().space = 64; nativeCdc().drain = true; nativeCdc().output.clear();
  assert(usbOutput.write(reinterpret_cast<const uint8_t*>(payload.data()), payload.size()) == 256);
  assert(nativeCdc().output == "\n" + payload); // Recover line framing after dropping a tail.
  // A long status reply makes steady progress across 64-byte CDC packets.
  auto& cdc = nativeCdc();
  cdc.drain = false; cdc.refillPeriod = 2; cdc.lastRefill = millis();
  cdc.space = 64; cdc.output.clear();
  const std::string status(760, 's');
  started = millis();
  assert(usbOutput.write(reinterpret_cast<const uint8_t*>(status.data()), status.size()) == status.size());
  assert(cdc.output == status && millis()-started > 10 && millis()-started < 80);
  nativeCdc().connected = false; started = millis();
  assert(usbOutput.write(uint8_t('x')) == 0 && millis() == started);
  BusDevices bus;
  JsonDocument input, output;
  auto run=[&](const char* json){
    input.clear();output.clear();assert(!deserializeJson(input,json));
    assert(bus.handle(input,output));return output["ok"].as<bool>();
  };
  assert(!bus.imu.begin(Wire));
  assert(Wire.transactions==2 && Wire.writes==0);
  assert(!run("{\"T\":740,\"rid\":42}"));
  assert(output["rid"]==42 && output["error"]=="imu_not_present");
  assert(!run(R"({"T":741})") && output["error"]=="imu_not_present");
  Wire.attached=true; assert(bus.imu.begin(Wire));
  assert(run("{\"T\":740}"));
  assert(output["accel_g"][0].as<float>()==1.0f);
  assert(output["gyro_dps"][0].as<float>()==4.0f);
  assert(output["temperature_c"].as<float>()==25.0f);
  assert(output["accel_g"][1].as<float>()==-2.0f);
  assert(output["accel_g"][2].as<float>()==0.5f);
  assert(output["gyro_dps"][1].as<float>()==-10.0f);
  assert(output["gyro_dps"][2].as<float>()==2.0f);
  assert(output["sample_count"]==1);
  assert(output["yaw"].isNull() && output["heading"].isNull() && output["quaternion"].isNull());
  Wire.sampleCount=2; Wire.ax=-4096;
  assert(run("{\"T\":740}")); assert(output["accel_g"][0].as<float>()==-1.0f);
  started=millis(); assert(!run("{\"T\":740}"));
  assert(output["error"]=="imu_data_not_ready" && millis()-started==6);
  Wire.sampleCount=0xFFFFFF; assert(run("{\"T\":740}"));
  Wire.sampleCount=0; assert(run("{\"T\":740}")); // Counter rollover is a fresh sample.
  Wire.ready=false; ++Wire.sampleCount; assert(run("{\"T\":740}")); Wire.ready=true; // No status-bit gate.
  Wire.torn=true; ++Wire.sampleCount; assert(run("{\"T\":740}")); Wire.torn=false;
  assert(run("{\"T\":740}"));
  OptionalQMI8658::Sample unchanged = {1,2,3,4,5,6,7,8};
  assert(!bus.imu.sample(unchanged));
  assert(unchanged.ax==1 && unchanged.sampleCount==8);
  Wire.clock=100000; Wire.slowClockTears=true; ++Wire.sampleCount;
  assert(run("{\"T\":740}")); assert(Wire.clock==400000);
  Wire.tornReads=1; ++Wire.sampleCount;
  assert(run("{\"T\":740}")); // A single update boundary recovers in this request.
  Wire.shortBurst=true; ++Wire.sampleCount;
  assert(!run("{\"T\":740}")); assert(!Wire.locked);
  Wire.shortBurst=false; ++Wire.sampleCount; assert(run("{\"T\":740}"));
  Wire.failRead=true; assert(!run("{\"T\":740}")); Wire.failRead=false;
  Wire.ignoreConfig=true; Wire.registers[8]=0;
  assert(!bus.imu.begin(Wire)); assert(!run("{\"T\":740}"));
  assert(output["error"]=="imu_config_failed");
  Wire.ignoreConfig=false; assert(bus.imu.begin(Wire));
  Wire.failReset=true; assert(!bus.imu.begin(Wire)); assert(bus.imu.error()==std::string("imu_reset_failed"));
  Wire.failReset=false; assert(bus.imu.begin(Wire));
  Wire.failHandshake=true; assert(!bus.imu.begin(Wire));
  assert(std::string(bus.imu.error())=="imu_clock_gating_failed");
  Wire.failHandshake=false; assert(bus.imu.begin(Wire));
  BusDevices sampler;
  sampler.startImuSampling(); sampler.pollImu();
  JsonDocument readCommand, snapshot;
  deserializeJson(readCommand,"{\"T\":740}");
  sampler.handle(readCommand,snapshot);
  assert(snapshot["ok"]==true && snapshot["sample_age_ms"]==0);
  delay(101); snapshot.clear(); sampler.handle(readCommand,snapshot);
  assert(snapshot["ok"]==false && snapshot["error"]=="imu_no_fresh_sample");
  ++Wire.sampleCount; sampler.pollImu();snapshot.clear();sampler.handle(readCommand,snapshot);
  assert(snapshot["ok"]==true && snapshot["sample_count"]==Wire.sampleCount);
  assert(snapshot["sampling_mode"].isNull() && snapshot["samples_acquired"].isNull());
  assert(snapshot["sensor_restarts"].isNull() && snapshot["count_before"].isNull());
  fakeI2cBusy=true;
  snapshot.clear(); sampler.handle(readCommand,snapshot);
  assert(snapshot["ok"]==true); // Read-only snapshot does not wait for the I2C bus.
  assert(sampler.imuPresent());
  sampler.pollImu(); // Busy bus skips this poll rather than waiting indefinitely.
  fakeI2cBusy=false;
  for(unsigned i=0;i<100000;++i){
    ++Wire.sampleCount; sampler.pollImu();
    snapshot.clear(); sampler.handle(readCommand,snapshot);
    assert(snapshot["ok"]==true && snapshot["sample_count"]==Wire.sampleCount);
    delay(9);
  }
  Wire.ax=0;Wire.ay=-4096;Wire.az=0;++Wire.sampleCount;sampler.pollImu();
  snapshot.clear();sampler.chassisTilt(snapshot);
  assert(snapshot["tilt"]["valid"]==true);
  assert(std::abs(snapshot["tilt"]["roll"].as<double>())<0.001);
  assert(std::abs(snapshot["tilt"]["pitch"].as<double>())<0.001);
  assert(snapshot["tilt"]["yaw"].isNull());
  Wire.ax=0;Wire.ay=-3547;Wire.az=2048;++Wire.sampleCount;sampler.pollImu();snapshot.clear();sampler.chassisTilt(snapshot);
  assert(std::abs(snapshot["tilt"]["pitch"].as<double>()-30)<0.1);
  assert(std::abs(snapshot["tilt"]["roll"].as<double>())<0.001);
  auto axis=imu_tilt::fromPreviousAxes({1,2,3});assert(axis.x==2&&axis.y==1&&axis.z==-3);
  auto roll=imu_tilt::fromAcceleration(-0.5,-std::sqrt(.75),0);assert(roll.valid&&std::abs(roll.roll-30)<0.001&&std::abs(roll.pitch)<0.001);
  constexpr double radians=0.017453292519943295;
  auto level=imu_tilt::fromAcceleration(std::sin(3*radians),std::cos(3*radians)*std::cos(179*radians),-std::cos(3*radians)*std::sin(179*radians));
  assert(std::abs(level.roll+3)<0.01&&std::abs(level.pitch+1)<0.01);
  assert(!imu_tilt::fromAcceleration(0,0,0).valid);
  assert(!imu_tilt::fromAcceleration(NAN,0,1).valid);
  const double r=32*radians,p=-27*radians;
  const auto calibrated=imu_tilt::fromAcceleration(-std::sin(r)*std::cos(p),-std::cos(r)*std::cos(p),std::sin(p),{32,-27});
  assert(calibrated.valid && std::abs(calibrated.roll)<1e-9 && std::abs(calibrated.pitch)<1e-9);

  JsonDocument calibration,result;
  auto calibrate=[&](const char* command) {
    calibration.clear();result.clear();assert(!deserializeJson(calibration,command));
    assert(sampler.handle(calibration,result));return result["ok"].as<bool>();
  };
  assert(!calibrate(R"({"T":741})"));
  assert(result["error"]=="boot_save_failed_settings_unchanged");
  snapshot.clear();sampler.chassisTilt(snapshot);
  assert(std::abs(snapshot["tilt"]["pitch"].as<double>()-30)<0.1);
  static JsonDocument savedLevel;
  sampler.setSettingsPersistence([](const JsonDocument& setting){savedLevel=setting;return true;});
  assert(calibrate(R"({"T":741,"rid":32})"));
  assert(result["rid"]==32 && result["saved"]==true && savedLevel["T"]==741 && savedLevel["rid"].isNull());
  assert(std::abs(savedLevel["pitch_deg"].as<double>()-30)<0.1);
  snapshot.clear();sampler.handle(readCommand,snapshot);
  assert(snapshot["accel_g"][2]==0.5 && std::abs(snapshot["tilt"]["pitch"].as<double>())<1e-9);
  snapshot.clear();sampler.chassisTilt(snapshot);
  assert(std::abs(snapshot["tilt"]["pitch"].as<double>())<1e-9);
  assert(!calibrate(R"({"T":741,"roll_deg":0})"));
  assert(!calibrate(R"({"T":741,"roll_deg":0,"pitch_deg":91})"));
  assert(!calibrate(R"({"T":741,"save":1})"));
  BusDevices reopened;
  const auto transactionsBeforeRestore=Wire.transactions;
  assert(reopened.handle(savedLevel,result,true) && result["ok"]==true && Wire.transactions==transactionsBeforeRestore);
  reopened.startImuSampling();reopened.pollImu();snapshot.clear();reopened.chassisTilt(snapshot);
  assert(snapshot["tilt"]["valid"]==true && std::abs(snapshot["tilt"]["pitch"].as<double>())<1e-9);
  Wire.ax=0;Wire.ay=-4096;Wire.az=0;++Wire.sampleCount;sampler.pollImu();
  assert(calibrate(R"({"T":741,"save":false})") && result["saved"]==false);
  assert(std::abs(savedLevel["pitch_deg"].as<double>()-30)<0.1);
  assert(calibrate(R"({"T":741})") && std::abs(savedLevel["pitch_deg"].as<double>())<1e-9);
  delay(101);snapshot.clear();sampler.chassisTilt(snapshot);assert(snapshot["tilt"]["valid"]==false);
  assert(!calibrate(R"({"T":741})") && result["error"]=="imu_no_fresh_sample");
  devices[1].present=true;devices[5].present=true;
  assert(run("{\"T\":700}")); assert(output["ids"].size()==2);
  assert(!run("{\"T\":700,\"first\":20,\"last\":1}"));
  assert(!run("{\"T\":711,\"id\":254,\"ch\":1,\"pwm\":100}"));
  int writes=busWrites;
  assert(!run("{\"T\":711,\"id\":1,\"ch\":3,\"pwm\":100}"));
  assert(!run("{\"T\":711,\"id\":1,\"ch\":1,\"pwm\":1001}"));
  assert(!run("{\"T\":711,\"id\":1,\"ch\":1,\"pwm\":1.5}"));
  assert(busWrites==writes);
  assert(run("{\"T\":711,\"id\":1,\"ch\":2,\"pwm\":1000}"));
  assert(run("{\"T\":713,\"id\":1}"));assert(output["channels"].size()==16);
  assert(!run("{\"T\":720,\"id\":1,\"new_id\":5}"));
  assert(run("{\"T\":720,\"id\":1,\"new_id\":2}"));assert(devices[2].present&&!devices[1].present);
  assert(run("{\"T\":721,\"id\":2,\"mode\":1}"));
  assert(devices[2].mode==1 && output["power_cycle_required"]==false);
  assert(run("{\"T\":721,\"id\":2,\"mode\":0}"));
  assert(devices[2].mode==0 && output["power_cycle_required"]==false);
  assert(!run("{\"T\":721,\"id\":2,\"mode\":2}"));
  assert(!run("{\"T\":721,\"id\":2,\"mode\":2,\"leader_id\":2}"));
  assert(run("{\"T\":721,\"id\":2,\"mode\":2,\"leader_id\":5}"));assert(devices[2].leader==5);
  assert(!run("{\"T\":725,\"id\":2,\"speed\":-32768,\"acc\":10,\"current\":150}"));
  assert(run("{\"T\":725,\"id\":2,\"speed\":-1,\"acc\":10,\"current\":150}"));
  assert(run("{\"T\":732,\"id\":2}"));assert(output["speed"]==-1); // Valid negative speed, not a transport error.
  devices[2].enabled=1; devices[2].status=16;
  writes=busWrites;
  assert(run("{\"T\":723,\"id\":2}"));
  assert(output["device_fault"]==false && output["device_status"]==0 && output["reply_status"]==16);
  assert(output["warning"].isNull());
  devices[2].driverStatus=16;
  assert(run("{\"T\":723,\"id\":2}"));
  assert(output["current_limited"]==true && output["device_fault"]==false && output["warning"].isNull());
  assert(run("{\"T\":725,\"id\":2,\"speed\":0,\"acc\":10,\"current\":150}"));
  assert(output["ok"]==true && output["warning"].isNull());
  writes=busWrites; // Explicit stop command above writes; subsequent reads must not.
  devices[2].speed=-1;
  devices[2].driverStatus=4;
  assert(run("{\"T\":723,\"id\":2}"));
  assert(output["device_fault"]==true && !output["warning"].isNull());
  devices[2].driverStatus=0;
  assert(output["speed"]==-1 && output["pos"]==devices[2].pos);
  assert(devices[2].enabled==1 && busWrites==writes);
  failSpeedRead=true;
  assert(!run("{\"T\":723,\"id\":2}"));
  assert(output["error"]=="speed read communication failed" && output["bus_error"]==1);
  assert(output["pos"].isNull() && output["speed"].isNull());
  failSpeedRead=false;
  devices[2].status=0;
  int reads=speedReads;
  assert(!run("{\"T\":732,\"id\":3}")); assert(speedReads==reads);
  assert(!run("{\"T\":730,\"id\":2,\"pos\":65535}"));
  assert(run("{\"T\":730,\"id\":2,\"pos\":65534}"));assert(devices[2].pos==65534);
  std::cout<<"PASS: optional IMU absent/read/failure, scan, validation, ID, live mode switches, follower, signed feedback\n";
}
