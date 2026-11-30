#include <ArduinoJson.h>
#include <cmath>
#include <cassert>
#include <string>
#include <iostream>
#include "Arduino.h"
using String=std::string;
struct Chassis{int node=1;int canId(){return node;}} chassis;
struct Ws{bool availableForWriteAll(){return true;}void textAll(const String&){}} ws;
void msg(const String&){}
String queued;void addJsonCmd2Queue(const char* s){queued=s;}
#include "../src/Can.h"
void receive(uint32_t id,uint8_t op,bool ext=false,int length=8){queued.clear();incoming={};incoming.identifier=id;incoming.extd=ext;incoming.data_length_code=length;incoming.data[0]=42;incoming.data[1]=op;incoming.data[2]=0x9c;incoming.data[3]=0xff;incoming.data[4]=100;incoming.data[6]=15;available=true;receiveCANasJson();}
int main(){
 receive(0x601,0x0D);JsonDocument off;assert(!deserializeJson(off,queued));assert(off["T"]==400&&off["mode"]==0&&off["runtime"]==true);
 JsonDocument ack;ack["ok"]=true;lyo_d42CanResult(off,ack);
 assert(sent.back().identifier==0x581 && sent.back().data[1]==13 && sent.back().data[2]==0);
 receive(0x601,0x84);JsonDocument cmd;assert(!deserializeJson(cmd,queued));assert(cmd["T"]==804&&cmd["reliable"]==true);assert(std::abs(cmd["v"].as<double>()+.1)<1e-6);assert(cmd["_can"]==1);
 receive(0x602,0x04);assert(queued.empty());receive(0x601,0x04,true);assert(queued.empty());receive(0x601,0x04,false,7);assert(queued.empty());receive(0x601,0x7F);assert(queued.empty());
 receive(0x601,0x00);assert(!sent.empty()&&sent.back().identifier==0x581&&sent.back().data[0]==42);
 receive(0x601,0x0C);assert(!deserializeJson(cmd,queued));assert(cmd["T"]==809 && cmd["timeout_ms"]==65436);
 lyo_d42CanResult(cmd,ack);assert(sent.back().identifier==0x581 && sent.back().data[1]==12);
 receive(0x601,0x04);incoming.data[6]=20;incoming.data[7]=0x81;available=true;receiveCANasJson();
 assert(!deserializeJson(cmd,queued));assert(std::abs(cmd["accel_mps2"].as<double>()-.2)<1e-6 && cmd["soft_stop"]==true && cmd["acc"].isNull());
 JsonDocument currents;currents["ok"]=true;cmd["T"]=808;cmd["_can_op"]=8;currents["wheels"][0]["current_raw"]=123;currents["wheels"][0]["current_valid"]=true;
 lyo_d42CanResult(cmd,currents);assert(sent.back().identifier==0x381 && sent.back().data[2]==123 && sent.back().data[6]==1);
 assert(sent.back().data[1]==8);
 chassis.node=127;receive(0x67f,0x88);assert(!deserializeJson(cmd,queued));assert(cmd["_can"]==127);
 lyo_d42CanResult(cmd,currents);assert(sent.back().identifier==0x3ff && sent.back().data[1]==8);
 receive(0x67f,0x8e);JsonDocument imu;assert(!deserializeJson(cmd,queued));
 assert(cmd["T"]==740 && cmd["reliable"]==true && cmd["_can"]==127);
 assert(!deserializeJson(imu,R"({"ok":true,"present":true,"sample_age_ms":7,"address":107,"temperature_c":-2.5,"accel_g":[-0.25,0,1],"gyro_dps":[-3.5,0,2]})"));
 sent.clear();lyo_d42CanResult(cmd,imu);
 auto response = [](size_t index, uint32_t id, std::initializer_list<uint8_t> bytes) {
   assert(sent.at(index).identifier==id && sent.at(index).data_length_code==bytes.size());
   for (size_t i=0; i<bytes.size(); ++i) assert(sent.at(index).data[i]==bytes.begin()[i]);
 };
 assert(sent.size()==4);
 response(0,0x5ff,{42,14,0});
 response(1,0x1ff,{42,14,3,7,0,0x80,0xfd,107});
 response(2,0x2ff,{42,14,0,0xfc,0,0,0,0x10});
 response(3,0x3ff,{42,14,0x20,0xff,0,0,0x80,0});
 assert(!deserializeJson(imu,R"({"ok":false,"present":true,"sample_age_ms":101})"));
 sent.clear();lyo_d42CanResult(cmd,imu);
 response(0,0x5ff,{42,14,0});response(1,0x1ff,{42,14,1,101,0,0,0,0});
 response(2,0x2ff,{42,14,0,0,0,0,0,0});response(3,0x3ff,{42,14,0,0,0,0,0,0});
 chassis.node=1;receive(0x601,8,false,9);assert(queued.empty());
 for(const auto& f:sent)assert(!f.extd && f.identifier<=0x7ff);
 receive(0x601,8);incoming.rtr=1;available=true;queued.clear();receiveCANasJson();assert(queued.empty());
 receive(0x601,8,true);assert(queued.empty());
 uint8_t data[8]={};assert(!sendCANFrame(0x123,true,data,8));assert(!sendCANFrame(0x800,false,data,8));assert(!sendCANFrame(1,false,data,9));
 JsonDocument raw;deserializeJson(raw,"{\"id\":1,\"ext\":false,\"data\":[256]}");assert(!sendJsonAsCAN(raw));
 deserializeJson(raw,"{\"id\":1,\"ext\":false,\"data\":[1,255]}");assert(sendJsonAsCAN(raw));
 raw["ext"]=true;assert(!sendJsonAsCAN(raw));raw["ext"]=2;assert(!sendJsonAsCAN(raw));raw.remove("ext");assert(sendJsonAsCAN(raw));raw["id"]=0x800;assert(!sendJsonAsCAN(raw));
 std::cout<<"PASS production CAN: addressing, reliable bit, signed units, frame lengths, stop receipt, TX validation\n";
}
