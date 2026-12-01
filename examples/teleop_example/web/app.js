'use strict';

const labels = {
  connecting: 'Connecting',
  online: 'WebRTC connected',
  offline: 'Disconnected',
  failed: 'Connection failed',
  noCamera: 'No camera signal',
  noLink: 'Looking for CAN / USB-CDC',
  linkError: 'Chassis link lost. Scanning…',
  checking: 'Checking chassis status',
  commandError: 'Chassis online · previous command unconfirmed',
  preparing: 'Preparing the chassis link',
  notReady: 'Chassis unavailable',
  ready: 'Chassis ready',
  busy: 'Another page has control',
  aiDriving: 'AI is driving',
  viewing: 'View only',
  armed: 'Ready to drive',
};

const $ = (id) => document.getElementById(id);
const video = $('video');
const joystick = $('joystick');
const thumb = $('stick-thumb');
let stickPointer = null, stickForward = 0, stickTurn = 0;
const buttons = [...document.querySelectorAll('[data-key]')];
const keys = { ArrowUp: 'up', KeyW: 'up', ArrowDown: 'down', KeyS: 'down',
  ArrowLeft: 'left', KeyA: 'left', ArrowRight: 'right', KeyD: 'right' };
const held = new Map();
const shiftKeys = new Set();
const dash = '—';
let peer, motion, session, state;
let connection = 'connecting';
let token, armPending = false, switching = null, seq = 0, stamp = null, stampAt = 0;
let pingId = 0, rtt = null, previousStats, lastPongId = 0;
let moving = false;
let spaceHeld = false;
const pings = new Map();

const live = () => session?.readyState === 'open' && motion?.readyState === 'open';
const format = (value, unit, digits = 0) => Number.isFinite(value) ? `${value.toFixed(digits)} ${unit}` : dash;

function send(channel, data, limit = 4096) {
  if (channel?.readyState !== 'open' || channel.bufferedAmount > limit) return false;
  channel.send(JSON.stringify(data));
  return true;
}

function render() {
  const armed = !!token && live();
  $('connection').textContent = labels[connection];
  $('connection').dataset.online = connection === 'online';
  $('camera-status').hidden = connection === 'online' && !!state?.camera;
  $('camera-status').textContent = labels[connection === 'online' ? 'noCamera' : connection];
  const menu = $('links');
  const links = state?.links || [];
  const options = links.length ? links.map(link => new Option(`${link.kind} · ${link.address}`, link.id))
    : [new Option(labels['noLink'], '')];
  if (JSON.stringify(options.map(o => [o.value, o.text])) !== JSON.stringify([...menu.options].map(o => [o.value, o.text]))) {
    menu.replaceChildren(...options);
  }
  menu.value = switching || state?.active || '';
  if (menu.selectedIndex < 0) menu.selectedIndex = 0;
  menu.disabled = !live() || !!state?.busy || switching !== null || links.length === 0;
  let status = state?.error || 'noLink';
  if (!state?.error && (state?.active || switching)) {
    status = switching || !state?.radio ? 'preparing' : state.aiDriving ? 'aiDriving' : armed ? 'armed' : state.busy ? 'busy'
      : $('view-only').checked ? 'viewing' : state.ready ? 'ready' : 'notReady';
  }
  const denied = state?.deniedUsb || [];
  const accessError = denied.length ? `USB-CDC permission denied on ${denied.join(', ')}. Check the service account groups.` : '';
  $('chassis-status').textContent = [(!accessError || links.length) && labels[status], accessError].filter(Boolean).join(' · ');
  $('stop').disabled = !(armed || armPending || (live() && state?.aiDriving));
  $('brake').disabled = !armed;
  $('touch-stop').disabled = $('stop').disabled;
  $('touch-brake').disabled = !armed;
  joystick.setAttribute('aria-disabled', String(!armed));
  $('light').disabled = !armed;
  $('hill-hold').disabled = !armed;
  $('hill-hold').checked = !!state?.holdWanted;
  $('hold-status').textContent = state?.hillHold
    ? (state.holding === true ? 'Holding position' : 'Hill hold enabled') : '';
  $('speed').max = Math.min(.5, state?.maxSpeed ?? .5);
  showDriveSettings();
  $('light').setAttribute('aria-pressed', (state?.light || 0) > 0);
  for (const button of buttons) {
    button.disabled = !armed;
    button.classList.toggle('held', armed && [...held.values()].includes(button.dataset.key));
  }
  $('voltage').textContent = format(state?.voltage, 'V', 1);
  $('roll').textContent = format(state?.tilt?.roll, '°', 1);
  $('pitch').textContent = format(state?.tilt?.pitch, '°', 1);
}

function disarm() {
  if (token || armPending) send(session, {type: 'stop'}, Infinity);
  held.clear();
  resetStick();
  shiftKeys.clear();
  token = null;
  armPending = moving = false;
  spaceHeld = false;
  render();
}

function wheelSpeed() {
  return shiftKeys.size ? Number($('speed').max) : $('speed').valueAsNumber;
}

function updateDrive() {
  if (!token || !live() || document.hidden || spaceHeld) return;
  const directions = new Set(held.values());
  const forward = stickPointer !== null ? stickForward : Number(directions.has('up')) - Number(directions.has('down'));
  const turn = stickPointer !== null ? stickTurn : Number(directions.has('left')) - Number(directions.has('right'));
  if (forward || turn) {
    if (stamp !== null && performance.now() - stampAt < 260) {
      moving = send(motion, {type: 'drive', token, seq: ++seq, stamp, forward, turn,
        speed: wheelSpeed(), acceleration: $('acceleration').valueAsNumber,
        soft: $('soft').checked}, 512) || moving;
    }
  } else if (moving) {
    send(session, {type: 'release', token, seq: ++seq, soft: $('soft').checked,
      acceleration: $('acceleration').valueAsNumber}, Infinity);
    moving = false;
  }
}

function receiveState(event) {
  const data = JSON.parse(event.data);
  if (data.type === 'arm') {
    if (armPending && !$('view-only').checked && !document.hidden && document.hasFocus()) {
      token = data.token;
      seq = 0;
    }
    armPending = false;
    render();
    return;
  }
  if (data.type !== 'state') return;
  state = data;
  if (switching && (data.active === switching || data.error || !data.links.some(link => link.id === switching))) {
    switching = null;
  }
  if (token && data.control !== token) {
    held.clear();
    resetStick();
    shiftKeys.clear();
    token = null;
    moving = false;
  }
  render();
}

function receivePong(event) {
  const data = JSON.parse(event.data);
  const sent = pings.get(data.id);
  if (data.type !== 'pong' || sent === undefined || data.id <= lastPongId) return;
  lastPongId = data.id;
  pings.delete(data.id);
  stamp = data.stamp;
  stampAt = performance.now();
  const elapsed = stampAt - sent;
  rtt = rtt === null ? elapsed : .75 * rtt + .25 * elapsed;
}

function waitForIce(pc) {
  if (pc.iceGatheringState === 'complete') return Promise.resolve();
  return new Promise(resolve => {
    const timer = setTimeout(done, 4000);
    function done() {
      clearTimeout(timer);
      pc.removeEventListener('icegatheringstatechange', check);
      resolve();
    }
    function check() {
      if (pc.iceGatheringState === 'complete') done();
    }
    pc.addEventListener('icegatheringstatechange', check);
  });
}

function reset(status) {
  disarm();
  const old = peer;
  peer = motion = session = state = null;
  old?.close();
  switching = stamp = rtt = previousStats = null;
  pings.clear();
  video.srcObject = null;
  for (const id of ['rtt', 'resolution', 'bitrate', 'fps']) $(id).textContent = dash;
  connection = status;
  render();
}

async function connect() {
  reset('connecting');
  let pc;
  try {
    pc = new RTCPeerConnection({iceServers: [], bundlePolicy: 'max-bundle'});
    peer = pc;
    const timer = setTimeout(() => { if (peer === pc && !live()) reset('failed'); }, 15000);
    pc.addTransceiver('video', {direction: 'recvonly'});
    session = pc.createDataChannel('session');
    motion = pc.createDataChannel('motion', {ordered: false, maxRetransmits: 0});
    const opened = () => {
      if (peer !== pc || !live()) return;
      clearTimeout(timer);
      connection = 'online';
      send(session, {type: 'state'});
      render();
    };
    const closed = () => { if (peer === pc) reset('offline'); };
    motion.onopen = session.onopen = opened;
    motion.onclose = session.onclose = closed;
    session.onmessage = event => { if (peer === pc) receiveState(event); };
    motion.onmessage = event => { if (peer === pc) receivePong(event); };
    pc.ontrack = event => { if (peer === pc) video.srcObject = new MediaStream([event.track]); };
    pc.onconnectionstatechange = () => {
      if (['failed', 'disconnected', 'closed'].includes(pc.connectionState)) closed();
    };
    await pc.setLocalDescription(await pc.createOffer());
    await waitForIce(pc);
    if (peer !== pc) return;
    const answer = await fetch('/offer', {method: 'POST', headers: {'Content-Type': 'application/json'},
      body: JSON.stringify(pc.localDescription)});
    if (!answer.ok) throw new Error(`Offer HTTP ${answer.status}`);
    if (peer === pc) await pc.setRemoteDescription(await answer.json());
  } catch (error) {
    if (!pc || peer === pc) reset('failed');
    console.error(error);
  }
}

setInterval(() => {
  if (!live()) return;
  if (!$('view-only').checked && !document.hidden && document.hasFocus() && state?.ready && !state.busy && !switching && !token && !armPending) {
    armPending = send(session, {type: 'arm'});
  }
  const now = performance.now();
  for (const [id, sent] of pings) if (now - sent > 1000) pings.delete(id);
  if (send(motion, {type: 'ping', id: ++pingId}, 512)) pings.set(pingId, now);
}, 100);
setInterval(updateDrive, 40);
setInterval(async () => {
  const pc = peer;
  if (!pc || !live()) return;
  const reports = await pc.getStats().catch(() => null);
  if (!reports || peer !== pc) return;
  const report = [...reports.values()].find(r => r.type === 'inbound-rtp' && (r.kind || r.mediaType) === 'video');
  const elapsed = report?.id === previousStats?.id ? report?.timestamp - previousStats?.timestamp : 0;
  const rate = elapsed > 0 ? (report.bytesReceived - previousStats.bytesReceived) * 8 / elapsed : NaN;
  const fps = elapsed > 0 ? (report.framesDecoded - previousStats.framesDecoded) * 1000 / elapsed : NaN;
  const width = report?.frameWidth || video.videoWidth, height = report?.frameHeight || video.videoHeight;
  $('resolution').textContent = width && height ? `${width} × ${height}` : dash;
  $('bitrate').textContent = format(rate >= 0 ? rate : NaN, 'kb/s');
  $('fps').textContent = format(fps >= 0 ? fps : report?.framesPerSecond, 'fps', 1);
  $('rtt').textContent = format(performance.now() - stampAt < 1000 ? rtt : NaN, 'ms');
  previousStats = report;
}, 1000);

function hardStop() {
  if (state?.aiDriving) send(session, {type: 'stopAI'}, Infinity);
  disarm();
}
$('stop').onclick = hardStop;
function brake() {
  if (!token) return;
  held.clear();
  resetStick();
  moving = false;
  send(session, {type: 'release', token, seq: ++seq, brake: true}, Infinity);
  render();
}
$('brake').onclick = brake;
for (const [button, action] of [[$('touch-brake'), brake], [$('touch-stop'), hardStop]]) {
  button.addEventListener('pointerdown', event => {
    if (event.button === 0) action();
  });
  button.addEventListener('click', event => { if (event.detail === 0) action(); });
}
function showDriveSettings() {
  $('speed-value').value = `${wheelSpeed()} m/s${shiftKeys.size ? ' (Shift)' : ''}`;
  $('acceleration-value').value = `${Number($('acceleration').value).toFixed(2)} m/s²`;
}
for (const id of ['speed', 'acceleration']) $(id).oninput = showDriveSettings;
$('hill-hold').onchange = event => {
  if (token) send(session, {type: 'hillHold', token, enabled: event.target.checked});
};
$('reconnect').onclick = connect;
$('view-only').onchange = disarm;
$('links').onchange = event => {
  const id = event.target.value;
  if (id === state?.active) return;
  disarm();
  if (send(session, {type: 'link', id})) switching = id;
  event.target.blur();
  render();
};
$('light').onclick = () => { if (token) send(session, {type: 'light'}); };

function hold(id, direction) {
  held.set(id, direction);
  updateDrive();
  render();
}
function release(id) {
  if (!held.delete(id)) return;
  updateDrive();
  render();
}

function resetStick() {
  const id = stickPointer;
  stickPointer = null;
  stickForward = stickTurn = 0;
  if (id !== null && joystick.hasPointerCapture(id)) joystick.releasePointerCapture(id);
  joystick.classList.remove('dragging');
  thumb.style.transform = '';
}

function moveStick(event) {
  if (event.pointerId !== stickPointer) return;
  const box = joystick.getBoundingClientRect();
  const radius = (box.width - thumb.offsetWidth) / 2;
  if (radius <= 0) { disarm(); return; }
  const x = event.clientX - box.left - box.width / 2;
  const y = event.clientY - box.top - box.height / 2;
  const distance = Math.hypot(x, y);
  const scale = Math.min(1, radius / (distance || 1));
  thumb.style.transform = `translate(${x * scale}px, ${y * scale}px)`;
  const strength = Math.max(0, (Math.min(distance / radius, 1) - .14) / .86);
  // Snap near the cardinal axes so a slight thumb drift does not reverse steering.
  const dx = Math.abs(x) < distance * .12 ? 0 : x;
  const dy = Math.abs(y) < distance * .12 ? 0 : y;
  const total = Math.abs(dx) + Math.abs(dy) || 1;
  const wasCentered = !stickForward && !stickTurn;
  stickForward = -(dy / total) * strength;
  stickTurn = -(dx / total) * strength;
  // Send starts and releases immediately. The drive timer samples other changes.
  if (wasCentered !== (!stickForward && !stickTurn)) updateDrive();
}

joystick.addEventListener('pointerdown', event => {
  if (!token || spaceHeld || stickPointer !== null || event.button !== 0) return;
  event.preventDefault();
  held.clear();
  stickPointer = event.pointerId;
  joystick.setPointerCapture(stickPointer);
  joystick.classList.add('dragging');
  moveStick(event);
  if (!stickForward && !stickTurn) updateDrive();
});
joystick.addEventListener('pointermove', moveStick);
joystick.addEventListener('pointerup', event => {
  if (event.pointerId !== stickPointer) return;
  resetStick();
  updateDrive();
});
for (const name of ['pointercancel', 'lostpointercapture']) {
  joystick.addEventListener(name, event => { if (event.pointerId === stickPointer) disarm(); });
}
joystick.addEventListener('contextmenu', event => event.preventDefault());
window.addEventListener('resize', () => { if (stickPointer !== null) disarm(); });

window.addEventListener('keydown', event => {
  if (event.code === 'Space' && token) {
    event.preventDefault();
    if (!event.repeat && !spaceHeld) {
      spaceHeld = true;
      brake();
    }
    return;
  }
  if (event.code === 'Escape') { hardStop(); return; }
  if (!token || event.ctrlKey || event.altKey || event.metaKey || event.target.closest?.('select, textarea')) return;
  if (event.code === 'ShiftLeft' || event.code === 'ShiftRight') {
    if (!event.repeat) {
      shiftKeys.add(event.code);
      showDriveSettings();
      updateDrive();
    }
    return;
  }
  if (spaceHeld || stickPointer !== null) return;
  if (event.target.matches?.('input[type=range]') && event.code.startsWith('Arrow')) return;
  if (event.code === 'KeyF' && !event.repeat) $('light').click();
  if (!keys[event.code]) return;
  event.preventDefault();
  if (!event.repeat) hold(event.code, keys[event.code]);
});
window.addEventListener('keyup', event => {
  if (shiftKeys.delete(event.code)) {
    showDriveSettings();
    updateDrive();
    return;
  }
  if (event.code === 'Space') spaceHeld = false;
  release(event.code);
});
window.addEventListener('blur', disarm);
window.addEventListener('pagehide', disarm);
document.addEventListener('visibilitychange', () => { if (document.hidden) disarm(); });
for (const button of buttons) {
  button.addEventListener('pointerdown', event => {
    if (!token || spaceHeld || event.button !== 0) return;
    event.preventDefault();
    button.setPointerCapture(event.pointerId);
    hold(event.pointerId, button.dataset.key);
  });
  for (const name of ['pointerup', 'pointercancel', 'lostpointercapture']) {
    button.addEventListener(name, event => release(event.pointerId));
  }
  button.addEventListener('contextmenu', event => event.preventDefault());
}

connect();
