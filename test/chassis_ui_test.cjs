// Run without a browser: exercise actual UI handlers against a mocked transport.
const vm=require('node:vm'),fs=require('node:fs'),assert=require('node:assert/strict');
const html=fs.readFileSync('web/index.html','utf8'),nodes={},listeners={},posts=[],sent=[],intervals=[],timers=[];
for(const script of html.matchAll(/<script>([\s\S]*?)<\/script>/g)){
  new vm.Script(script[1],{filename:'web/index.html'});
}
for(const m of html.matchAll(/id="([^"]+)"/g))nodes[m[1]]={style:{},value:'',hidden:false,checked:false,elements:new Proxy({},{get:(o,k)=>o[k]??=( {value:'',max:''} )})};
nodes.driveSpeed.value='0.05';nodes.driveAcc.value='0.42';nodes.driveLight.value='0';nodes.driveLight.step='20';nodes.driveLight.max='100';
const telemetry={state:'disabled',wheels:[{id:42,valid:true,mps:0,voltage:20,temperature_c:36},{id:41,valid:true,mps:0,voltage:20,temperature_c:37}],tilt:{valid:true,roll:0,pitch:0},max_speed:0.50,timeout_ms:3000,min_duty:.1,can_id:1,current:200,ap_clients:1,channel:6,sta_rssi:-50};
let clock=1000,liveSession=1,armCount=0,armDelay=100,telemetryFails=false;
const ws={readyState:1,bufferedAmount:0,send(text){const c=JSON.parse(text);if(c.control==='arm'){armCount++;const serverNow=clock+60;queueMicrotask(()=>{clock+=armDelay;context.received({control:'armed',session:liveSession,now:serverNow,nonce:c.nonce});});}else if(c.control==='release')posts.push({T:800});else posts.push(c);}};
const context={Date:{now:()=>clock},performance:{now:()=>clock},WebSocket:{OPEN:1},socket:ws,t:value=>({"横滚 / 俯仰":"Roll / Pitch","左 / 右轮速":"L / R","已停用":"Disabled"}[value]||value),console,AbortSignal,Blob,document:{hidden:false,hasFocus:()=>true,getElementById:id=>{assert(nodes[id],id);return nodes[id]},addEventListener:(k,f)=>listeners[k]=f},window:{addEventListener:(k,f)=>listeners[k]=f},navigator:{sendBeacon:()=>{}},setInterval:(f,ms)=>{if(ms===50)intervals.unshift(f);else intervals.push(f);},setTimeout:(f,ms)=>{timers.push({f,ms});return timers.length;},clearTimeout:()=>{},received:()=>{},send:async c=>sent.push(c),fetch:async(url,o)=>{if(url==='/api/chassis'&&telemetryFails)throw Error('timeout');if(o?.body)posts.push(JSON.parse(o.body));return {ok:true,json:async()=>telemetry}}};
vm.runInNewContext(fs.readFileSync('web/lyo_d42.js','utf8'),context);
const flush=()=>new Promise(r=>setImmediate(()=>{clock+=100;r();}));
(async()=>{await flush();assert(!nodes.driveStop);assert(nodes.driveTemperature.textContent.includes('ID42: 36'));assert(nodes.driveTemperature.textContent.includes('ID41: 37'));assert.equal(nodes.driveAttitude.textContent,'Roll / Pitch: 0.0° / 0.0°');assert.equal(nodes.driveSpeed.max,0.50);
assert.match(html,/id="driveAcc"[^>]*min="0.01" max="1"/);
assert.match(html,/name="acc"[^>]*min="0.01" max="1"/);
assert.match(html,/name="max_speed"[^>]*max="0.50"/);
assert.match(html,/id="driveLight"[^>]*step="20"/);
const event={code:'KeyW',target:{tagName:'BODY'},preventDefault(){}};const prepared=armCount;listeners.keydown(event);assert.equal(posts.at(-1).T,804);assert.equal(armCount,prepared);assert(posts.at(-1).stamp<=clock,'network handshake must not create a future timestamp');await flush();assert.equal(posts.at(-1).T,804);assert.equal(posts.at(-1).accel_mps2,.42);assert.equal(posts.at(-1).soft_stop,false);assert.equal(posts.at(-1).v,.05);
listeners.keyup(event);assert.equal(posts.at(-1).v,0);
const beforeQuickPress=armCount;listeners.keydown(event);assert.equal(posts.at(-1).v,.05);assert.equal(armCount,beforeQuickPress);
listeners.keyup(event);await flush();assert.equal(posts.at(-1).v,0);
for(const [back,side,wSign] of [
  ['KeyS','KeyA',-1],['KeyS','KeyD',1],['ArrowDown','ArrowLeft',-1],['ArrowDown','ArrowRight',1],
]){
  const reverse={...event,code:back},turn={...event,code:side};
  listeners.keydown(reverse);listeners.keydown(turn);await flush();await intervals[0]();
  assert(posts.at(-1).v<0);assert.equal(Math.sign(posts.at(-1).w),wSign);
  listeners.keyup(turn);listeners.keyup(reverse);await flush();
}
const space={...event,code:'Space'};
const beforeBrake=posts.length;
listeners.keydown(event);
listeners.keydown(space);
const brake=posts.at(-1);
assert.equal(brake.T,804);assert.equal(brake.v,0);assert.equal(brake.w,0);
assert.equal(brake.accel_mps2,1.5);assert.equal(brake.soft_stop,true);
listeners.keydown({...event,repeat:true});listeners.keydown({...event,code:'KeyA'});
await flush();await intervals[0]();assert.equal(posts.at(-1).accel_mps2,1.5);
listeners.keyup(space);listeners.keydown({...event,repeat:true});await flush();await intervals[0]();
assert(!posts.slice(beforeBrake+1).some(c=>c.T===800||c.v||c.w),'braking must keep the session and clear held input');
listeners.keyup(event);listeners.keydown(event);
assert.equal(posts.at(-1).v,.05);assert.equal(posts.at(-1).accel_mps2,.42);assert.equal(posts.at(-1).session,brake.session);
listeners.keyup(event);await flush();
// A mobile drag follows the finger's displacement even when it starts below center.
const pad=nodes.drivePad;
pad.getBoundingClientRect=()=>({left:24,top:170,width:210,height:210});
pad.setPointerCapture=()=>{};
const touch=(clientX,clientY,pointerId=1)=>({clientX,clientY,pointerId,pointerType:'touch',preventDefault(){}});
pad.onpointerdown(touch(129,310));
assert.equal(posts.at(-1).v,0,'touching below center must start neutral');
assert.equal(posts.at(-1).w,0);
const afterTouch=posts.length;
pad.onpointermove(touch(129,280,2));await intervals[0]();
assert.equal(posts.length,afterTouch,'a second finger must not drive the joystick');
for(const [direction,clientX,clientY,vSign,wSign] of [
  ['forward',129,280,1,0],
  ['forward left',111,280,1,1],
  ['forward right',147,280,1,-1],
  ['spin right',159,310,0,-1],
  ['reverse right',147,335,-1,1],
  ['reverse',129,335,-1,0],
  ['reverse left',111,335,-1,-1],
  ['spin left',99,310,0,1],
  ['neutral',129,310,0,0],
  ['forward after neutral',129,280,1,0],
]){
  pad.onpointermove(touch(clientX,clientY));await flush();await intervals[0]();
  assert.equal(Math.sign(posts.at(-1).v)||0,vSign,`${direction} linear speed`);
  assert.equal(Math.sign(posts.at(-1).w)||0,wSign,`${direction} angular speed`);
}
pad.onpointerup(touch(129,280,2));
assert(posts.at(-1).v>0,'lifting a second finger must not end the drag');
pad.onpointercancel(touch(129,280));
assert.equal(posts.at(-1).v,0);assert.equal(posts.at(-1).w,0);
assert.equal(nodes.driveKnob.style.transform,'');
// Clicking the fixed desktop center must also allow dragging in the same gesture.
const mouse=(clientX,clientY)=>({...touch(clientX,clientY),pointerType:'mouse'});
pad.onpointerdown(mouse(129,275));pad.onpointermove(mouse(129,240));await flush();await intervals[0]();
assert(posts.at(-1).v>0);assert.equal(posts.at(-1).w,0);
pad.onpointerup(mouse(129,240));assert.equal(posts.at(-1).v,0);
liveSession=2;clock+=1000;listeners.focus();await flush();listeners.keydown(event);await flush();assert.equal(posts.at(-1).session,2);assert.equal(posts.at(-1).v,.05);listeners.keyup(event);await flush();
await nodes.driveHold.onchange({target:{checked:true}});await intervals[0]();assert.equal(posts.at(-1).T,804);assert.equal(posts.at(-1).v,0);clock+=100;listeners.keydown(event);await flush();assert.equal(posts.at(-1).v,.05);listeners.keyup(event);await flush();assert.equal(posts.at(-1).v,0);listeners.blur();await flush();assert.equal(posts.at(-1).T,800);
listeners.focus();await flush();nodes.driveSoftStop.checked=true;listeners.keydown(event);await flush();listeners.keyup(event);await flush();assert.equal(posts.at(-1).soft_stop,true);const count=posts.length;clock+=100;await intervals[0]();assert(posts.length>count);assert.equal(posts.at(-1).v,0);
// A stale command and a failed telemetry request must not discard held input.
listeners.keydown(event);await flush();const releases=posts.filter(p=>p.T===800).length;
context.received({control:'rejected',session:2,reason:'stale'});
telemetryFails=true;await timers.filter(t=>t.ms===1000).at(-1).f();clock+=150;await intervals[0]();
assert.equal(posts.at(-1).v,.05);assert.equal(posts.filter(p=>p.T===800).length,releases);
telemetryFails=false;listeners.keyup(event);await flush();
nodes.driveLight.value='0';nodes.driveLight.oninput();await flush();assert.equal(posts.at(-1).brightness,0);
const lightKey={...event,code:'KeyF'};
listeners.keydown(lightKey);assert.equal(posts.at(-1).brightness,1);assert.equal(nodes.driveLightText.textContent,'100%');
const lightCount=posts.length;
listeners.keydown({...lightKey,repeat:true});listeners.keydown({...lightKey,ctrlKey:true});assert.equal(posts.length,lightCount);
nodes.driveLight.value='60';nodes.driveLight.oninput();timers.filter(t=>t.ms===100).at(-1).f();assert.equal(posts.at(-1).brightness,.6);
listeners.keydown(lightKey);assert.equal(posts.at(-1).brightness,0);assert.equal(nodes.driveLightText.textContent,'0%');
listeners.keydown(lightKey);assert.equal(posts.at(-1).brightness,1);assert.equal(nodes.driveLightText.textContent,'100%');
await nodes.heartbeatForm.onsubmit({preventDefault(){},target:{elements:{timeout_ms:{value:'5000'}}}});assert.equal(sent.at(-1).T,809);assert.equal(sent.at(-1).timeout_ms,5000);
// A delayed arm reply on a new connection must not leave every later target stale.
listeners.keydown(event);listeners.controldisconnect();liveSession=3;armDelay=340;
listeners.controlconnect();await flush();const reconnectCount=posts.length;
listeners.keydown({...event,repeat:true});await intervals[0]();assert.equal(posts.length,reconnectCount);
listeners.keyup(event);listeners.keydown(event);
assert.equal(posts.at(-1).session,3);assert(clock-posts.at(-1).stamp>=200);
const beforeSyncSeq=posts.at(-1).seq;
context.received({control:'rejected',session:3,reason:'stale'});
listeners.controlclock({detail:{serverNow:clock-5,receivedAt:clock}});
await flush();await intervals[0]();
assert.equal(posts.at(-1).v,.05);assert.equal(posts.at(-1).session,3);
assert(posts.at(-1).seq>beforeSyncSeq&&clock-posts.at(-1).stamp<200);
listeners.keyup(event);
assert(!html.includes('id="imuYaw"'));assert(html.includes('id="imuZero"'));console.log('PASS chassis UI: temperatures, tilt, speed limit, immediate driving, acceleration, hill hold heartbeat, blur stop, timeout settings, gravity-only IMU');})().catch(e=>{console.error(e);process.exitCode=1});
