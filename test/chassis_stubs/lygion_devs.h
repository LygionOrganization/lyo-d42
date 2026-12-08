#pragma once
#include "Arduino.h"
#include <cstring>
#include <cassert>
inline constexpr int LY_TTLSD_TORQUE_ENABLE=40;
inline constexpr int LY_TTLSD_MODE=33;
namespace fake {
inline u16 lastStepWord[2]={0,0};
inline int stepWrites[2]={0,0},stepUnsupportedId=0,lostStepAckId=0;
inline int pos[2]={32767,32767},speed[2]={0,0},status[2]={16,16},moving[2]={0,0},targets[2]={0,0};
inline int phase=0,multiplier=1,failId=0,writes=0,mode[2]={1,1},torque[2]={0,0};
inline int ioDelay=0,holdCurrent=0,currentReads=0,failTorqueReadId=0;
inline bool reenableOnTarget=false,ignoreDisable=false,currentUnsupported=false;
}
class TTLSDClass {
 int index(int id){assert(id==41||id==42);return id==42?0:1;}
 int error=0;
 int result(int id){assert(id==41||id==42);testClock+=fake::ioDelay;error=id==fake::failId?1:0;return error?0:1;}
 public:
 int writeByte(int id,int reg,int value){if(!result(id))return 0;if(reg==18)fake::phase=value;return 1;}
 HardwareSerial* pSerial=nullptr;int IOTimeOut=0;
 int getLastError(){return error;}
 int EnableTorque(int id,int value){if(!result(id))return 0;if(value || !fake::ignoreDisable)fake::torque[index(id)]=value;return 1;}
 int LockEprom(int id){return result(id);}
 int SetMode(int id,int value){
   if(!result(id))return 0;
   const int i=index(id);
   fake::mode[i]=value;
   fake::speed[i]=fake::moving[i]=0;
   return 1;
 }
 int readByte(int id,int reg){if(!result(id))return -1;if(reg==LY_TTLSD_MODE)return id==fake::stepUnsupportedId?1:fake::mode[index(id)];if(reg==LY_TTLSD_TORQUE_ENABLE){if(id==fake::failTorqueReadId){error=1;return -1;}return fake::torque[index(id)];}return reg==18?fake::phase:fake::multiplier;}
 int ReadCurrent(int id){++fake::currentReads;if(fake::currentUnsupported){error=1;return -1;}if(!result(id))return -1;return fake::torque[index(id)]?(id==42?123:-45):150;}
 int Read(int id,int,unsigned char* data,int n){if(!result(id))return 0;std::memset(data,0,n);int i=index(id);data[0]=fake::pos[i]&255;data[1]=fake::pos[i]>>8;int s=fake::speed[i];if(s<0)s=(-s)|0x8000;data[2]=s&255;data[3]=s>>8;data[6]=200;data[7]=36+i;data[9]=fake::status[i];data[10]=fake::moving[i];return n;}
 void SyncWriteSpe(u8* ids,u8,s16* speeds,u8*,u16*){assert(ids[0]==42&&ids[1]==41);++fake::writes;if(fake::reenableOnTarget)fake::torque[0]=fake::torque[1]=1;fake::speed[0]=speeds[0];fake::speed[1]=speeds[1];}
 int WritePosEx(int id,u16 delta,u16 speed,u8 acc,u16 current){
   if(!result(id))return 0;
   const int i=index(id);
   assert(fake::mode[i]==3 && speed>0 && acc>0);
   assert(fake::torque[0]==1 && fake::torque[1]==1);
   ++fake::stepWrites[i];
   fake::lastStepWord[i]=delta;
   const int magnitude=delta & 0x7fff;
   fake::targets[i]+=(delta & 0x8000)?-magnitude:magnitude;
   fake::holdCurrent=current;
   fake::moving[i]=1;
   return id==fake::lostStepAckId?0:1;
 }
 void SyncWritePosEx(u8* ids,u8,u16* pos,u16*,u8*,u16* current){assert(ids[0]==42&&ids[1]==41);fake::holdCurrent=current[0];++fake::writes;for(int i=0;i<2;++i){fake::targets[i]=pos[i];fake::moving[i]=1;}}
};
