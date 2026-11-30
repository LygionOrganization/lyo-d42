// Product mesh and axis-label layout are owned by imu-view.js.
// ESP-NOW uses its own read-only polling endpoint in espnow.js.
// Lyo-D42 UI. Tilt telemetry shares the intrinsic Z +90 / rotated-X +180 mounting correction with the IMU view; its X label reversal is display-only. Control commands never wait behind the generic JSON console result.
(()=>{
 const el=id=>document.getElementById(id),keys=new Set();
 let controlError='',owned=false,position=false,stopping=false,braking=false,spaceHeld=false,x=0,y=0,pointer=null,generation=0,configured=false;
 const visible=()=>!document.hidden&&!el('chassis').hidden&&document.hasFocus();
 const error=e=>{controlError=e.message;renderLabels();};
 let latest=null,offline=false;
 const states={decelerating:'减速停车中',starting:'启动中',disabled:'已停用',idle:'待机',velocity:'行驶中',position:'定距运动中',completed:'已完成',stopped:'已停车',hill_hold:'驻坡保持中',watchdog:'心跳超时',feedback_fault:'电机反馈故障',position_timeout:'定距运动超时',initialization_failed:'初始化失败',enable_failed:'使能失败',mode_failed:'模式切换失败',motion_io_failed:'运动通信失败',position_io_failed:'定距启动失败',hold_failed:'驻坡失败',task_start_failed:'控制任务启动失败',debug:'调试模式'};
 function renderLabels(){
   if(offline){el('driveState').textContent=t('状态数据过期');el('driveAttitude').textContent=t('姿态：数据过期');return;}
   if(!latest)return;const s=latest;
   el('driveState').textContent=s.motor_error?'ID'+s.motor_id+': '+s.motor_error:(controlError?t(controlError):t(states[s.state]||s.state));
   el('driveWheels').textContent=t('左 / 右轮速')+': '+(s.wheels||[]).map(w=>w.valid?Number(w.mps).toFixed(3)+' m/s':'—').join(' / ');
   el('driveCurrent').textContent=t('电流原始值')+': '+(s.wheels||[]).map(w=>'ID'+w.id+' '+(w.valid&&w.current_valid&&Number.isFinite(w.current_raw)?w.current_raw:'—')).join(' / ');
   el('driveAttitude').textContent=s.tilt?.valid?t('横滚 / 俯仰')+': '+[s.tilt.roll,s.tilt.pitch].map(v=>Number(v).toFixed(1)+'°').join(' / '):t('姿态：无有效反馈');
 }
 window.addEventListener('languagechange',renderLabels);
 let session=0,seq=0,serverTime=0,localTime=0,clockSynced=false,armPending=null,nonce=0,lastWire='',lastSend=0;
 const isMotion=c=>c.T===801||(c.T>=802&&c.T<=806)||c.T===810||c.T===811;
 function arm(){
   if(session)return Promise.resolve();
   if(armPending)return armPending.promise;
   if(socket?.readyState!==WebSocket.OPEN)return Promise.reject(Error(t('离线')));
   const id=++nonce;let resolve,reject;
   const promise=new Promise((a,b)=>{resolve=a;reject=b;});
   armPending={promise,resolve,reject,id};socket.send(JSON.stringify({control:'arm',nonce:id}));
   setTimeout(()=>{if(armPending?.id===id){armPending.reject(Error(t('离线')));armPending=null;}},500);
   return promise;
 }
 async function post(command){
   if(isMotion(command)){
     if(!session||socket?.readyState!==WebSocket.OPEN||socket.bufferedAmount>512)throw Error(t('离线'));
     socket.send(JSON.stringify({...command,session,seq:++seq,stamp:(serverTime+performance.now()-localTime)>>>0}));return;
   }
   const r=await fetch('/api/cmd',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(command),signal:AbortSignal.timeout(700)});
   if(!r.ok)throw Error('HTTP '+r.status);
 }
 window.prepareWebMotion=async command=>{if(!isMotion(command))return command;await arm();return {...command,session,seq:++seq,stamp:(serverTime+performance.now()-localTime)>>>0};};
 // Prepare while idle/focused; driving itself never waits for a round trip.
 function warmControl(){if(visible()&&!owned&&!session&&!armPending)arm().then(()=>{controlError='';renderLabels();}).catch(error);}
 function beginDrive(fresh=false){
   if(!session){owned=false;resetAxes();if(!controlError)error(Error(t('控制连接准备中，请稍后操作')));warmControl();return;}
   if(fresh){braking=false;lastWire='';lastSend=0;}
   driveUpdate();
 }
 window.addEventListener('controlconnect',warmControl);
 window.addEventListener('controlclock',e=>{
   serverTime=e.detail.serverNow;localTime=e.detail.receivedAt;clockSynced=true;
 });
 window.addEventListener('focus',()=>{if(!owned){session=0;warmControl();}});
 document.addEventListener('visibilitychange',()=>{if(!document.hidden)warmControl();});
 window.addEventListener('hashchange',warmControl);
 setInterval(warmControl,1000);
 window.addEventListener('controldisconnect',()=>{clockSynced=false;stop();});
 function resetAxes(){keys.clear();x=y=0;pointer=null;el('driveKnob').style.transform='';}
 function stop(emergency=false){
   if(session&&socket?.readyState===WebSocket.OPEN&&socket.bufferedAmount<1024)socket.send(JSON.stringify({control:'release',session}));
   if(emergency)post({T:800}).then(warmControl).catch(error);
   session=0;seq=0;lastWire='';lastSend=0;
   if(armPending){armPending.reject(Error(t('离线')));armPending=null;}
   hillHold=false;el('driveHold').checked=false;++generation;owned=false;position=false;stopping=false;braking=false;spaceHeld=false;resetAxes();
 }
 function brake(){
   if(position||!session){stop(true);return;}
   resetAxes();braking=true;owned=true;lastWire='';
   driveUpdate();
 }
 let hillHold=false;
 el('driveHold').onchange=async e=>{const requested=e.target.checked;try{await arm();await post({T:811,hold:requested});hillHold=requested;owned=owned||hillHold;}catch(err){e.target.checked=hillHold;error(err);}};
 el('driveSpeed').oninput=()=>{el('driveSpeedText').textContent=el('driveSpeed').value+' m/s';};
 el('driveAcc').oninput=()=>{el('driveAccText').textContent=el('driveAcc').value+' m/s²';};
 el('heartbeatForm').onsubmit=async e=>{e.preventDefault();try{await send({T:809,timeout_ms:Number(e.target.elements.timeout_ms.value),reliable:true},el('heartbeatResult'));configured=false;}catch(err){el('heartbeatResult').textContent=err.message;}};
 const light=el('driveLight');
 let lightTimer,lightInitialized=false;
 function renderLight(){el('driveLightText').textContent=light.value+'%';}
 function updateLight(immediate=false){
   const percent=Number(light.value);
   lightInitialized=true;
   renderLight();clearTimeout(lightTimer);
   const sendLight=()=>post({T:807,brightness:percent/100,reliable:true}).catch(error);
   if(immediate||percent===0)sendLight();else lightTimer=setTimeout(sendLight,100);
 }
 light.oninput=()=>updateLight();
 const pad=el('drivePad');
 pad.onselectstart=pad.oncontextmenu=e=>e.preventDefault();
 function point(e){
   const r=pad.getBoundingClientRect();
   if(!r.width||!r.height)return;
   const originX=pointer.origin?.x??r.left+r.width/2;
   const originY=pointer.origin?.y??r.top+r.height/2;
   // Browser Y increases downward. Chassis forward increases upward.
   const across=(e.clientX-originX)/(r.width/2);
   const forward=(originY-e.clientY)/(r.height/2);
   const magnitude=Math.max(1,Math.hypot(across,forward));
   x=across/magnitude;y=forward/magnitude;
   const travel=Math.min(r.width,r.height)*65/240;
   el('driveKnob').style.transform=`translate(${x*travel}px,${-y*travel}px)`;
 }
 pad.onpointerdown=e=>{
   if(spaceHeld||position||pointer!==null)return;
   e.preventDefault();
   // Touch starts neutral wherever the finger lands. Mouse uses the pad center.
   pointer={id:e.pointerId,origin:e.pointerType==='touch'?{x:e.clientX,y:e.clientY}:null};
   pad.setPointerCapture(pointer.id);
   owned=true;controlError='';point(e);beginDrive(true);
 };
 pad.onpointermove=e=>{if(e.pointerId===pointer?.id)point(e);};
 pad.onpointerup=pad.onpointercancel=pad.onlostpointercapture=e=>{
   if(e.pointerId!==pointer?.id)return;
   resetAxes();if(owned&&!position)driveUpdate();
 };
 function editing(e){return /INPUT|TEXTAREA|SELECT/.test(e.target.tagName)||e.target.isContentEditable;}
 document.addEventListener('keydown',e=>{
   if(!visible())return;
   const inField=editing(e);
   if(e.code==='Space'){
     if(inField&&!owned&&!spaceHeld)return;
     e.preventDefault();
     if(!e.repeat&&!spaceHeld){brake();spaceHeld=true;}
     return;
   }
   if(e.code==='KeyF'){
     if(e.ctrlKey||e.metaKey||e.altKey||(inField&&!['range','checkbox'].includes(e.target.type)))return;
     e.preventDefault();
     if(!e.repeat){light.value=Number(light.value)>0?'0':light.max;updateLight(true);}
     return;
   }
   if(inField||!['KeyW','KeyA','KeyS','KeyD','ArrowUp','ArrowDown','ArrowLeft','ArrowRight'].includes(e.code))return;
   e.preventDefault();
   if(spaceHeld||position||e.repeat)return;
   owned=true;controlError='';
   const fresh=keys.size===0&&pointer===null;
   keys.add(e.code);beginDrive(fresh);
 });
 document.addEventListener('keyup',e=>{
   if(e.code==='Space')spaceHeld=false;
   if(keys.delete(e.code))driveUpdate();
 });
 window.addEventListener('blur',()=>{if(owned||session||armPending)stop();});
 document.addEventListener('visibilitychange',()=>{if(document.hidden&&(owned||session||armPending))stop();});
 window.addEventListener('hashchange',()=>{if(el('chassis').hidden&&(owned||session||armPending))stop();});
 window.addEventListener('pagehide',()=>stop());
 async function driveUpdate(){
   if(!owned||!session)return;if(!visible()){stop();return;}
   const forward=pointer===null?Number(keys.has('KeyW')||keys.has('ArrowUp'))-Number(keys.has('KeyS')||keys.has('ArrowDown')):y;
   const steer=pointer===null?Number(keys.has('KeyA')||keys.has('ArrowLeft'))-Number(keys.has('KeyD')||keys.has('ArrowRight')):-x;
   // When reversing, yaw the nose opposite the requested rearward curve.
   const turn=forward<0?-steer:steer;
   const speed=Number(el('driveSpeed').value);
   const zero=forward===0&&turn===0;
   const softStop=braking||el('driveSoftStop').checked;
   stopping=!position&&zero&&softStop;
   const idle=!position&&!hillHold&&zero&&!stopping;
   if(idle)owned=pointer!==null;
   const cmd=position?{T:810}:{T:804,v:forward*speed,w:turn*speed*2/0.159,accel_mps2:braking?1.5:Number(el('driveAcc').value),soft_stop:softStop};
   const wire=JSON.stringify(cmd),now=performance.now();
   // First input and release are immediate. Continuous changes coalesce at 20 Hz.
   if(lastWire && !zero && now-lastSend<(wire===lastWire?100:50))return;
   if(wire===lastWire&&(idle||now-lastSend<100))return;
   lastWire=wire;lastSend=now;
   try{await post(cmd);}catch(e){error(e);stop(braking);}
 }
 setInterval(driveUpdate,50);
 el('driveMove').onsubmit=async e=>{
   e.preventDefault();if(spaceHeld)return;resetAxes();braking=false;owned=true;position=true;
   const f=new FormData(e.target),T=Number(f.get('mode')),value=Number(f.get('value'));
   try{await arm();await post({T,[T===805?'distance':'degrees']:value,speed:Number(f.get('speed')),accel_mps2:Number(f.get('acc')),reliable:true});}catch(e){stop();error(e);}
 };
 el('canSend').onsubmit=async e=>{e.preventDefault();const f=new FormData(e.target),id=parseInt(f.get('id'),16),ext=false,text=f.get('bytes').trim(),tokens=text?text.split(/\s+/):[];
   try{if(tokens.length>8||tokens.some(t=>!/^([0-9a-f]{2})$/i.test(t))||!Number.isInteger(id)||id<0||id>0x7ff)throw Error(t('CAN ID 必须为 000–7FF，数据为 0–8 个十六进制字节'));await send({T:501,id,ext,data:tokens.map(t=>parseInt(t,16)),reliable:true},el('canResult'));}catch(e){el('canResult').textContent=e.message;}};
 el('chassisConfig').onsubmit=async e=>{e.preventDefault();const cmd={T:809,reliable:true};for(const[k,v]of new FormData(e.target))cmd[k]=Number(v);try{await send(cmd,el('canResult'));configured=false;}catch(e){el('canResult').textContent=e.message;}};
 const originalReceived=received,canLines=[];
 received=function(value){
   if(value.control==='armed'&&armPending&&value.nonce===armPending.id){
     session=value.session;seq=value.seq||0;
     if(!clockSynced){serverTime=value.now;localTime=performance.now();}
     const pending=armPending;armPending=null;pending.resolve();return;
   }
   if(value.control==='busy'&&armPending&&value.nonce===armPending.id){const pending=armPending;armPending=null;pending.reject(Error(t('另一页面正在控制，请先停止该页面的操作')));return;}
   if(value.control==='rejected'){
     if(value.session!==undefined&&value.session!==session)return;
     // Drop an aged target without replaying it or discarding current live input.
     if(value.reason==='stale'||value.reason==='queue')return;
     stop();error(Error(t('控制已中断，请重新操作')));warmControl();return;
   }
   if(value.T===501&&value.direction==='rx'){canLines.push(`${value.ext?'EXT':'STD'} ${Number(value.id).toString(16)} ${(value.data||[]).map(v=>v.toString(16).padStart(2,'0')).join(' ')}`);if(canLines.length>100)canLines.shift();el('canLog').textContent=canLines.join('\n');}originalReceived(value);};
 async function poll(){
   try{if(!document.hidden){const r=await fetch('/api/chassis',{cache:'no-store',signal:AbortSignal.timeout(1000)});if(!r.ok)throw Error('Telemetry HTTP '+r.status);const s=await r.json();
     latest=s;offline=false;renderLabels();el('driveStatus').textContent=JSON.stringify(s,null,2);
     const w=s.wheels?.[0];el('driveVoltage').textContent=w?.valid?w.voltage.toFixed(1)+' V':'—';el('driveRssi').textContent='STA '+(Number.isFinite(s.sta_rssi)&&s.sta_rssi<0?s.sta_rssi+' dBm':'—')+' / AP '+(Number.isFinite(s.ap_client_rssi)&&s.ap_client_rssi<0?s.ap_client_rssi+' dBm':'—');el('driveClients').textContent=s.ap_clients+' · CH '+s.channel;
     hillHold=!!s.hill_hold;el('driveHold').checked=hillHold;if(stopping&&!s.enabled){owned=pointer!==null;stopping=false;braking=false;}if(position&&s.state==='completed'){owned=hillHold;position=false;resetAxes();}
     if(!lightInitialized&&Number.isFinite(s.led)){
       light.value=s.led>0?Math.max(Number(light.step),s.led*100):0;
       lightInitialized=true;renderLight();
     }
     el('driveSpeed').max=Math.floor(s.max_speed*2000)/2000;el('driveSpeed').oninput();el('driveMove').elements.speed.max=s.max_speed;
     if(!configured){for(const key of ['can_id','timeout_ms','max_speed','min_duty','current'])el('chassisConfig').elements[key].value=s[key];el('heartbeatForm').elements.timeout_ms.value=s.timeout_ms;configured=true;}
     el('driveTemperature').textContent=(s.wheels||[]).map(w=>'ID'+w.id+': '+(w.valid&&Number.isFinite(w.temperature_c)?w.temperature_c+' °C':'—')).join(' / ');


   }}catch(e){offline=true;renderLabels();el('driveVoltage').textContent='—';}finally{setTimeout(poll,1000);}
 }
 warmControl();
 poll();
})();
