const {chromium}=require('playwright');const assert=require('node:assert/strict');
(async()=>{const browser=await chromium.launch({headless:true,executablePath:process.env.CHROME_PATH});const page=await browser.newPage({viewport:{width:1440,height:1000}});const errors=[],commands=[];let enabled=false,hold=false,last={};page.on('pageerror',e=>errors.push(e.message));
let deviceSocket,session=1,bootAt=performance.now(),rebootArmed=false,rejectedAfterRestart=0;
const uptime=()=>Math.floor(performance.now()-bootAt);
await page.route('**/api/chassis',route=>route.fulfill({json:{T:808,ok:true,ready:true,enabled,hill_hold:hold,state:enabled?'idle':'disabled',led:0,max_speed:.45,min_duty:.1,timeout_ms:3000,current:200,can_id:1,sta_rssi:-54,ap_clients:1,wheels:[{valid:true,voltage:20.1,mps:0},{valid:true,voltage:20.1,mps:0}]}}));
await page.route('**/api/result',route=>route.fulfill({json:last}));
await page.route('**/api/cmd',route=>{const c=route.request().postDataJSON();commands.push(c);if(c.T===801)enabled=c.enable;if(c.T===804)enabled=c.v!==0||c.w!==0;if(c.T===800){enabled=false;hold=false;}if(c.T===811){hold=c.hold;enabled=hold;}if(c.rid)last={...c,ok:true};return route.fulfill({status:202,json:{accepted:true}});});
await page.routeWebSocket('**/ws',ws=>{deviceSocket=ws;const sessionAtOpen=session;ws.onMessage(text=>{
 const c=JSON.parse(text);
 if(c.control==='ping'){
   const reply=JSON.stringify({control:'pong',nonce:c.nonce,now:uptime()});
   if(sessionAtOpen===2&&c.nonce===1)setTimeout(()=>ws.send(reply),275);else ws.send(reply);
   return;
 }
 if(c.control==='arm'){
   const reply=JSON.stringify({control:'armed',session:sessionAtOpen,now:uptime(),nonce:c.nonce});
   if(sessionAtOpen===2)setTimeout(()=>{ws.send(reply);rebootArmed=true;},275);else ws.send(reply);
   return;
 }
 if(c.control==='release'){commands.push({T:800});enabled=false;hold=false;return;}
 if(sessionAtOpen===2&&c.T===804){
   const age=uptime()-c.stamp;
   if(c.session!==sessionAtOpen||age>=200||age< -50){
     ++rejectedAfterRestart;ws.send(JSON.stringify({control:'rejected',session:c.session,reason:'stale'}));return;
   }
 }
 commands.push(c);if(c.T===804)enabled=c.v!==0||c.w!==0;if(c.T===811){hold=c.hold;enabled=hold;}
 if(c.rid){last={...c,ok:true};ws.send(JSON.stringify(last));}
});});
await page.goto('http://127.0.0.1:8765');await page.waitForTimeout(500);assert(await page.locator('#chassis').isVisible());assert.equal(await page.locator('#driveVoltage').textContent(),'20.1 V');
assert.equal(await page.locator('#chassisConfig input[name=max_speed]').getAttribute('max'),'0.50');
await page.locator('#driveAcc').fill('0.42');await page.evaluate(()=>document.activeElement.blur());
await page.waitForTimeout(400);await page.keyboard.down('w');await page.waitForTimeout(250);await page.keyboard.up('w');assert(commands.some(c=>c.T===804&&c.v>0));await page.waitForTimeout(200);assert(commands.some(c=>c.T===804&&c.v===0));
await page.keyboard.down('w');await page.waitForTimeout(100);
const beforeBrake=commands.length;
await page.keyboard.press('Space');await page.waitForTimeout(150);
const afterSpace=commands.slice(beforeBrake);
const brakeIndex=afterSpace.findIndex(c=>c.T===804&&c.v===0&&c.w===0&&c.accel_mps2===1.5&&c.soft_stop);
assert(brakeIndex>=0,'Space must send a 1.5 m/s² brake command');
const brake=afterSpace[brakeIndex];
assert(!afterSpace.some(c=>c.T===800),'manual braking must keep the control session');
assert(!afterSpace.slice(brakeIndex).some(c=>c.v||c.w),'holding W through a brake must not restart motion');
await page.keyboard.up('w');
const beforeResume=commands.length;
await page.keyboard.down('w');await page.waitForTimeout(100);await page.keyboard.up('w');
assert(commands.slice(beforeResume).some(c=>c.T===804&&c.v>0&&c.accel_mps2===.42&&c.session===brake.session));
// Optional sensor HTTP failure must not revoke otherwise healthy driving.
await page.route('**/api/imu',route=>route.fulfill({status:503,body:'IMU unavailable'}));
await page.waitForTimeout(400);
const optionalStops=commands.filter(c=>c.T===800).length;
await page.keyboard.down('w');await page.waitForTimeout(700);await page.keyboard.up('w');
assert(commands.some(c=>c.T===804&&c.v>0),'missing IMU must allow motion');
assert.equal(commands.filter(c=>c.T===800).length,optionalStops);
assert((await page.locator('#driveAttitude').textContent()).includes('unavailable'));
assert.equal(await page.locator('#driveStop').count(),0);await page.keyboard.press('Space');await page.waitForTimeout(150);
await page.locator('#driveLight').fill('60');await page.locator('#driveLight').dispatchEvent('input');await page.waitForTimeout(200);assert(commands.some(c=>c.T===807&&c.brightness===.6&&c.reliable));
for(const percent of [0,100]){
  const before=commands.length;
  await page.keyboard.press('f');await page.waitForTimeout(100);
  assert.equal(await page.locator('#driveLight').inputValue(),String(percent));
  assert(commands.slice(before).some(c=>c.T===807&&c.brightness===percent/100&&c.reliable));
}
await page.waitForTimeout(400);
const pad=await page.locator('#drivePad').boundingBox();await page.mouse.move(pad.x+pad.width/2,pad.y+pad.height/2);await page.mouse.down();await page.mouse.move(pad.x+pad.width/2,pad.y+20);await page.waitForTimeout(200);await page.mouse.up();
await page.evaluate(()=>document.activeElement.blur());await page.keyboard.down('w');await page.waitForTimeout(150);const stopsBefore=commands.filter(c=>c.T===800).length;await page.locator('[data-page="can"]').click();await page.waitForTimeout(200);assert(commands.filter(c=>c.T===800).length>stopsBefore,'navigation must disable');
await page.keyboard.up('w');await page.locator('[data-page="chassis"]').click();await page.waitForTimeout(400);await page.evaluate(()=>document.activeElement.blur());await page.keyboard.down('w');await page.waitForTimeout(150);await page.evaluate(()=>window.dispatchEvent(new Event('blur')));await page.waitForTimeout(150);assert(!enabled,'blur must disable');
await page.keyboard.up('w');await page.locator('#driveHold').check();await page.waitForTimeout(400);
assert(hold&&commands.some(c=>c.T===811&&c.hold),'hill hold switch');
await page.locator('#driveHold').uncheck();await page.waitForTimeout(400);assert(!hold);
await page.screenshot({path:'.pio/lyo_d42-desktop.png',fullPage:true});
await page.locator('[data-page="can"]').click();await page.locator('#canSend button').click();await page.waitForTimeout(350);assert(commands.some(c=>c.T===501&&c.id===0x123));
assert(commands.some(c=>c.T===501&&c.ext===false));
assert.equal(await page.locator('#canSend select[name=ext] option').count(),1);
const canCount=commands.filter(c=>c.T===501).length;
await page.locator('#canSend input[name=id]').fill('800');
await page.locator('#canSend button').click();await page.waitForTimeout(100);
assert.equal(commands.filter(c=>c.T===501).length,canCount);
await page.locator('#canSend input[name=id]').fill('7ff');
await page.locator('#canSend button').click();await page.waitForTimeout(150);
assert(commands.some(c=>c.T===501&&c.id===0x7ff&&c.ext===false));
await page.setViewportSize({width:390,height:844});for(const id of ['chassis','can','json','devices','settings']){await page.locator(`[data-page="${id}"]`).click();assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),id+' horizontal overflow');}
await page.locator('[data-page="chassis"]').click();await page.screenshot({path:'.pio/lyo_d42-mobile.png',fullPage:true});
// Exercise a real touch drag upward that stays entirely below the pad center.
await page.setViewportSize({width:280,height:844});
const touchPad=page.locator('#drivePad');await touchPad.scrollIntoViewIfNeeded();
const bounds=await touchPad.boundingBox();
assert(bounds.width<240&&Math.abs(bounds.width-bounds.height)<1,'narrow joystick must remain circular');
const cdp=await page.context().newCDPSession(page);
await cdp.send('Emulation.setTouchEmulationEnabled',{enabled:true});
const touchX=Math.round(bounds.x+bounds.width/2),touchY=Math.round(bounds.y+bounds.height*.85);
const start=commands.length;
await cdp.send('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[{x:touchX,y:touchY}]});
await page.waitForTimeout(150);
assert(commands.slice(start).some(c=>c.T===804&&c.v===0&&c.w===0),'touch down is neutral');
assert(!commands.slice(start).some(c=>c.T===804&&(c.v||c.w)),'touch down must not move');
await cdp.send('Input.dispatchTouchEvent',{type:'touchMove',touchPoints:[{x:touchX,y:touchY-30}]});
await page.waitForTimeout(150);
assert(commands.at(-1).T===804&&commands.at(-1).v>0&&commands.at(-1).w===0,'upward touch drag drives straight forward');
await cdp.send('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
await page.waitForTimeout(150);
assert(commands.at(-1).T===804&&commands.at(-1).v===0&&commands.at(-1).w===0,'lifting the finger stops');

const knob=touchPad.locator('#driveKnob');
assert.equal(await knob.textContent(),'','the joystick mark must not be selectable text');
for(const type of ['selectstart','contextmenu']){
  assert.equal(await knob.evaluate((element,type)=>element.dispatchEvent(new Event(type,{bubbles:true,cancelable:true})),type),false);
  assert.equal(await page.locator('#chassis h1').evaluate((element,type)=>element.dispatchEvent(new Event(type,{bubbles:true,cancelable:true})),type),true);
}
const centerY=Math.round(bounds.y+bounds.height/2);
await cdp.send('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[{x:touchX,y:centerY}]});
await page.waitForTimeout(800);
assert(await page.evaluate(()=>window.getSelection().isCollapsed),'holding the knob must not select text');
await cdp.send('Input.dispatchTouchEvent',{type:'touchMove',touchPoints:[{x:touchX,y:centerY-30}]});
await page.waitForTimeout(150);
assert(commands.at(-1).T===804&&commands.at(-1).v>0&&commands.at(-1).w===0,'the joystick still drives after a long press');
await cdp.send('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
await page.waitForTimeout(150);
assert(commands.at(-1).T===804&&commands.at(-1).v===0&&commands.at(-1).w===0,'lifting after a long press stops');

// Reboot while a key is held. The first arm reply and pong are too old for motion timestamps.
await page.evaluate(()=>document.activeElement.blur());
await page.keyboard.down('w');await page.waitForTimeout(120);
assert(commands.at(-1).T===804&&commands.at(-1).v>0);
session=2;bootAt=performance.now();enabled=false;hold=false;
await deviceSocket.close({code:1001});
await page.waitForFunction(()=>document.getElementById('connectionText').textContent==='Reconnecting');
await page.waitForFunction(()=>document.getElementById('connectionText').textContent==='Device connected');
for(let attempt=0;!rebootArmed&&attempt<25;attempt++)await page.waitForTimeout(20);
assert(rebootArmed,'reconnected page should request a new session');
await page.keyboard.down('w');await page.waitForTimeout(80);
assert(!commands.some(c=>c.session===2&&c.v>0),'reconnect must not replay a held key');
await page.keyboard.up('w');await page.keyboard.down('w');
await page.waitForTimeout(1600);
assert(rejectedAfterRestart>0,'the delayed handshake must reproduce stale motion');
const recovered=commands.filter(c=>c.session===2&&c.T===804&&c.v>0);
assert(recovered.length>=5,'a fresh pong must restore continuous motion without reloading');
const afterRecovery=rejectedAfterRestart;
await page.waitForTimeout(1050);assert.equal(rejectedAfterRestart,afterRecovery,'later clock checks must not interrupt motion');
await page.keyboard.up('w');await page.waitForTimeout(150);
assert(commands.at(-1).session===2&&commands.at(-1).v===0&&commands.at(-1).w===0);
assert.deepEqual(errors,[]);await browser.close();console.log('PASS Lyo-D42 controls, mobile joystick and continuous driving after simulated reboot');})().catch(e=>{console.error(e);process.exit(1)});
