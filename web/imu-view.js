// The firmware publishes the gravity-only inclination used by both pages.
class ImuAttitude {
  constructor(){this.roll=0;this.pitch=0;this.count=null;}
  update(s){
    const tilt=s.tilt;
    if(!tilt?.valid||!Number.isFinite(tilt.roll)||!Number.isFinite(tilt.pitch)||!Number.isInteger(s.sample_count)||s.sample_count<0||s.sample_count>0xffffff)return false;
    const roll=tilt.roll*Math.PI/180,pitch=tilt.pitch*Math.PI/180;
    if(s.sample_count===this.count&&roll===this.roll&&pitch===this.pitch)return false;
    this.roll=roll;this.pitch=pitch;
    this.count=s.sample_count;return true;
  }
  angles(){return [this.roll,this.pitch];}
  rotate([x,y,z]){
    const cr=Math.cos(this.roll),sr=Math.sin(this.roll),cp=Math.cos(this.pitch),sp=Math.sin(this.pitch);
    const localY=cr*y-sr*z,localZ=sr*y+cr*z;
    return [cp*x+sp*localZ,localY,-sp*x+cp*localZ];
  }
}
function imuProjector(pose,width,height){
  const scale=Math.min(width/4.6,height/3.8);
  return p=>{const [u,v,z]=pose.rotate(p),x=v,y=-u;return [width/2+scale*(x-y)*0.8,height/2+scale*((x+y)*0.35-z*0.9),x+y+z*7/9];};
}
function imuAxisLabelPosition(origin,end,width,height){
  const dx=end[0]-origin[0],dy=end[1]-origin[1],length=Math.hypot(dx,dy);
  const ux=length>1?dx/length:0,uy=length>1?dy/length:-1;
  return [Math.max(15,Math.min(width-15,end[0]+ux*19)),Math.max(15,Math.min(height-15,end[1]+uy*19))];
}
function drawProductModel(ctx,project,pose){
  const mesh=lyoD42Model,unit=2/Math.max(mesh.size_mm[0],mesh.size_mm[1]);
  // Match the existing display-X convention only; downloadable meshes stay right-handed.
  const points=mesh.vertices.map(([x,y,z])=>project([-x*unit,y*unit,(z-mesh.size_mm[2]/2)*unit]));
  const normals=mesh.faces.map(face=>{
    const [a,b,c]=face.slice(0,3).map(i=>mesh.vertices[i]),u=b.map((v,i)=>v-a[i]),v=c.map((x,i)=>x-a[i]);
    let n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]],length=Math.hypot(...n);
    n=n.map(x=>x/length);return pose.rotate([-n[0],n[1],n[2]]);
  });
  const visible=normals.map(n=>-n[0]+n[1]+n[2]*7/9>1e-8);
  const edges=mesh.faces.map(()=>[]);
  for(const [a,b,i,j] of mesh.edges){if(visible[i])edges[i].push([a,b]);if(visible[j])edges[j].push([a,b]);}
  const light=[-.35,.15,.925],half=[-.53,.58,.62];
  const order=mesh.faces.map((_,i)=>i).filter(i=>visible[i]);
  order.sort((a,b)=>mesh.faces[a].slice(0,3).reduce((s,i)=>s+points[i][2],0)-mesh.faces[b].slice(0,3).reduce((s,i)=>s+points[i][2],0));
  for(const index of order){
    const f=mesh.faces[index],n=normals[index],rgb=mesh.palette[f[3]],diffuse=Math.max(0,n.reduce((s,v,i)=>s+v*light[i],0));
    const specular=f[3]===1?0:Math.pow(Math.max(0,n.reduce((s,v,i)=>s+v*half[i],0)),20)*36;
    const color='rgb('+rgb.map(v=>Math.min(255,Math.round(v*(.62+.38*diffuse)+specular))).join(',')+')';
    ctx.beginPath();f.slice(0,3).forEach((i,j)=>ctx[j?'lineTo':'moveTo'](points[i][0],points[i][1]));ctx.closePath();
    ctx.fillStyle=color;ctx.fill();ctx.strokeStyle=color;ctx.lineWidth=1.2;ctx.lineJoin='round';ctx.stroke();
    // Draw creases at their face depth so rear details cannot show through the shell.
    ctx.lineWidth=.65;ctx.strokeStyle='rgba(35,39,42,.35)';
    for(const [a,b] of edges[index]){ctx.beginPath();ctx.moveTo(...points[a].slice(0,2));ctx.lineTo(...points[b].slice(0,2));ctx.stroke();}
  }
}
const imuPose=new ImuAttitude();let imuLive=false,imuTimer,imuGeneration=0,imuLast=0;
function drawImu(){
  const canvas=$('imuCanvas'),ctx=canvas.getContext('2d'),width=canvas.clientWidth||600,height=320,dpr=Math.min(devicePixelRatio||1,2);
  canvas.width=width*dpr;canvas.height=height*dpr;ctx.scale(dpr,dpr);ctx.clearRect(0,0,width,height);
  const project=imuProjector(imuPose,width,height);
  drawProductModel(ctx,project,imuPose);
  const origin=project([0,0,.6]);ctx.font='bold 13px system-ui';
  // Display-label correction only: do not mirror the sensor or attitude frame.
  for(const [p,label,color] of [[[-1.6,0,.6],'X','#c73e43'],[[0,1.6,.6],'Y','#07836f'],[[0,0,1.4],'Z','#794ad0']]){
    const end=project(p),dx=end[0]-origin[0],dy=end[1]-origin[1],length=Math.hypot(dx,dy),ux=length>1?dx/length:0,uy=length>1?dy/length:-1;
    ctx.beginPath();ctx.moveTo(...origin.slice(0,2));ctx.lineTo(...end.slice(0,2));ctx.strokeStyle='rgba(255,255,255,.8)';ctx.lineWidth=4;ctx.stroke();ctx.strokeStyle=color;ctx.lineWidth=1.7;ctx.stroke();
    ctx.beginPath();ctx.moveTo(end[0],end[1]);ctx.lineTo(end[0]-ux*7+uy*3.2,end[1]-uy*7-ux*3.2);ctx.lineTo(end[0]-ux*7-uy*3.2,end[1]-uy*7+ux*3.2);ctx.closePath();ctx.fillStyle=color;ctx.fill();
    const [x,y]=imuAxisLabelPosition(origin,end,width,height);
    ctx.fillStyle='rgba(255,255,255,.96)';ctx.fillRect(x-11,y-11,22,22);ctx.fillStyle=color;ctx.textAlign='center';ctx.textBaseline='middle';ctx.fillText(label,x,y);
  }
  const angles=imuPose.angles();
  ['imuRoll','imuPitch'].forEach((id,i)=>$(id).textContent=((angles[i]*180/Math.PI+540)%360-180).toFixed(1)+'°');
}
function stopImu(){imuLive=false;++imuGeneration;clearTimeout(imuTimer);$('imuLive').textContent=t('开始实时显示');$('imuLive').setAttribute('aria-pressed','false');}
async function readImuView(token,live=false){
  let s;
  if(live){
    const response=await fetch('/api/imu',{cache:'no-store',signal:AbortSignal.timeout(2500)});
    if(!response.ok)throw Error('HTTP '+response.status);
    s=await response.json();
    if(token!==imuGeneration)return;
    $('imuResult').textContent=JSON.stringify(s,null,2);
    if(s.ok===false)throw Error(s.error||'IMU read failed');
  }else s=await send({T:740},$('imuResult'));
  if(token!==imuGeneration)return;
  if(!imuPose.update(s))return;
  imuLast=performance.now();$('imuResult').textContent=JSON.stringify(s,null,2);$('imuStatus').textContent=t('姿态已更新');drawImu();
}
async function pollImu(){
  if(!imuLive||$('imuZero').disabled)return;
  if(document.hidden||$('imu').hidden){stopImu();return;}
  const token=imuGeneration;
  if(!active){try{await readImuView(token,true)}catch(e){if(token!==imuGeneration)return;$('imuStatus').textContent=e.message;if(!['imu_data_not_ready','imu_no_fresh_sample'].includes(e.message)){stopImu();return;}}}
  if(imuLive&&token===imuGeneration)imuTimer=setTimeout(pollImu,100);
}
$('imuLive').onclick=()=>{if(imuLive){stopImu();$('imuStatus').textContent=t('实时显示已暂停');return;}imuPose.count=null;imuLive=true;++imuGeneration;$('imuLive').textContent=t('暂停实时显示');$('imuLive').setAttribute('aria-pressed','true');pollImu();};
$('readImu').onclick=()=>readImuView(imuGeneration).catch(e=>{$('imuStatus').textContent=e.message;report(e)});
$('imuZero').onclick=async()=>{
  const button=$('imuZero'),token=++imuGeneration;
  clearTimeout(imuTimer);button.disabled=true;
  try{
    const result=await send({T:741,save:true,reliable:true},$('imuResult'));
    if(token!==imuGeneration)return;
    if(imuPose.update(result)){imuLast=performance.now();drawImu();}
    const message=t('水平基准已保存');$('imuStatus').textContent=message;toast(message);
  }catch(e){
    if(token===imuGeneration){
      const messages={imu_not_present:'板载惯性传感器未连接',imu_no_fresh_sample:'暂无新的惯性传感器数据',imu_invalid_gravity:'无法从当前数据获取有效重力方向',boot_save_failed_settings_unchanged:'保存开机配置失败，原设置已保留'};
      const message=t(messages[e.message]||e.message);$('imuStatus').textContent=message;toast(message);
    }
  }finally{
    button.disabled=false;
    if(imuLive)pollImu();
  }
};
new MutationObserver(()=>{if($('imu').hidden&&imuLive){stopImu();$('imuStatus').textContent=t('实时显示已暂停')}else if(!$('imu').hidden)drawImu()}).observe($('imu'),{attributes:true,attributeFilter:['hidden']});
document.addEventListener('visibilitychange',()=>{if(document.hidden&&imuLive){stopImu();$('imuStatus').textContent=t('实时显示已暂停')}});
window.addEventListener('resize',()=>{if(!$('imu').hidden)drawImu()});
setInterval(()=>{if(imuLive&&performance.now()-imuLast>1500)$('imuStatus').textContent=t('等待新数据，姿态已冻结')},500);
drawImu();
