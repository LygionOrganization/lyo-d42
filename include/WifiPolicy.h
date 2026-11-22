#pragma once
#include <cstdint>
#include <cmath>
// Approximate received energy plus a small per-BSS contention cost.
struct WifiChannelScores {
  double score[3]={};
  static constexpr int channels[3]={1,6,11};
  void add(int channel,int rssi) {
    for(int i=0;i<3;++i) {
      int delta=std::abs(channel-channels[i]);
      if(delta<5) score[i]+=(1.0+100.0*std::pow(10.0,(rssi+40)/20.0))*(5-delta)/5.0;
    }
  }
  int best() const {int n=0;for(int i=1;i<3;++i)if(score[i]<score[n])n=i;return channels[n];}
  bool busy() const {return score[0]>300&&score[1]>300&&score[2]>300;}
};

namespace WifiStartup {
inline bool staExpired(uint32_t elapsed){return elapsed>=8000;}
inline bool scanFinished(bool running,uint32_t elapsed){return !running||elapsed>=15000;}
// Only startup phases may advance. Ready/failed/off states never start scans.
inline int transition(int phase,bool connected,bool scanRunning,uint32_t elapsed) {
  if(phase==1)return connected?3:staExpired(elapsed)?2:1;
  if(phase==2)return scanFinished(scanRunning,elapsed)?3:2;
  return phase;
}
}
