//! Explicit control; no automatic motion retries or background heartbeat.
use serde_json::{json, Value};
use std::io::{Read, Write};
use std::net::{TcpStream, ToSocketAddrs};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

pub type Error = Box<dyn std::error::Error + Send + Sync>;
pub type Result<T> = std::result::Result<T, Error>;
pub const MAX_SPEED: f64 = 0.50;
pub const TRACK: f64 = 0.159;

fn finite(x: f64, lo: f64, hi: f64) -> Result<()> {
    if !x.is_finite() || x < lo || x > hi {
        return Err("value outside supported range".into());
    }
    Ok(())
}
fn number(c: &Value, key: &str) -> Result<f64> {
    c[key]
        .as_f64()
        .ok_or_else(|| format!("missing numeric field {key}").into())
}
fn encoded(c: &Value) -> Result<String> {
    let s = serde_json::to_string(c)?;
    if s.len() > 255 {
        return Err("command exceeds 255 bytes".into());
    }
    Ok(s)
}
fn checked(v: Value) -> Result<Value> {
    if v["ok"] != true {
        return Err(format!("device rejected command: {v}").into());
    }
    Ok(v)
}

pub trait Transport {
    fn send(&mut self, command: &Value) -> Result<()>;
    fn exchange(&mut self, command: &Value, timeout: Duration) -> Result<Value>;
}

pub struct SerialTransport {
    port: Box<dyn serialport::SerialPort>,
}
impl SerialTransport {
    /// USB CDC ignores baud timing; UART0 requires 1_000_000 baud and UART replies.
    pub fn open(path: &str, baud: u32, uart: bool) -> Result<Self> {
        let mut result = Self {
            port: serialport::new(path, baud)
                .timeout(Duration::from_millis(50))
                .open()?,
        };
        if uart {
            result.send(&json!({"T":604,"echo":0,"uart":1,"usb":1}))?;
        }
        Ok(result)
    }
}
impl Transport for SerialTransport {
    fn send(&mut self, c: &Value) -> Result<()> {
        self.port
            .write_all(format!("{}\n", encoded(c)?).as_bytes())?;
        Ok(())
    }
    fn exchange(&mut self, c: &Value, timeout: Duration) -> Result<Value> {
        self.send(c)?;
        let end = Instant::now() + timeout;
        let mut line = Vec::new();
        let mut dropping = false;
        while Instant::now() < end {
            let mut b = [0u8];
            match self.port.read(&mut b) {
                Ok(0) => continue,
                Err(e) if e.kind() == std::io::ErrorKind::TimedOut => continue,
                Err(e) => return Err(e.into()),
                Ok(_) => {}
            }
            if b[0] == b'\n' {
                let parsed = if dropping {
                    None
                } else {
                    serde_json::from_slice::<Value>(&line).ok()
                };
                line.clear();
                dropping = false;
                if let Some(v) = parsed {
                    if v["rid"] == c["rid"] {
                        return checked(v);
                    }
                }
            } else if !dropping {
                line.push(b[0]);
                if line.len() > 8192 {
                    line.clear();
                    dropping = true;
                }
            }
        }
        Err("serial result timed out; command was not retried".into())
    }
}

fn web_motion(c: &Value) -> bool {matches!(c["T"].as_u64(), Some(801..=806 | 810 | 811))}
struct WebSession { token: u32, seq: u32, clock: u32, started: Instant }
impl WebSession {
    fn new() -> Self {Self {token:0,seq:0,clock:0,started:Instant::now()}}
    fn arm(&mut self, reply: &Value) -> Result<()> {
        self.token=reply["session"].as_u64().ok_or("missing session")? as u32;
        self.clock=reply["now"].as_u64().ok_or("missing server clock")? as u32;
        self.seq=reply["seq"].as_u64().unwrap_or(0) as u32;self.started=Instant::now();Ok(())
    }
    fn wrap(&mut self, c: &Value) -> Value {
        self.seq+=1;let mut result=c.clone();
        result["session"]=json!(self.token);result["seq"]=json!(self.seq);
        result["stamp"]=json!(self.clock.wrapping_add(self.started.elapsed().as_millis() as u32));result
    }
}

pub struct HttpTransport {
    base: String,
    agent: ureq::Agent,
    session: WebSession,
}
impl HttpTransport {
    pub fn new(base: &str) -> Self {
        Self {
            session: WebSession::new(),
            base: base.trim_end_matches('/').to_owned(),
            agent: ureq::AgentBuilder::new()
                .timeout(Duration::from_secs(1))
                .build(),
        }
    }
}
impl Transport for HttpTransport {
    fn send(&mut self, c: &Value) -> Result<()> {
        if c["T"]==800 {self.session.token=0;}
        let mut command=c.clone();
        if web_motion(c) {
            if self.session.token==0 {
                let reply: Value=self.agent.post(&format!("{}/api/control/claim",self.base)).call()?.into_json()?;
                self.session.arm(&reply)?;
            }
            command=self.session.wrap(c);
        }
        let c=&command;
        let r = self
            .agent
            .post(&format!("{}/api/cmd", self.base))
            .set("Content-Type", "application/json")
            .send_string(&encoded(c)?)?;
        if r.status() != 202 {
            return Err("expected HTTP 202".into());
        }
        Ok(())
    }
    fn exchange(&mut self, c: &Value, timeout: Duration) -> Result<Value> {
        if c["T"] == 808 {
            return checked(
                self.agent
                    .get(&format!("{}/api/chassis", self.base))
                    .timeout(timeout)
                    .call()?
                    .into_json()?,
            );
        }
        let end = Instant::now() + timeout;
        self.send(c)?;
        while Instant::now() < end {
            let v: Value = self
                .agent
                .get(&format!("{}/api/result", self.base))
                .timeout(end.saturating_duration_since(Instant::now()))
                .call()?
                .into_json()?;
            if v["rid"] == c["rid"] {
                return checked(v);
            }
            std::thread::sleep(Duration::from_millis(20));
        }
        Err("HTTP execution result timed out; 202 only means accepted".into())
    }
}

pub struct WebSocketTransport {
    socket: tungstenite::WebSocket<TcpStream>,
    session: WebSession,
}
impl WebSocketTransport {
    /// The device exposes ws://; TLS termination belongs to an external gateway.
    pub fn open(address: &str, timeout: Duration) -> Result<Self> {
        let u = url::Url::parse(address)?;
        if u.scheme() != "ws" {
            return Err("device WebSocket URL must use ws://".into());
        }
        let host = u.host_str().ok_or("missing host")?;
        let target = (host, u.port().unwrap_or(80))
            .to_socket_addrs()?
            .next()
            .ok_or("no address")?;
        let stream = TcpStream::connect_timeout(&target, timeout)?;
        stream.set_read_timeout(Some(timeout))?;
        stream.set_write_timeout(Some(timeout))?;
        let (socket, _) = tungstenite::client(address, stream)?;
        Ok(Self { socket, session: WebSession::new() })
    }
}
impl Transport for WebSocketTransport {
    fn send(&mut self, c: &Value) -> Result<()> {
        if c["T"]==800 {self.session.token=0;}
        let mut command=c.clone();
        if web_motion(c) {
            if self.session.token==0 {
                let started=Instant::now();
                self.socket.send(tungstenite::Message::Text(json!({"control":"arm","nonce":1}).to_string()))?;
                while started.elapsed()<Duration::from_millis(500) {
                    self.socket.get_mut().set_read_timeout(Some(Duration::from_millis(500).saturating_sub(started.elapsed())))?;
                    if let tungstenite::Message::Text(text)=self.socket.read()? {
                        let reply: Value=serde_json::from_str(&text)?;
                        if reply["control"]=="busy" {return Err("another client owns motion control; motion not sent".into());}
                        if reply["control"]=="armed" {self.session.arm(&reply)?;break;}
                    }
                }
                if self.session.token==0 {return Err("control session not armed; motion not sent".into());}
            }
            command=self.session.wrap(c);
        }
        let c=&command;
        self.socket.send(tungstenite::Message::Text(encoded(c)?))?;
        Ok(())
    }
    fn exchange(&mut self, c: &Value, timeout: Duration) -> Result<Value> {
        self.send(c)?;
        let end = Instant::now() + timeout;
        while Instant::now() < end {
            self.socket
                .get_mut()
                .set_read_timeout(Some(end.saturating_duration_since(Instant::now())))?;
            match self.socket.read()? {
                tungstenite::Message::Text(text) if text.len() <= 8192 => {
                    if let Ok(v) = serde_json::from_str::<Value>(&text) {
                        if v["control"]=="rejected" {self.session.token=0;return Err("control rejected; motion not retried".into());}
                        if v["rid"] == c["rid"] {
                            return checked(v);
                        }
                    }
                }
                tungstenite::Message::Close(_) => return Err("WebSocket closed".into()),
                _ => {}
            }
        }
        Err("WebSocket result timed out".into())
    }
}

#[derive(Clone, Debug)]
pub struct CanFrame {
    pub id: u32,
    pub data: Vec<u8>,
}
pub trait CanBus {
    fn send(&mut self, frame: &CanFrame) -> Result<()>;
    /// Only CAN 2.0A standard, non-RTR, non-error classic CAN frames may be returned.
    fn receive(&mut self, timeout: Duration) -> Result<Option<CanFrame>>;
}

pub fn can_encode(c: &Value, node: u8) -> Result<CanFrame> {
    if !(1..=127).contains(&node) {
        return Err("CAN node must be 1..127".into());
    }
    let t = c["T"].as_u64().ok_or("missing T")?;
    let mut op = match t {
        400 => 13,
        740 => 14,
        _ => t.checked_sub(800).ok_or("unsupported CAN command")? as u32,
    };
    let mut d = vec![0u8; 8];
    d[0] = c["rid"].as_u64().unwrap_or(0) as u8;
    match t {
        400 if c["mode"]==0 && c["runtime"]==true => {}
        740 | 800 | 808 | 810 => {}
        801 | 811 => {
            d[2] = c[if t == 801 { "enable" } else { "hold" }]
                .as_bool()
                .ok_or("boolean required")? as u8;
        }
        802..=806 => {
            let (a, b) = match t {
                802 => (number(c, "left")? * 100., number(c, "right")? * 100.),
                803 => (number(c, "left")? * 1000., number(c, "right")? * 1000.),
                804 => (number(c, "v")? * 1000., number(c, "w")? * 1000.),
                805 => (number(c, "distance")? * 1000., number(c, "speed")? * 1000.),
                _ => (number(c, "degrees")? * 100., number(c, "speed")? * 1000.),
            };
            finite(a.round(), -32768., 32767.)?;
            finite(b.round(), -32768., 32767.)?;
            d[2..4].copy_from_slice(&(a.round() as i16).to_le_bytes());
            d[4..6].copy_from_slice(&(b.round() as i16).to_le_bytes());
            let accel = number(c, "accel_mps2")?;
            finite(accel, 0.01, 2.54)?;
            d[6] = (accel * 100.).round() as u8;
            d[7] = 0x80 | c["soft_stop"].as_bool().unwrap_or(true) as u8;
        }
        807 => {
            let v = number(c, "brightness")?;
            finite(v, 0., 1.)?;
            d[2..4].copy_from_slice(&((v * 1000.).round() as u16).to_le_bytes());
        }
        809 => {
            for key in c.as_object().ok_or("object required")?.keys() {
                if !["T", "rid", "reliable", "timeout_ms"].contains(&key.as_str()) {
                    return Err("CAN configuration supports timeout_ms only".into());
                }
            }
            let ms = c["timeout_ms"].as_u64().ok_or("integer timeout required")?;
            if !(100..=60000).contains(&ms) {
                return Err("timeout out of range".into());
            }
            op = 12;
            d[2..4].copy_from_slice(&(ms as u16).to_le_bytes());
        }
        _ => return Err("unsupported CAN command".into()),
    }
    d[1] = op as u8 | if c["reliable"].as_bool().unwrap_or(true) { 0x80 } else { 0 };
    Ok(CanFrame { id: 0x600 | node as u32, data: d })
}

pub struct CanTransport<B: CanBus> {
    pub bus: B,
    node: u8,
}
impl<B: CanBus> CanTransport<B> {
    pub fn new(bus: B, node: u8) -> Result<Self> {
        can_encode(&json!({"T":808}), node)?;
        Ok(Self { bus, node })
    }
}
impl<B: CanBus> Transport for CanTransport<B> {
    fn send(&mut self, c: &Value) -> Result<()> {
        self.bus.send(&can_encode(c, self.node)?)
    }
    fn exchange(&mut self, c: &Value, timeout: Duration) -> Result<Value> {
        let frame = can_encode(c, self.node)?;
        let op = frame.data[1] & 0x7f;
        self.bus.send(&frame)?;
        let seq = c["rid"].as_u64().unwrap_or(0) as u8;
        let end = Instant::now() + timeout;
        let has_parts = matches!(c["T"].as_u64(), Some(740 | 808));
        let mut ack = false;
        let mut parts: [Option<Vec<u8>>; 3] = [None, None, None];
        while Instant::now() < end {
            let Some(f) = self
                .bus
                .receive(end.saturating_duration_since(Instant::now()))?
            else {
                break;
            };
            if f.id > 0x7ff || f.data.len() < 3 || f.data.len() > 8 || f.data[0] != seq || f.data[1] != op {
                continue;
            }
            if f.id == (0x580 | self.node as u32) && f.data.len() == 3 {
                if f.data[2] != 0 {
                    return Err("CAN command rejected".into());
                }
                ack = true;
            } else if has_parts && f.data.len() == 8 {
                for (i, part) in parts.iter_mut().enumerate() {
                    if f.id == ((0x180 + i as u32 * 0x100) | self.node as u32) {
                        *part = Some(f.data.clone());
                    }
                }
            }
            if ack && !has_parts {
                return Ok(json!({"T":c["T"],"ok":true}));
            }
            if ack && parts.iter().all(Option::is_some) {
                let (a, b, d) = (
                    parts[0].as_ref().unwrap(),
                    parts[1].as_ref().unwrap(),
                    parts[2].as_ref().unwrap(),
                );
                if c["T"] == 740 {
                    let age = u16::from_le_bytes([a[3], a[4]]);
                    let valid = (a[2] & 2) != 0;
                    let vector = |frame: &[u8], scale: f64| {
                        [2, 4, 6].map(|i| i16::from_le_bytes([frame[i], frame[i + 1]]) as f64 / scale)
                    };
                    return Ok(json!({
                        "T": 740, "ok": true, "present": (a[2] & 1) != 0, "valid": valid,
                        "sample_age_ms": (age != u16::MAX).then_some(age),
                        "address": (a[7] != 0).then_some(a[7]),
                        "temperature_c": valid.then(|| i16::from_le_bytes([a[5], a[6]]) as f64 / 256.),
                        "accel_g": valid.then(|| vector(b, 4096.)),
                        "gyro_dps": valid.then(|| vector(d, 64.)),
                    }));
                }
                let wheels:Vec<_>=(0..2).map(|i|json!({"id":([42,41][i]),"valid":a[4+i]!=0,"mps":i16::from_le_bytes([b[2+2*i],b[3+2*i]]) as f64/1000.,"status":b[6+i],"current_raw":i16::from_le_bytes([d[2+2*i],d[3+2*i]]),"current_valid":d[6+i]!=0,"voltage":if i==0{Some(a[6] as f64/10.)}else{None}})).collect();
                return Ok(
                    json!({"T":808,"ok":true,"ready":a[2]!=0,"enabled":a[3]!=0,"led":a[7] as f64/100.,"wheels":wheels}),
                );
            }
        }
        Err("CAN result incomplete; no retry was sent".into())
    }
}

/// Cross-platform LAWICEL/SLCAN USB adapter. S6 selects 500 kbit/s.
pub struct Slcan {
    port: Box<dyn serialport::SerialPort>,
    line: Vec<u8>,
}
impl Slcan {
    pub fn open(port: &str, baud: u32) -> Result<Self> {
        let mut p = serialport::new(port, baud)
            .timeout(Duration::from_millis(20))
            .open()?;
        p.write_all(b"C\rS6\rO\r")?;
        Ok(Self {
            port: p,
            line: Vec::new(),
        })
    }
}
impl CanBus for Slcan {
    fn send(&mut self, f: &CanFrame) -> Result<()> {
        if f.id > 0x7ff || f.data.len() > 8 {
            return Err("invalid CAN frame".into());
        }
        let mut s = format!("t{:03X}{:X}", f.id, f.data.len());
        for b in &f.data {
            s.push_str(&format!("{b:02X}"));
        }
        s.push('\r');
        self.port.write_all(s.as_bytes())?;
        Ok(())
    }
    fn receive(&mut self, timeout: Duration) -> Result<Option<CanFrame>> {
        let end = Instant::now() + timeout;
        while Instant::now() < end {
            let mut b = [0];
            match self.port.read(&mut b) {
                Ok(0) => continue,
                Err(e) if e.kind() == std::io::ErrorKind::TimedOut => continue,
                Err(e) => return Err(e.into()),
                Ok(_) => {}
            }
            if b[0] == 7 {
                return Err("SLCAN adapter reported an error".into());
            }
            if b[0] == b'\r' {
                let s = String::from_utf8_lossy(&self.line).to_string();
                self.line.clear();
                if s.is_ascii() && s.starts_with('t') && s.len() >= 5 {
                    if let (Ok(id), Ok(n)) = (
                        u32::from_str_radix(&s[1..4], 16),
                        usize::from_str_radix(&s[4..5], 16),
                    ) {
                        if id <= 0x7ff && n <= 8 && (s.len() == 5 + n * 2 || s.len() == 9 + n * 2) {
                            let data = (0..n)
                                .map(|i| u8::from_str_radix(&s[5 + i * 2..7 + i * 2], 16))
                                .collect::<std::result::Result<Vec<_>, _>>();
                            if let Ok(data) = data {
                                return Ok(Some(CanFrame { id, data }));
                            }
                        }
                    }
                }
            } else if self.line.len() < 128 {
                self.line.push(b[0]);
            } else {
                self.line.clear();
            }
        }
        Ok(None)
    }
}

#[cfg(target_os = "linux")]
pub struct SocketCan(socketcan::CanSocket);
#[cfg(target_os = "linux")]
impl SocketCan {
    pub fn open(interface: &str) -> Result<Self> {
        use socketcan::Socket;
        Ok(Self(socketcan::CanSocket::open(interface)?))
    }
}
#[cfg(target_os = "linux")]
impl CanBus for SocketCan {
    fn send(&mut self, f: &CanFrame) -> Result<()> {
        use socketcan::{EmbeddedFrame, Socket};
        if f.id > 0x7ff { return Err("invalid standard CAN ID".into()); }
        let id = socketcan::StandardId::new(f.id as u16).ok_or("invalid ID")?;
        let frame = socketcan::CanFrame::new(id, &f.data).ok_or("invalid frame")?;
        self.0.set_write_timeout(Duration::from_millis(500))?;
        self.0.write_frame(&frame)?;
        Ok(())
    }
    fn receive(&mut self, timeout: Duration) -> Result<Option<CanFrame>> {
        use socketcan::{EmbeddedFrame, Frame, Socket};
        let end = Instant::now() + timeout;
        while Instant::now() < end {
            self.0
                .set_read_timeout(end.saturating_duration_since(Instant::now()))?;
            match self.0.read_frame() {
                Ok(f) if !f.is_extended() && !f.is_remote_frame() && !f.is_error_frame() => {
                    return Ok(Some(CanFrame {
                        id: f.raw_id(),
                        data: f.data().to_vec(),
                    }))
                }
                Ok(_) => continue,
                Err(e)
                    if [std::io::ErrorKind::TimedOut, std::io::ErrorKind::WouldBlock]
                        .contains(&e.kind()) =>
                {
                    return Ok(None)
                }
                Err(e) => return Err(e.into()),
            }
        }
        Ok(None)
    }
}

pub struct Client<T: Transport> {
    pub transport: T,
    seq: u32,
    pub timeout: Duration,
}
impl<T: Transport> Client<T> {
    pub fn new(transport: T) -> Self {
        Self {
            transport,
            seq: SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap_or_default()
                .subsec_nanos(),
            timeout: Duration::from_secs(1),
        }
    }
    pub fn request(&mut self, mut c: Value) -> Result<Value> {
        if !c.is_object() {
            return Err("command must be an object".into());
        }
        self.seq = self.seq.wrapping_add(1);
        c["rid"] = json!(self.seq);
        c["reliable"] = json!(true);
        self.transport.exchange(&c, self.timeout)
    }
    /// Disable Wi-Fi and ESP-NOW until reboot; use USB or CAN.
    pub fn disable_wifi(&mut self) -> Result<Value> {
        self.request(json!({"T":400,"mode":0,"runtime":true}))
    }
    pub fn status(&mut self) -> Result<Value> {
        self.request(json!({"T":808}))
    }
    /// Read the optional IMU. On CAN, `valid` reports sample availability.
    pub fn imu(&mut self) -> Result<Value> {
        self.request(json!({"T":740}))
    }
    pub fn heartbeat(&mut self) -> Result<Value> {
        self.request(json!({"T":810}))
    }
    pub fn stop(&mut self) -> Result<()> {
        self.transport.send(&json!({"T":800}))
    }
    pub fn twist(&mut self, v: f64, w: f64, accel: f64, soft_stop: bool) -> Result<Value> {
        finite(v, -MAX_SPEED, MAX_SPEED)?;
        finite(w, -2. * MAX_SPEED / TRACK, 2. * MAX_SPEED / TRACK)?;
        finite(accel, 0.01, 5.)?;
        if (v - w * TRACK / 2.).abs().max((v + w * TRACK / 2.).abs()) > MAX_SPEED + 1e-9 {
            return Err("combined wheel speed exceeds 0.50 m/s".into());
        }
        self.request(json!({"T":804,"v":v,"w":w,"accel_mps2":accel,"soft_stop":soft_stop}))
    }
    pub fn wheels(&mut self, left: f64, right: f64, accel: f64, soft_stop: bool) -> Result<Value> {
        finite(left, -MAX_SPEED, MAX_SPEED)?;
        finite(right, -MAX_SPEED, MAX_SPEED)?;
        finite(accel, 0.01, 5.)?;
        self.request(
            json!({"T":803,"left":left,"right":right,"accel_mps2":accel,"soft_stop":soft_stop}),
        )
    }
    pub fn move_distance(&mut self, distance: f64, speed: f64, accel: f64) -> Result<Value> {
        finite(distance, -100., 100.)?;
        finite(speed, 0.005, MAX_SPEED)?;
        finite(accel, 0.01, 5.)?;
        self.request(json!({"T":805,"distance":distance,"speed":speed,"accel_mps2":accel}))
    }
    pub fn turn(&mut self, degrees: f64, speed: f64, accel: f64) -> Result<Value> {
        finite(degrees, -36000., 36000.)?;
        finite(speed, 0.005, MAX_SPEED)?;
        finite(accel, 0.01, 5.)?;
        self.request(json!({"T":806,"degrees":degrees,"speed":speed,"accel_mps2":accel}))
    }
    pub fn hill_hold(&mut self, hold: bool) -> Result<Value> {
        self.request(json!({"T":811,"hold":hold}))
    }
    pub fn light(&mut self, brightness: f64) -> Result<Value> {
        finite(brightness, 0., 1.)?;
        self.request(json!({"T":807,"brightness":brightness}))
    }
    pub fn set_timeout(&mut self, ms: u16) -> Result<Value> {
        if !(100..=60000).contains(&ms) {
            return Err("timeout must be 100..60000 ms".into());
        }
        self.request(json!({"T":809,"timeout_ms":ms}))
    }
    /// Always requests a hard stop on normal completion or an operation error.
    pub fn drive_for(&mut self, v: f64, w: f64, accel: f64, duration: Duration) -> Result<()> {
        if duration.is_zero() || duration > Duration::from_secs(60) {
            return Err("duration must be 0..60 seconds".into());
        }
        let end = Instant::now() + duration;
        let result: Result<()> = (|| {
            while Instant::now() < end {
                self.twist(v, w, accel, true)?;
                std::thread::sleep(
                    Duration::from_millis(100).min(end.saturating_duration_since(Instant::now())),
                );
            }
            Ok(())
        })();
        let stopped = self.stop();
        result.and(stopped)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    struct Fake(Vec<Value>);
    impl Transport for Fake {
        fn send(&mut self, c: &Value) -> Result<()> {
            self.0.push(c.clone());
            Ok(())
        }
        fn exchange(&mut self, c: &Value, _: Duration) -> Result<Value> {
            self.send(c)?;
            Ok(json!({"ok":true}))
        }
    }
    #[test]
    fn web_session_reply_clock_and_sequence() {
        let mut session=WebSession::new();
        session.started=Instant::now()-Duration::from_secs(10);
        session.arm(&json!({"session":7,"now":1000,"seq":9})).unwrap();
        assert!(session.started.elapsed()<Duration::from_secs(1));
        let command=session.wrap(&json!({"T":810}));
        assert_eq!(command["seq"],10);
        assert_eq!(command["session"],7);
    }
    #[test]
    fn speed_validation() {
        let mut c = Client::new(Fake(vec![]));
        assert!(c.twist(0.501, 0., 0.2, true).is_err());
        assert!(c.twist(0.5, 0., 0.2, true).is_ok());
        assert!(c.twist(0.45, 1., 0.2, true).is_err());
        assert!(c.twist(f64::NAN, 0., 0.2, true).is_err());
        assert!(c.twist(0.1, 0., 0.2, true).is_ok());
        assert_eq!(c.transport.0.len(), 2);
    }
    #[test]
    fn can_bytes() {
        let f = can_encode(
            &json!({"T":804,"v":0.1,"w":0,"accel_mps2":0.2,"rid":42,"soft_stop":true}),
            1,
        )
        .unwrap();
        assert_eq!(f.id, 0x601);
        assert_eq!(f.data, vec![42, 132, 100, 0, 0, 0, 20, 129]);
        assert!(can_encode(&json!({"T":804,"v":0.1,"w":0,"accel_mps2":5}), 1).is_err());
    }
    struct Bus(std::collections::VecDeque<CanFrame>);
    impl CanBus for Bus {
        fn send(&mut self, _: &CanFrame) -> Result<()> {
            Ok(())
        }
        fn receive(&mut self, _: Duration) -> Result<Option<CanFrame>> {
            Ok(self.0.pop_front())
        }
    }
    #[test]
    fn can_status_out_of_order() {
        let frames = vec![
            CanFrame {
                id: 0x381,
                data: vec![42, 8, 123, 0, 255, 255, 1, 1],
            },
            CanFrame {
                id: 0x581,
                data: vec![41, 8, 1],
            },
            CanFrame {
                id: 0x582,
                data: vec![42, 8, 1],
            },
            CanFrame {
                id: 0x581,
                data: vec![42, 8, 0],
            },
            CanFrame {
                id: 0x281,
                data: vec![42, 8, 100, 0, 156, 255, 0, 0],
            },
            CanFrame {
                id: 0x181,
                data: vec![42, 8, 1, 1, 1, 1, 200, 0],
            },
        ];
        let mut transport = CanTransport::new(Bus(frames.into()), 1).unwrap();
        let state = transport
            .exchange(&json!({"T":808,"rid":42}), Duration::from_secs(1))
            .unwrap();
        assert_eq!(state["wheels"][0]["current_raw"], 123);
        assert_eq!(state["wheels"][1]["current_raw"], -1);
        assert_eq!(state["wheels"][1]["mps"], -0.1);
        assert!(transport
            .exchange(&json!({"T":808,"rid":43}), Duration::from_secs(1))
            .is_err());
    }
    #[test]
    fn can_timeout_and_negative_encoding() {
        let f = can_encode(&json!({"T":809,"timeout_ms":3000,"rid":43}), 1).unwrap();
        assert_eq!(f.id, 0x601);
        assert_eq!(&f.data[2..4], &[184, 11]);
        let f = can_encode(
            &json!({"T":803,"left":-0.1,"right":0.1,"accel_mps2":0.2}),
            1,
        )
        .unwrap();
        assert_eq!(&f.data[2..6], &[156, 255, 100, 0]);
        assert!(can_encode(&json!({"T":809,"timeout_ms":3000,"max_speed":0.3}), 1).is_err());
    }
    #[test]
    fn can_imu_out_of_order() {
        let request = json!({"T":740,"rid":42});
        let frame = can_encode(&request, 127).unwrap();
        assert_eq!(frame.id, 0x67f);
        assert_eq!(frame.data, vec![42, 0x8e, 0, 0, 0, 0, 0, 0]);
        let frames = [
            (0x3ff, vec![42, 14, 0x20, 0xff, 0, 0, 0x80, 0]),
            (0x5ff, vec![42, 14, 0]),
            (0x1ff, vec![42, 14, 3, 7, 0, 0x80, 0xfd, 107]),
            (0x2ff, vec![42, 14, 0, 0xfc, 0, 0, 0, 0x10]),
        ];
        let mut transport = CanTransport::new(
            Bus(frames.into_iter().map(|(id, data)| CanFrame { id, data }).collect()), 127,
        ).unwrap();
        let imu = transport.exchange(&request, Duration::from_secs(1)).unwrap();
        assert_eq!(imu["accel_g"], json!([-0.25, 0., 1.]));
        assert_eq!(imu["gyro_dps"], json!([-3.5, 0., 2.]));
        assert_eq!(imu["temperature_c"], -2.5);
        assert_eq!(imu["sample_age_ms"], 7);
        assert_eq!(imu["valid"], true);
    }
    #[test]
    fn helper_stops_after_transport_error() {
        struct Failing(Vec<Value>);
        impl Transport for Failing {
            fn send(&mut self, c: &Value) -> Result<()> {
                self.0.push(c.clone());
                Ok(())
            }
            fn exchange(&mut self, _: &Value, _: Duration) -> Result<Value> {
                Err("disconnected".into())
            }
        }
        let mut c = Client::new(Failing(vec![]));
        assert!(c
            .drive_for(0.03, 0., 0.2, Duration::from_millis(100))
            .is_err());
        assert_eq!(c.transport.0.last().unwrap()["T"], 800);
    }
}
