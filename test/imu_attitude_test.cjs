const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync('web/imu-view.js','utf8');
const context={};vm.runInNewContext(source.split('const imuPose=')[0]+';this.Pose=ImuAttitude',context);
const close=(a,b)=>assert(Math.abs(a-b)<1e-9,`${a} != ${b}`);
const pose=new context.Pose();
// Intrinsic Z +90 then rotated-X +180 gives C=Rz(90)Rx(180).
const C=context.Pose.fromPreviousAxes;
let p=C([1,0,0]);close(p[0],0);close(p[1],1);close(p[2],0);
p=C([0,1,0]);close(p[0],1);close(p[1],0);close(p[2],0);
p=C([0,0,1]);close(p[0],0);close(p[1],0);close(p[2],-1);
// New X cross new Y equals new Z: determinant +1, not a reflection.
const x=C([1,0,0]),y=C([0,1,0]),z=C([0,0,1]);
[x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]].forEach((v,i)=>close(v,z[i]));
for(let i=0;i<100000;i++)assert(pose.update({accel_g:[0,-1,0],gyro_dps:[20,-40,300],sample_count:i}));
assert.equal(pose.angles().length,2);pose.angles().forEach(a=>close(a,0));
p=pose.rotate([0,0,1]);close(p[0],0);close(p[1],0);close(p[2],1);
assert(pose.update({accel_g:[0,-Math.sqrt(.75),0.5],sample_count:0xffffff}));close(pose.angles()[1],Math.PI/6);
assert(pose.update({accel_g:[0,-1,0],sample_count:0}));
assert(!pose.update({accel_g:[0,-1,0],sample_count:0}));
assert(!pose.update({accel_g:[0,0,0],sample_count:1}));
assert(!pose.update({accel_g:[NaN,1,0],sample_count:1}));
assert(!pose.update({accel_g:[0,-1,0],sample_count:-1}));
assert(!pose.update({accel_g:[0,-1,0],sample_count:0x1000000}));
pose.angles().forEach(a=>close(a,0));
let sample=1;
for(const rd of [-150,-45,0,45,150])for(const pd of [-60,0,60]){
 const r=rd*Math.PI/180,pitch=pd*Math.PI/180;
 const sensor=[-Math.sin(r)*Math.cos(pitch),-Math.cos(r)*Math.cos(pitch),Math.sin(pitch)];
 assert(pose.update({accel_g:sensor,sample_count:sample++}));
 close(pose.angles()[0],r);close(pose.angles()[1],pitch);
 const down=pose.rotate(context.Pose.sensorToRobot(sensor));
 close(down[0],0);close(down[1],0);close(down[2],-1);
}
const radians=Math.PI/180;
assert(pose.update({accel_g:[Math.sin(3*radians),Math.cos(3*radians)*Math.cos(179*radians),-Math.cos(3*radians)*Math.sin(179*radians)],sample_count:sample++}));
assert(Math.abs(pose.angles()[0]/radians+3)<.01);assert(Math.abs(pose.angles()[1]/radians+1)<.01);
assert(!source.includes('this.q'));assert(!source.includes('yawZero'));
console.log('PASS robot mounting: intrinsic ordered rotations, right-handed axes, combined roll/pitch signs, level 179/3 regression, no drift over 100k samples and counter boundaries');
