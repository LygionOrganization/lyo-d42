#pragma once
#include <atomic>
#include <cstdint>
namespace WebControl {
inline std::atomic<uint32_t> epoch{1}, dropped{0}, timeouts{0}, maxQueueMs{0};
inline void revoke(){++epoch;}
inline bool motion(int t){return t==801||(t>=802&&t<=806)||t==810||t==811;}
inline bool fresh(uint32_t stamp,uint32_t now){return int32_t(now-stamp)>=-50 && int32_t(now-stamp)<200;}
// Only AsyncTCP callbacks mutate ownership. An open observer is not a controller.
struct Owner {
 uint32_t id=0, token=0, last=0;
 void expire(uint32_t now){
   if(id && (token!=epoch.load() || uint32_t(now-last)>=1000)){
     if(token==epoch.load())revoke();
     id=0;
   }
 }
 bool claim(uint32_t client,uint32_t now){
   expire(now);
   if(id && id!=client)return false;
   if(!id){revoke();id=client;token=epoch.load();}
   last=now;return true;
 }
 void release(uint32_t client){if(id==client){if(token==epoch.load())revoke();id=0;}}
};
struct Sequence {
 uint32_t token=0,last=0;
 bool accept(uint32_t session,uint32_t seq,uint32_t stamp,uint32_t now){
   if(!session||session!=epoch.load()||!fresh(stamp,now))return false;
   if(token!=session){token=session;last=0;}
   if(seq<=last)return false;last=seq;return true;
 }
};
}
