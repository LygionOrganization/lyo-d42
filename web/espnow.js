// ESP-NOW settings, commands and chat share the JSON API used by USB hosts.
(()=>{
 const en=id=>document.getElementById(id);
 Object.assign(translations,{
 '删除对端':'Delete peer','暂无对端':'No peers','删除会同步清除该 MAC 的控制白名单授权。若开启“允许所有 MAC 控制”，该设备仍可控制本机。':'Deletion also removes this MAC from the control allowlist. If control from all MAC addresses is enabled, this device can still control the robot.',
 '发送 JSON 指令':'Send JSON commands','选择一个或多个已添加的对端。接收方需开启接收和 JSON 控制，并允许本机 MAC。':'Select one or more added peers. Recipients must enable reception and JSON control, and allow this device’s MAC.',
 '指令接收设备':'Command recipients','暂无已添加对端，请先添加 MAC。':'No peers added. Add a MAC address first.','查询底盘状态':'Query chassis state','射灯示例':'Spotlight example','示例仅填入编辑器，点击发送后才会发送。':'Examples only fill the editor. Use the send button to transmit.',
 'JSON 指令':'JSON command','通过 ESP-NOW 发送':'Send over ESP-NOW','结果仅表示本机提交状态，不代表对方已收到或执行。该接口不自动返回对方的指令执行结果。':'Results show local submission only, not receipt or execution. This interface does not automatically return the recipient’s command result.',
 '尚未发送':'Not sent yet','JSON 格式无效':'Invalid JSON syntax','请输入包含整数 T 的 JSON 指令对象':'Enter a JSON command object with an integer T','指令过长，请缩短 JSON 内容':'Command too long. Shorten the JSON content.',
 '导出启动配置':'Export startup settings','导入启动配置':'Import startup settings','导出的配置包含 Wi-Fi 密码，请妥善保管。导入会立即应用；Wi-Fi 最后应用，连接可能中断。':'Exported settings contain Wi-Fi passwords. Store them securely. Imports apply immediately; Wi-Fi is applied last and may disconnect this page.','配置文件无效':'Invalid configuration file','配置已导入':'Settings imported',
 '接收丢弃':'RX drops',
 '区域聊天室':'Local chat','同一区域、相同 Wi-Fi 信道的设备可直接通信。':'Nearby devices on the same Wi-Fi channel can communicate directly.',
 '读取状态':'Read state','接收与权限':'Reception and permissions','开启 ESP-NOW 接收':'Enable ESP-NOW reception','保存接收设置':'Save reception',
 '允许 ESP-NOW 执行 JSON 指令':'Allow JSON commands over ESP-NOW','关闭后仍可收发文字，JSON 内容只作为消息显示。':'When disabled, text still works and JSON is displayed as a message.',
 '允许所有 MAC 控制':'Allow control from all MAC addresses','不建议允许所有 MAC：同信道内任何设备均可能控制本机。MAC 白名单不是加密认证。':'Allowing all MAC addresses is discouraged: any device on this channel may control this device. MAC allowlists are not cryptographic authentication.',
 '允许控制的对端':'Peers allowed to control this device','保存控制权限':'Save control permissions','收到消息时闪灯':'Flash light on reception','收到消息时蜂鸣':'Beep on reception',
 'Lyo-D42 无独立蜂鸣器；蜂鸣设置为 RoboCore S3 移植保留。':'Lyo-D42 has no independent buzzer; this setting is reserved for a RoboCore S3 port.',
 '保存接收提示':'Save reception notices','ESP-NOW 对端':'ESP-NOW peers','MAC 地址':'MAC address','添加并保存':'Add and save','添加广播地址':'Add broadcast address',
 '配置保存在 boot.mission；可在本页导出和导入。对端按 MAC 去重。':'Settings are stored in boot.mission. Export and import it on this page. Peers are deduplicated by MAC.',
 '聊天':'Chat','选择一个或多个接收设备。发送成功表示已交给无线协议栈，不代表对方已收到。':'Select one or more recipients. Success means submitted to the radio stack; delivery is not confirmed.',
 '消息':'Message','发送消息':'Send message','广播':'Broadcast','消息过长或接收设备过多':'Message too long or too many recipients','请选择接收设备':'Select a recipient',
 '更早的消息已不在缓存中':'Earlier messages are no longer in the buffer','已提交发送':'Submitted for transmission','状态读取失败':'Failed to read state'
 });
 for(const [zh,en] of Object.entries(translations))reverseTranslations.set(en,zh);
 let state=null,cursor=0,peersKey='',loading=false,initialized=false,jsonSending=false,peerDeleting=false;
 const selected=id=>[...en(id).querySelectorAll('input:checked')].map(n=>n.value);
 function choices(id,macs,checked){const host=en(id);host.replaceChildren();for(const mac of macs){const label=document.createElement('label'),box=document.createElement('input');box.type='checkbox';box.value=mac;box.checked=checked.includes(mac);label.style.display='block';label.append(box,document.createTextNode(mac==='FF:FF:FF:FF:FF:FF'?t('广播'):mac));host.append(label);}}
 function peerList(macs){
   const host=en('enPeers');host.replaceChildren();
   if(!macs.length){host.textContent=t('暂无对端');return;}
   for(const mac of macs){
     const row=document.createElement('div'),address=document.createElement('code'),button=document.createElement('button');
     row.className='peer-row';address.textContent=mac;button.type='button';button.className='danger';button.textContent=t('删除对端');button.setAttribute('aria-label',t('删除对端')+' '+mac);button.dataset.mac=mac;button.disabled=peerDeleting;
     button.onclick=handle(async()=>{
       if(peerDeleting)return;peerDeleting=true;host.querySelectorAll('button').forEach(b=>b.disabled=true);
       try{await command({T:422,mac});}finally{peerDeleting=false;host.querySelectorAll('button').forEach(b=>b.disabled=false);}
     });row.append(address,button);host.append(row);
   }
 }
 function sync(s,force=false){
   const removed=new Set((state?.peers||[]).filter(mac=>!s.peers.includes(mac)));
   state=s;en('enIdentity').textContent=`${s.mac} · CH ${s.channel} · ${t('接收丢弃')} ${s.dropped}`;
   const key=JSON.stringify([s.peers,s.macs]);
   if(force||key!==peersKey){const recipients=initialized?selected('enRecipients').filter(mac=>!removed.has(mac)):['FF:FF:FF:FF:FF:FF'],jsonRecipients=selected('enJsonRecipients');choices('enControllers',s.peers.filter(m=>m!=='FF:FF:FF:FF:FF:FF'),s.macs);choices('enRecipients',[...new Set(['FF:FF:FF:FF:FF:FF',...s.peers])],recipients);choices('enJsonRecipients',s.peers,jsonRecipients);en('enJsonEmpty').hidden=s.peers.length>0;peerList(s.peers);peersKey=key;}
   if(force||!initialized){en('enRx').checked=s.mode!==0;en('enJson').checked=s.enable;en('enAll').checked=s.allow_all;en('enLed').checked=s.led;en('enBuzzer').checked=s.buzzer;}
   en('enPolicy').querySelectorAll('input,button').forEach(n=>n.disabled=s.mode===0);initialized=true;
 }
 function line(mac,text,outgoing=false){const row=document.createElement('div');row.style.cssText=`padding:12px;margin:8px 0;border-radius:12px;background:${outgoing?'#eaf0ff':'#fff'};white-space:pre-wrap`;const name=document.createElement('strong'),body=document.createElement('div');name.textContent=mac;body.textContent=text;row.append(name,body);en('enChat').append(row);while(en('enChat').children.length>100)en('enChat').firstChild.remove();en('enChat').scrollTop=en('enChat').scrollHeight;}
 function event(e){if(e.seq<=cursor)return;cursor=e.seq;line(e.mac,e.text);}
 async function refresh(force=false){if(loading)return;loading=true;try{const r=await fetch('/api/espnow?after='+cursor,{cache:'no-store',signal:AbortSignal.timeout(2000)});if(!r.ok)throw Error('HTTP '+r.status);const s=await r.json();if(s.T!==420)throw Error(t('状态读取失败'));if(!initialized||s.latest<cursor)cursor=s.latest;sync(s,force);if(cursor&&s.oldest>cursor+1)line('ESP-NOW',t('更早的消息已不在缓存中'));for(const e of s.events||[])event(e);}catch(e){en('enResult').textContent=e.message;}finally{loading=false;}}
 async function savePolicy(enable,allow_all,macs){
   const full={T:416,enable,allow_all,macs:macs.map(mac=>mac.replaceAll(':','').toUpperCase())};
   if(new TextEncoder().encode(JSON.stringify({...full,rid:4294967295,reliable:true})).length<=255){await send({...full,reliable:true},en('enResult'));return;}
   // Larger lists use bounded incremental commands, with control disabled until complete.
   await send({T:416,enable:false,allow_all:false,macs:[],reliable:true},en('enResult'));
   for(const mac of macs)await send({T:416,mac,allowed:true,reliable:true},en('enResult'));
   await send({T:416,enable,allow_all,reliable:true},en('enResult'));
 }
 async function command(c){await send({...c,reliable:true},en('enResult'));await refresh(true);}
 const handle=(fn,result='enResult')=>async e=>{e.preventDefault();try{await fn();}catch(err){en(result).textContent=t(err.message);}};
 en('enExport').onclick=handle(async()=>{let offset=0,settings=[];for(;;){const r=await fetch('/api/boot-config?offset='+offset,{cache:'no-store'});const s=await r.json();if(!r.ok||!s.ok)throw Error(s.error||'HTTP '+r.status);settings.push(...s.settings);if(s.next===undefined)break;offset=s.next;}const url=URL.createObjectURL(new Blob(['Portable boot settings\n'+settings.map(c=>JSON.stringify(c)).join('\n')+'\n'],{type:'text/plain'}));const a=document.createElement('a');a.href=url;a.download='boot.mission';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);});
 en('enImport').onchange=handle(async()=>{const file=en('enImport').files[0];if(!file)return;if(file.size>16384)throw Error('配置文件无效');const lines=(await file.text()).split(/\r?\n/).filter(l=>l.trim());if(!lines[0]?.trim().startsWith('{'))lines.shift();const commands=lines.map(l=>JSON.parse(l));const allowed=[400,411,414,416,417,418,604,809];if(!commands.length||commands.some(c=>!allowed.includes(c.T)))throw Error('配置文件无效');const rank=c=>c.T===400?3:c.T===416?2:c.T===414?0:1;commands.sort((a,b)=>rank(a)-rank(b));for(const c of commands){if(c.T===416){await savePolicy(c.enable,c.allow_all,c.macs||[]);}else await send({...c,reliable:true},en('enResult'));}await refresh(true);en('enResult').textContent=t('配置已导入');en('enImport').value='';});
 en('enRefresh').onclick=()=>refresh(true);
 en('enReceive').onsubmit=handle(()=>command({T:411,mode:en('enRx').checked?1:0}));
 en('enPolicy').onsubmit=handle(async()=>{await savePolicy(en('enJson').checked,en('enAll').checked,selected('enControllers'));await refresh(true);});
 en('enNotices').onsubmit=handle(async()=>{const led=en('enLed').checked,buzzer=en('enBuzzer').checked;await command({T:417,enable:led});await command({T:418,enable:buzzer});});
 en('enMac').oninput=()=>{en('enMac').value=en('enMac').value.replace(/[^0-9a-f]/gi,'').toUpperCase().slice(0,12);};
 en('enAdd').onsubmit=handle(async()=>{await command({T:414,mac:en('enMac').value});en('enMac').value='';});
 en('enBroadcast').onclick=handle(()=>command({T:414,mac:'FFFFFFFFFFFF'}));
 en('enSend').onsubmit=handle(async()=>{const macs=selected('enRecipients'),text=en('enText').value;if(!macs.length)throw Error('请选择接收设备');if(new TextEncoder().encode(JSON.stringify({espnow_chat:1,text})).length>249)throw Error('消息过长或接收设备过多');for(const mac of macs)await send({T:419,macs:[mac],text,reliable:true},en('enResult'));line(macs.join(', '),text,true);en('enText').value='';en('enDelivery').textContent=t('已提交发送');});
 en('enJsonPanel').querySelectorAll('[data-en-json]').forEach(button=>button.onclick=()=>{en('enJsonInput').value=JSON.stringify(JSON.parse(button.dataset.enJson),null,2);});
 en('enJsonSend').onsubmit=handle(async()=>{
   if(jsonSending)return;
   const macs=selected('enJsonRecipients');if(!macs.length)throw Error('请选择接收设备');
   let object;try{object=JSON.parse(en('enJsonInput').value);}catch{throw Error('JSON 格式无效');}
   if(!object||Array.isArray(object)||!Number.isInteger(object.T)||object.T<-2147483648||object.T>2147483647||object.espnow_chat!=null)throw Error('请输入包含整数 T 的 JSON 指令对象');
   const data=JSON.stringify(object),bytes=value=>new TextEncoder().encode(value).length;
   const commands=macs.map(mac=>({T:413,mac,data,reliable:true}));
   if(bytes(data)>249||commands.some(c=>bytes(JSON.stringify({...c,rid:4294967295}))>255))throw Error('指令过长，请缩短 JSON 内容');
   jsonSending=true;const results=[],button=en('enJsonSend').querySelector('button[type=submit]');button.disabled=true;
   try{for(const command of commands){
     try{await send(command);results.push({mac:command.mac,submitted:true});}
     catch(error){results.push({mac:command.mac,submitted:false,error:t(error.message)});}
     en('enJsonResult').textContent=JSON.stringify(results,null,2);
   }}finally{jsonSending=false;button.disabled=false;}
 },'enJsonResult');
 window.addEventListener('hashchange',()=>{if(!en('espnow').hidden)refresh();});
 window.addEventListener('languagechange',()=>{if(state){en('enIdentity').textContent=`${state.mac} · CH ${state.channel} · ${t('接收丢弃')} ${state.dropped}`;peerList(state.peers);}for(const id of ['enRecipients','enJsonRecipients']){const label=en(id).querySelector('input[value="FF:FF:FF:FF:FF:FF"]')?.parentElement;if(label)label.lastChild.textContent=t('广播');}});
 setInterval(()=>{if(!document.hidden&&!en('espnow').hidden)refresh();},1500);
 if(!en('espnow').hidden)refresh();
 applyLanguage();
})();
