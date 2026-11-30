const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync('web/imu-view.js','utf8');
const context={};vm.runInNewContext(source.split('const imuPose=')[0]+';this.Pose=ImuAttitude',context);
const close=(a,b)=>assert(Math.abs(a-b)<1e-9,`${a} != ${b}`);
const pose=new context.Pose();
const sample=(roll,pitch,sample_count)=>({tilt:{valid:true,roll,pitch},sample_count});
for(let i=0;i<100000;i++)assert(pose.update({...sample(0,0,i),gyro_dps:[20,-40,300]}));
assert.equal(pose.angles().length,2);pose.angles().forEach(a=>close(a,0));
const vertical=pose.rotate([0,0,1]);close(vertical[0],0);close(vertical[1],0);close(vertical[2],1);
assert(pose.update(sample(0,30,0xffffff)));close(pose.angles()[1],Math.PI/6);
assert(pose.update(sample(0,0,0xffffff)),'a calibration can change the tilt of the same sample');
assert(pose.update(sample(0,0,0)));
assert(!pose.update(sample(0,0,0)));
assert(!pose.update({tilt:{valid:false},sample_count:1}));
assert(!pose.update(sample(NaN,0,1)));
assert(!pose.update(sample(0,0,-1)));
assert(!pose.update(sample(0,0,0x1000000)));
pose.angles().forEach(a=>close(a,0));
let count=1;
for(const rd of [-150,-45,0,45,150])for(const pd of [-60,0,60]){
 const r=rd*Math.PI/180,pitch=pd*Math.PI/180;
 const gravity=[Math.sin(pitch),-Math.sin(r)*Math.cos(pitch),-Math.cos(r)*Math.cos(pitch)];
 assert(pose.update(sample(rd,pd,count++)));
 close(pose.angles()[0],r);close(pose.angles()[1],pitch);
 const down=pose.rotate(gravity);
 close(down[0],0);close(down[1],0);close(down[2],-1);
}
assert(!source.includes('this.q'));assert(!source.includes('yawZero'));
console.log('PASS IMU view: calibrated firmware tilt, combined roll/pitch rotation, no drift over 100k samples and counter boundaries');
