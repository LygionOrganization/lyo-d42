const {chromium}=require('playwright');
const assert=require('node:assert/strict');
(async()=>{
 const b=await chromium.launch({headless:true,...(process.env.CHROME_PATH?{executablePath:process.env.CHROME_PATH}:{})});
 const p=await b.newPage();const errors=[];p.on('pageerror',e=>errors.push(e.message));
 await p.goto('http://127.0.0.1:8765/#imu');
 await p.evaluate(()=>{
   logs.length=0;receivedResults.clear();
   const result={rid:900,T:400,ok:true,sta_state:'connecting'};
   active={id:900,finish:()=>{active=null}};received(result);received(result);received(result);
   if(logs.length!==1)throw Error('duplicate result logged');
   received({rid:899,T:400,ok:true});if(logs.length!==1)throw Error('unrelated cached result logged');
   active={id:901,finish:()=>{active=null}};received(result);if(active.id!==901)throw Error('old result completed new request');active=null;
 });
 const math=await p.evaluate(()=>{const f=new ImuAttitude();for(let i=0;i<1200;i++)f.update({tilt:{valid:true,roll:0,pitch:0},gyro_dps:[0,0,90],sample_count:i});return {angles:f.angles().map(x=>x*180/Math.PI),z:f.rotate([0,0,1])}});
 assert.equal(math.angles.length,2);assert(Math.abs(math.angles[0])<.01);assert(Math.abs(math.angles[1])<.01);assert(Math.abs(math.z[2]-1)<.01);
 assert.equal(await p.locator('#imuYaw').count(),0);assert.equal(await p.locator('#imuZero').innerText(),'Calibrate level');
 const axes=await p.evaluate(()=>{
   imuPose.update({tilt:{valid:true,roll:0,pitch:0},sample_count:123456});
   const canvas=$('imuCanvas'),ctx=canvas.getContext('2d'),labels={},original=ctx.fillText;
   ctx.fillText=function(label,x,y){labels[label]=[x,y];return original.apply(this,arguments)};
   try{drawImu()}finally{ctx.fillText=original}
   return {labels,width:canvas.clientWidth,angles:imuPose.angles()};
 });
 assert(axes.labels.X[0]<axes.width/2,'X display arrow must point toward negative model X');
 assert(axes.labels.Y[0]>axes.width/2);assert(axes.labels.Z[1]<160);
 assert(axes.angles.every(a=>Math.abs(a)<1e-9),'label reversal must not change inclination');
 assert.deepEqual(await p.evaluate(()=>({name:lyoD42Model.name,creator:lyoD42Model.creator,faces:lyoD42Model.faces.length})),{name:'Lyo-D42',creator:'Lygion',faces:392});
 const gaps=await p.evaluate(()=>{
  const pose=new ImuAttitude(),project=imuProjector(pose,$('imuCanvas').clientWidth,320),origin=project([0,0,.6]);
  return [[-1.6,0,.6],[0,1.6,.6],[0,0,1.4]].map(v=>{const end=project(v),label=imuAxisLabelPosition(origin,end,$('imuCanvas').clientWidth,320);return Math.hypot(label[0]-end[0],label[1]-end[1])});
 });
 assert(gaps.every(g=>g>=18),'axis labels need a clear gap beyond the arrow tips');
 await p.evaluate(()=>{const canvas=document.createElement('canvas');canvas.id='modelPreview';canvas.width=800;canvas.height=600;canvas.style='position:fixed;inset:0;z-index:99999;width:800px;height:600px';document.body.append(canvas);const ctx=canvas.getContext('2d'),bg=ctx.createLinearGradient(0,0,0,600);bg.addColorStop(0,'#eef3fa');bg.addColorStop(1,'#ffffff');ctx.fillStyle=bg;ctx.fillRect(0,0,800,600);const pose=new ImuAttitude();drawProductModel(ctx,imuProjector(pose,800,600),pose)});
 await p.locator('#modelPreview').screenshot({path:'.pio/imu-model-preview.png'});await p.locator('#modelPreview').evaluate(e=>e.remove());
 await p.evaluate(()=>{
   window.requests=0;window.savedLevel=false;window.calibrations=[];
   window.mockImuSample=()=>{requests++;return {ok:true,accel_g:[0,-Math.sqrt(.75),0.5],sample_count:requests*6,tilt:{valid:true,roll:0,pitch:savedLevel?0:30}}};
   send=async command=>{
     if(command.T!==741)return mockImuSample();
     calibrations.push(command);
     if(window.imuMissing)throw Error('imu_not_present');
     savedLevel=true;return {...mockImuSample(),saved:true,roll_deg:0,pitch_deg:30};
   };
 });
 await p.route('**/api/imu',async r=>{
   const data=await p.evaluate(()=>window.imuMissing?{ok:false,error:'imu_not_present'}:mockImuSample());
   await r.fulfill({json:data});
 });
 await p.locator('#imuLive').click();await p.waitForTimeout(500);
 assert(Math.abs(parseFloat(await p.locator('#imuPitch').innerText())-30)<1);
 await p.locator('#imuZero').click();
 await p.waitForFunction(()=>document.getElementById('imuPitch').textContent==='0.0°');
 assert.deepEqual(await p.evaluate(()=>calibrations),[{T:741,save:true,reliable:true}]);
 assert.equal(await p.locator('#imuLive').getAttribute('aria-pressed'),'true');
 await p.screenshot({path:'.pio/imu-3d-desktop.png',fullPage:true});
 await p.locator('#imuLive').click();const n=await p.evaluate(()=>requests);await p.waitForTimeout(150);assert.equal(await p.evaluate(()=>requests),n);
 await p.locator('#imuLive').click();await p.locator('[data-page="overview"]').click();const k=await p.evaluate(()=>requests);await p.waitForTimeout(150);assert.equal(await p.evaluate(()=>requests),k);
 await p.locator('[data-page="imu"]').click();await p.locator('#languageToggle').click();await p.setViewportSize({width:390,height:844});await p.screenshot({path:'.pio/imu-3d-mobile.png',fullPage:true});
 assert.equal(await p.locator('#imuZero').innerText(),'校准回零');
 assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
 await p.evaluate(()=>{window.imuMissing=true});await p.locator('#imuLive').click();await p.waitForTimeout(100);assert.equal(await p.locator('#imuLive').getAttribute('aria-pressed'),'false');
 await p.locator('#imuZero').click();assert.equal(await p.locator('#imuStatus').innerText(),'板载惯性传感器未连接');
 assert.deepEqual(errors,[]);await b.close();console.log('PASS: no heading integration, intrinsic Z +90 / rotated-X +180 mounting, tilt, live/pause/navigation, mobile, missing sensor, no JS errors');
})().catch(e=>{console.error(e);process.exit(1)});
