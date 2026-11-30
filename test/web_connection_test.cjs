// Exercise the production connection manager with a half-open transport.
const vm=require('node:vm'),fs=require('node:fs'),assert=require('node:assert/strict');
const html=fs.readFileSync('web/index.html','utf8');
const source=html.slice(html.indexOf('let reconnectTimer='),html.indexOf('async function send('));
let clock=0,id=0;const timers=new Map(),intervals=new Map(),connections=[],events=[],clockSamples=[];
class Socket {
 static OPEN=1;static CONNECTING=0;
 constructor(){this.readyState=0;this.bufferedAmount=0;this.sent=[];connections.push(this);}
 send(text){this.sent.push(JSON.parse(text));}
 close(){this.readyState=2;} // Simulate a close handshake that never completes.
 open(){this.readyState=1;this.onopen();}
}
const node={classList:{add(){},remove(){}},textContent:''};
class Event {constructor(type,{detail}={}){this.type=type;this.detail=detail;}}
const ctx={socket:null,WebSocket:Socket,location:{protocol:'http:',host:'robot'},performance:{now:()=>clock},$:()=>node,t:s=>s,received:()=>{},Event,CustomEvent:Event,window:{addEventListener(){},dispatchEvent:e=>{events.push(e.type);if(e.type==='controlclock')clockSamples.push(e.detail);}},setTimeout:(f,ms)=>{timers.set(++id,{f,ms});return id;},clearTimeout:i=>timers.delete(i),setInterval:f=>{intervals.set(++id,f);return id;},clearInterval:i=>intervals.delete(i)};
vm.runInNewContext(source,ctx);ctx.connect();ctx.connect();assert.equal(connections.length,1);
const old=connections[0];old.open();assert.equal(old.sent.at(-1).nonce,1);
clock=250;old.onmessage({data:'{"control":"pong","nonce":1,"now":30}'});assert.equal(clockSamples.length,0);
clock=1000;[...intervals.values()][0]();assert.equal(old.sent.at(-1).nonce,2);
clock=1020;old.onmessage({data:'{"control":"pong","nonce":1,"now":500}'});assert.equal(clockSamples.length,0);
clock=1030;old.onmessage({data:'{"control":"pong","nonce":2,"now":1005}'});assert.equal(clockSamples.at(-1).serverNow,1005);assert.equal(clockSamples.at(-1).receivedAt,1030);
clock=5000;[...intervals.values()][0]();assert.equal(ctx.socket,null);assert.equal(events.filter(e=>e==='controldisconnect').length,1);assert.equal(node.textContent,'重连中');
const retry=[...timers.entries()].find(([,t])=>t.ms===750);assert(retry);timers.delete(retry[0]);retry[1].f();
assert.equal(connections.length,2);const current=connections[1];current.open();
old.onclose();old.onerror();assert.equal(ctx.socket,current);assert.equal(current.readyState,1);assert.equal(events.filter(e=>e==='controldisconnect').length,1);
clock=5010;old.onmessage({data:'{"control":"pong","nonce":1,"now":5001}'});assert.equal(clockSamples.length,1);
current.onmessage({data:'{"control":"pong","nonce":1,"now":5}'});assert.equal(clockSamples.at(-1).serverNow,5);
clock=7000;current.onmessage({data:'{"control":"pong"}'});clock=8000;[...intervals.values()][0]();assert.equal(ctx.socket,current);
console.log('PASS websocket: half-open recovery, stale callbacks isolated, liveness ping and fresh clock samples');
