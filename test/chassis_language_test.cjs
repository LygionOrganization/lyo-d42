const {chromium}=require('playwright');const assert=require('node:assert/strict');
(async()=>{
const browser=await chromium.launch({headless:true,executablePath:process.env.CHROME_PATH||'C:/Program Files/Google/Chrome/Application/chrome.exe'});
try {
 const page=await browser.newPage(),errors=[],commands=[];
 page.on('pageerror',e=>errors.push(e.message));page.on('request',r=>{if(r.url().endsWith('/api/cmd'))commands.push(r.postData())});
 await page.route('**/api/chassis',route=>route.fulfill({json:{state:'disabled',max_speed:0.45,timeout_ms:3000,current:200,can_id:1,min_duty:.1,sta_rssi:-50,ap_clients:1,channel:6,tilt:{valid:true,roll:0,pitch:0},wheels:[{id:42,valid:true,mps:0,voltage:20,temperature_c:36,current_valid:true,current_raw:123},{id:41,valid:true,mps:0,voltage:20,temperature_c:37,current_valid:true,current_raw:125}]}}));
 await page.routeWebSocket('**/ws',ws=>ws.onMessage(text=>{
  const c=JSON.parse(text);
  if(c.control==='arm')ws.send(JSON.stringify({control:'armed',session:1,now:1000,nonce:c.nonce}));
  if(c.control==='ping')ws.send(JSON.stringify({control:'pong'}));
 }));
 await page.goto('http://127.0.0.1:8765');await page.waitForFunction(()=>document.querySelector('#driveTemperature').textContent.includes('36'));
 const checkWiki=async(en)=>{
  const path='reference/robots/lyo-d42/',locale=en?'en/':'';
  const lygion='https://wiki.lygion.ai/'+locale+path,github='https://lygionorganization.github.io/lygion-wiki/'+locale+path;
  for(const link of await page.locator('[data-product-wiki="primary"]').all()){
   assert.equal(await link.getAttribute('href'),en?github:lygion);
   assert.equal(await link.getAttribute('target'),'_blank');
   assert.match(await link.getAttribute('rel'),/noopener/);
  }
  assert.equal(await page.locator('#productWikiMirror').getAttribute('href'),en?lygion:github);
 };
 await checkWiki(true);
 assert(!/[\u4e00-\u9fff]/.test(await page.locator('#chassis').innerText()));
 assert.equal(await page.locator('#driveState').innerText(),'Disabled');assert.match(await page.locator('#driveCurrent').innerText(),/123/);assert.equal(await page.locator('#driveSoftStop').count(),1);
 await page.locator('#driveAcc').fill('0.42');await page.locator('#driveMove input[name=value]').fill('1.5');
 const before=commands.length;
 await page.locator('#languageToggle').click();
 assert.equal(await page.locator('html').getAttribute('lang'),'zh-CN');
 await checkWiki(false);
 assert.equal(await page.locator('#chassis h2').first().innerText(),'驾驶');
 assert.equal(await page.locator('#driveState').innerText(),'已停用');assert.match(await page.locator('#driveAttitude').innerText(),/^横滚 \/ 俯仰:/);
 assert.equal(await page.locator('#drivePad').getAttribute('aria-label'),'驾驶摇杆');
 assert.equal(await page.locator('#driveAcc').inputValue(),'0.42');assert.equal(await page.locator('#driveMove input[name=value]').inputValue(),'1.5');assert.equal(commands.length,before);
 await page.screenshot({path:'.pio/chassis-zh-desktop.png',fullPage:true});
 await page.reload();assert.equal(await page.locator('html').getAttribute('lang'),'zh-CN');await checkWiki(false);
 await page.setViewportSize({width:390,height:844});
 for(const lang of ['zh','en']){
  if(lang==='en')await page.locator('#languageToggle').click();
  await checkWiki(lang==='en');
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  await page.screenshot({path:`.pio/chassis-${lang}-mobile.png`,fullPage:true});
 }
 assert(!/[\u4e00-\u9fff]/.test(await page.locator('#chassis').innerText()));
 await page.locator('[data-page=settings]').click();assert(!/[\u4e00-\u9fff]/.test(await page.locator('#heartbeatForm').innerText()));
 assert.deepEqual(errors,[]);console.log('PASS chassis language toggle: static and live text, form preservation, no command side effects, saved preference, joystick accessibility, mobile layout');
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exit(1)});
