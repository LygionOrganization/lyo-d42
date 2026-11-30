#pragma once
#include <cmath>

// Additional intrinsic mounting rotation: Z +90, then the rotated X +180.
// C = Rz(90) Rx(180): new axes are (old Y, old X, -old Z).
// No gyro integration or unobservable rotation about gravity is estimated.
namespace imu_tilt {
struct Vector { double x,y,z; };
struct Angles { bool valid=false; double roll=0, pitch=0; };
struct Level { double roll=0, pitch=0; };
inline Vector fromPreviousAxes(Vector a) { return {a.y,a.x,-a.z}; }
inline Vector sensorToRobot(double ax,double ay,double az) {
  // Keep the previous sensor installation mapping, then apply C^T (= C).
  return fromPreviousAxes({ax,az,-ay});
}
inline Angles fromAcceleration(double ax,double ay,double az,Level reference={}) {
  if(!std::isfinite(ax)||!std::isfinite(ay)||!std::isfinite(az)||std::hypot(ax,std::hypot(ay,az))<0.05)return {};
  constexpr double degrees=57.29577951308232;
  auto a=sensorToRobot(ax,ay,az);
  if(reference.roll!=0 || reference.pitch!=0) {
    // Rotate measured gravity into the saved level frame before extracting angles.
    const double roll=reference.roll/degrees,pitch=reference.pitch/degrees;
    const double cr=std::cos(roll),sr=std::sin(roll),cp=std::cos(pitch),sp=std::sin(pitch);
    const double z=sr*a.y+cr*a.z;
    a={cp*a.x+sp*z,cr*a.y-sr*a.z,-sp*a.x+cp*z};
  }
  double roll=std::atan2(-a.y,-a.z)*degrees;
  if(roll>=180)roll-=360;
  return {true,roll,std::atan2(a.x,std::hypot(a.y,a.z))*degrees};
}
}
