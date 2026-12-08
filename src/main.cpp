#include "UsbOutput.h"
// for PlatformIO. This is the main file of the project.
// This file is the entry point of the program.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <esp_system.h>
#include "sbus.h"
#include "USB.h"
#include "USBCDC.h"
#include <atomic>
#include "CommandLineBuffer.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "Config.h"
#include "DualSlot.h"
#include "IdleDisplayPolicy.h"
#include "LyoD42.h"
#include "jointsCtrl.h"
#include "FilesCtrl.h"
#include "ScreenCtrl.h"
#include "Wireless.h"
#include "BusDevices.h"
#include "MissionStorage.h"
#include "BootSettings.h"
#include "WifiSettings.h"
#include "SyncCommandValidation.h"
#ifdef DEV_TYPE_LINKARM_LT
#include "Arm_page.h"
#else
#include "Web_page.h"
#endif

DualSlot commandSlots;
portMUX_TYPE commandMux=portMUX_INITIALIZER_UNLOCKED;
std::atomic<bool> ingressReady{false};
thread_local bool replayingBoot=false;
thread_local uint32_t commandReceived=0;
thread_local bool commandTimestampValid=false;
JsonDocument jsonFeedback;
String outputString;
JointsCtrl jointsCtrl;
FilesCtrl filesCtrl;
ScreenCtrl screenCtrl;
Wireless wireless;
BusDevices busDevices;
std::mutex bootSettingsMutex;
bool saveBootSetting(const String& line) {
  std::lock_guard<std::mutex> lock(bootSettingsMutex);
  return filesCtrl.checkReplaceStep("boot",line);
}
bool saveBootDocument(const JsonDocument& config) {
  if(replayingBoot)return true;
  String line;serializeJson(config,line);return saveBootSetting(line);
}
bool bootRestoreOk=false,bootWifiApplied=false;
bool applyWifiSettings(const JsonDocument& in,JsonDocument& out,bool persist) {
  out["T"]=400;
  const int mode=in["mode"]|-1;
  String ap=in["ap_ssid"]|"",pass=in["ap_password"]|"";
  String ssid=in["sta_ssid"]|"",password=in["sta_password"]|"";
  const int channel=1; // Legacy channel is deliberately ignored.
  if(!validWifiSettings(in)) {
    out["ok"]=false;out["error"]="invalid_wifi_settings";return false;
  }
  JsonDocument config;config["T"]=400;config["mode"]=mode;config["ap_ssid"]=ap;config["ap_password"]=pass;
  config["sta_ssid"]=ssid;config["sta_password"]=password;
  if(in["runtime"]==true)persist=false;
  if(persist && !saveBootDocument(config)){out["ok"]=false;out["error"]="wifi_config_save_failed_settings_unchanged";return false;}
  if(persist)out["saved"]=true;
  if(mode==1 && !replayingBoot && persist) {out["ok"]=true;out["reboot_required"]=true;return true;}
  if(mode==0)WebControl::revoke();
  const bool applied=wireless.setWifiMode(mode,ap,pass,channel,ssid,password);
  out["ok"]=applied;
  if(!applied)out["error"]="wifi_request_queue_unavailable";
  out["sta_state"]=wireless.getSTAState();out["sta_ip"]=wireless.getSTAIP();
  return out["ok"].as<bool>();
}
bool applyMessageOutputs(const JsonDocument& in,JsonDocument& out,bool persist) {
  out["T"]=604;
  JsonDocument config;config["T"]=604;
  for(const char* key:{"echo","uart","usb"}) {
    if(!in[key].is<bool>()&&(!in[key].is<int>()||in[key].as<int>()<0||in[key].as<int>()>1)) {
      out["ok"]=false;out["error"]="message_outputs_must_be_0_or_1";return false;
    }
    config[key]=in[key].as<int>();
  }
  if(persist&&!saveBootDocument(config)){out["ok"]=false;out["error"]="boot_save_failed_settings_unchanged";return false;}
  echoMsgFlag=config["echo"];uartMsgFlag=config["uart"];usbMsgFlag=config["usb"];
  out["ok"]=true;if(persist)out["saved"]=true;return true;
}
void exportBootSettings(const JsonDocument& in,JsonDocument& out) {
  std::lock_guard<std::mutex> lock(bootSettingsMutex);
  out["T"]=421;out["ok"]=false;
  int offset=in["offset"]|0;
  if(offset<0) {out["error"]="invalid_offset";return;}
  MissionStorage storage;std::string data;
  if(!storage.read("/boot.mission",data)){out["error"]="boot_read_failed";return;}
  auto settings=out["settings"].to<JsonArray>();int index=0,count=0;
  auto lines=MissionApi::lines(data);
  for(size_t i=1;i<lines.size();++i) {
    JsonDocument d;if(deserializeJson(d,lines[i])||!BootSettings::portable(d["T"]|-1))continue;
    if(index++<offset)continue;
    if(count++==6){out["next"]=offset+6;break;}
    d.remove("rid");d.remove("reliable");settings.add(d.as<JsonObjectConst>());
  }
  out["ok"]=true;
}
SemaphoreHandle_t resultMutex;
String latestResult = "{}";

#define CMD_MAX_LEN 256
// Descriptors refer to bytes already queued by USBCDC. RX, loss and disconnect
// markers travel in FIFO order. Only usbRxTask consumes the driver's byte queue.
enum class UsbRxKind : uint8_t { data, loss, disconnect };
struct UsbRxEvent { UsbRxKind kind; size_t length; uint32_t received; };
QueueHandle_t usbRxEvents = nullptr;
std::atomic<uint32_t> usbRxLostBytes{0};
void usbRxTask(void*);
uint32_t bootId;
void addRxHealth(JsonDocument& out) {
  out["boot_id"] = bootId;
  out["uptime_ms"] = millis();
  out["reset_reason"] = int(esp_reset_reason());
  out["usb_rx_lost_bytes"] = usbRxLostBytes.load();
}

std::atomic<bool> breakloop{false};
std::atomic<bool> missionRunning{false};
std::atomic_flag missionGate = ATOMIC_FLAG_INIT;
MissionStorage missionStorage;
struct MissionGuard {
  bool acquired = !missionGate.test_and_set();
  ~MissionGuard() { if (acquired) missionGate.clear(); }
};
struct MissionRunState {
  MissionRunState() { missionRunning.store(true); }
  ~MissionRunState() { missionRunning.store(false); }
};
unsigned long tuneStartTime;
int* jointFeedback;

int espNowPacket[4] = {0, 0, 0, 0};
int jointsZeroPos[JOINTS_NUM] = {511, 511, 511, 511};
int jointsCurrentPos[JOINTS_NUM];
int jointsRelativesSteps[JOINTS_NUM];
double jointFBRads[JOINTS_NUM];
int jointFBTorques[JOINTS_NUM];
double jointsGoalBuffer[JOINTS_NUM];
double xyzgIKFeedback[JOINTS_NUM + 1];
double rbzgIKFeedback[JOINTS_NUM + 1];
double xyzgIK[JOINTS_NUM + 1];
double rbzgIK[JOINTS_NUM + 1];

void jsonCmdReceiveHandler(const JsonDocument& jsonCmdInput);
void addJsonCmd2Queue(const char* jsonString);
bool submitJsonCommand(const char* jsonString);
bool enqueueParsedCommand(JsonDocument& command, const char* jsonString, uint32_t received);
void usbCdcEvent(void*, esp_event_base_t, int32_t, void*);
void relativeStepsCtrl(int j0, int j1, int j2, int j3);
void runMission(String missionName, int intervalTime, int loopTimes);

unsigned long startTime;
unsigned long endTime;

#ifdef UART0_AS_SBUS
bfs::SbusRx sbus(&Serial0, 44, 43, true);
bfs::SbusData sbusData;
#endif

void msg(String msgStr, bool newLine = true) {
#ifndef UART0_AS_SBUS
  if (uartMsgFlag) {
    if (newLine) {
      Serial0.println(msgStr);
    } else {
      Serial0.print(msgStr);
    }
  }
#endif
  if (usbMsgFlag) {
    if (newLine) {
      usbOutput.println(msgStr);
    } else {
      usbOutput.print(msgStr);
    }
  }
}

void getMsgStatus() {
  JsonDocument jsonFeedback;
  String outputString;
  jsonFeedback.clear();
  jsonFeedback["T"] = CMD_SET_MSG_OUTPUT;
  jsonFeedback["echo"] = echoMsgFlag;
  jsonFeedback["uart"] = uartMsgFlag;
  jsonFeedback["usb"]  = usbMsgFlag;
  serializeJson(jsonFeedback, outputString);
  msg(outputString);
}

bool restoreBootSettings() {
  MissionStorage storage;std::string data;
  if(!storage.read(BootSettings::path,data))return false;
  bool valid=false,wifiApplied=false;auto plan=BootSettings::restorePlan(data,valid);
  replayingBoot=true;
  for(const auto& line:plan) {
    JsonDocument in,out;deserializeJson(in,line);int t=in["T"];
    bool ok=false;
    if(t==400){ok=applyWifiSettings(in,out,false);wifiApplied=ok;}
    else if(t==809){chassis.handle(in,out,millis());ok=out["ok"]==true;}
    else if(t==IMU_LEVEL){busDevices.handle(in,out,true);ok=out["ok"]==true;}
    else if(t==604)ok=applyMessageOutputs(in,out,false);
    else if(t==410){wireless.espnowInit(in["longrange"]|false);ok=true;}
    else ok=wireless.command(in,out);
    if(!ok){valid=false;msg("boot setting restore failed: T"+String(t));}
  }
  replayingBoot=false;
  if(!valid) {
    JsonDocument off,out;off["T"]=416;off["enable"]=false;
    wireless.command(off,out); // Corrupt/incomplete startup settings never enable remote control.
  }
  bootWifiApplied=wifiApplied;
  return valid&&wifiApplied;
}

void espNowReceiveNotice(bool flash) { if(flash) chassis.receiveNotice(); }

void buttonBuzzer() {} // GPIO21 belongs exclusively to the Lyo-D42 spotlight.

#include "ButtonUI.h"

// websocket & http
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
WebControl::Owner webOwner;
constexpr uint32_t httpClientId=UINT32_MAX;
WebControl::Sequence webSequence; // AsyncTCP serializes websocket callbacks.
bool submitWebCommand(JsonDocument& cmd, uint32_t client, const char** rejection=nullptr) {
  const auto reject=[&](const char* reason){if(rejection)*rejection=reason;++WebControl::dropped;return false;};
  const int t=cmd["T"]|-1;
  cmd.remove("_can");cmd.remove("_web");
  if(WebControl::motion(t)) {
    if(webOwner.id!=(client?client:httpClientId) || !cmd["session"].is<uint32_t>() || cmd["session"].as<uint32_t>()!=WebControl::epoch.load())return reject("session");
    if(!cmd["seq"].is<uint32_t>() || !cmd["stamp"].is<uint32_t>() ||
       !webSequence.accept(cmd["session"],cmd["seq"],cmd["stamp"],millis()))return reject("stale");
    webOwner.last=millis();
    cmd["_web"]=cmd["session"];cmd["_web_at"]=cmd["stamp"];cmd["reliable"]=!(t==802||t==803||t==804||t==810);
  }
  cmd.remove("session");cmd.remove("seq");cmd.remove("stamp");
  char text[256];if(measureJson(cmd)>=sizeof(text))return false;serializeJson(cmd,text,sizeof(text));return enqueueParsedCommand(cmd,text,millis());
}

#include "Can.h"

void handleWsEvent(AsyncWebSocket *server, AsyncWebSocketClient *client,
                   AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    if(server->count()>4){client->close(1008,"Too many pages");return;}
    client->keepAlivePeriod(2); // Transport liveness never renews motion heartbeat.
    JsonDocument jsonFeedback;
    String outputString;
    // feedback after connection
    jsonFeedback.clear();
    jsonFeedback["type"] = "hello";
    jsonFeedback["id"]   = client->id();
    jsonFeedback["msg"]  = "connected";
    serializeJson(jsonFeedback, outputString);
    client->text(outputString);
  }
  else if(type==WS_EVT_DISCONNECT) {
    webOwner.release(client->id());
  }
  else if (type == WS_EVT_DATA) {
    AwsFrameInfo *info = (AwsFrameInfo *)arg;
    if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
      if (len == 0 || len >= CMD_MAX_LEN || memchr(data, '\0', len)) return;
      char cmdBuffer[CMD_MAX_LEN] = {};
      memcpy(cmdBuffer, data, len);
      JsonDocument cmd;if(deserializeJson(cmd,cmdBuffer))return;
      if(cmd["control"]=="ping") {
        JsonDocument pong;pong["control"]="pong";pong["now"]=millis();
        if(cmd["nonce"].is<uint32_t>())pong["nonce"]=cmd["nonce"];
        String text;serializeJson(pong,text);client->text(text);return;
      }
      if(cmd["control"]=="release") {
        if(cmd["session"]==WebControl::epoch.load())webOwner.release(client->id());return;
      }
      if(cmd["control"]=="arm") {
        if(!webOwner.claim(client->id(),millis())){
          JsonDocument busy;busy["control"]="busy";busy["nonce"]=cmd["nonce"];
          String text;serializeJson(busy,text);client->text(text);return;
        }
        JsonDocument reply;reply["control"]="armed";reply["session"]=WebControl::epoch.load();reply["seq"]=webSequence.token==WebControl::epoch.load()?webSequence.last:0;reply["now"]=millis();reply["nonce"]=cmd["nonce"];
        String text;serializeJson(reply,text);client->text(text);return;
      }
      const uint32_t token=cmd["session"]|0U;
      const char* reason="queue";
      if(!submitWebCommand(cmd,client->id(),&reason)){
        JsonDocument reply;reply["control"]="rejected";reply["session"]=token;reply["reason"]=reason;
        String text;serializeJson(reply,text);client->text(text);return;
      }
    }
  }
}

// Only the latest executed result is retained, just like the command mailbox.
void publishResult(const JsonDocument& result) {
  String payload;
  serializeJson(result, payload);
  xSemaphoreTake(resultMutex, portMAX_DELAY);
  if(result["rid"].is<uint32_t>()) latestResult = payload;
  xSemaphoreGive(resultMutex);
  if (payload.length() <= 4096 && ws.availableForWriteAll()) ws.textAll(payload);
  msg(payload);
}

// auto push telemetry
unsigned int baudrate;
String sta_ip;
String ap_ip;
String mac_addr;
uint32_t lastTick = 0;
void pushTelemetry() {
  JsonDocument jsonFeedback;String outputString;
  if (millis() - lastTick >= FB_INTERVAL_MS) {
    lastTick = millis();
    if (ws.count() > 0) {
      jsonFeedback.clear();
      jsonFeedback["T"]   = 50;
      jsonFeedback["baud"]   = baudrate;
      jsonFeedback["sta"]   = wireless.getSTAIP();
      jsonFeedback["ap"]   = ap_ip;
      jsonFeedback["mac"]   = mac_addr;

      if (WiFi.status() == WL_CONNECTED) {
        jsonFeedback["ssid"] = WiFi.SSID();
      } else {
        jsonFeedback["ssid"] = "Disconnected";
      }
      jsonFeedback["uptime"] = (uint32_t)(millis()/1000);
      serializeJson(jsonFeedback, outputString);
      if (outputString.length() <= 4096 && ws.availableForWriteAll()) ws.textAll(outputString);
    }
  }
}

void setupHttpRoutes() {
  server.on("/api/control/claim",HTTP_POST,[](AsyncWebServerRequest* req){
    webOwner.expire(millis());
    if(webOwner.id || !webOwner.claim(httpClientId,millis())){req->send(409,"application/json","{\"error\":\"control busy\"}");return;}
    JsonDocument reply;reply["session"]=webOwner.token;reply["now"]=millis();
    String body;serializeJson(reply,body);req->send(200,"application/json",body);
  });
#ifndef DEV_TYPE_LINKARM_LT
  server.on("/legacy", HTTP_GET, [](AsyncWebServerRequest *req){
    req->redirect("/#json");
  });
#endif
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *req){
    req->send(200, "text/html; charset=utf-8", INDEX_HTML);
  });

  // CORS
  DefaultHeaders::Instance().addHeader("Access-Control-Allow-Origin", "*");
  DefaultHeaders::Instance().addHeader("Access-Control-Allow-Headers", "Content-Type");
  DefaultHeaders::Instance().addHeader("Access-Control-Allow-Methods", "GET,POST,OPTIONS");

  // device info：GET /api/info
  server.on("/api/boot-config", HTTP_GET, [](AsyncWebServerRequest *req) {
    JsonDocument in,out;in["T"]=421;
    if(req->hasParam("offset"))in["offset"]=atoi(req->getParam("offset")->value().c_str());
    exportBootSettings(in,out);String body;serializeJson(out,body);req->send(200,"application/json",body);
  });
  server.on("/api/espnow", HTTP_GET, [](AsyncWebServerRequest *req) {
    JsonDocument in,out;in["T"]=420;
    if(req->hasParam("after"))in["after"]=strtoul(req->getParam("after")->value().c_str(),nullptr,10);
    wireless.command(in,out);String body;serializeJson(out,body);req->send(200,"application/json",body);
  });
  server.on("/api/info", HTTP_GET, [](AsyncWebServerRequest *req){
    JsonDocument jsonFeedback;
    String outputString;
    jsonFeedback.clear();
    
    jsonFeedback["chip"]   = "ESP32-S3";
    addRxHealth(jsonFeedback);
    jsonFeedback["free_heap"] = ESP.getFreeHeap();
    jsonFeedback["min_free_heap"] = ESP.getMinFreeHeap();
    jsonFeedback["sdk"]    = ESP.getSdkVersion();
    jsonFeedback["fw_ver"] = "lyo-d42-1.0.0";
    jsonFeedback["product"] = "Lyo-D42";
    jsonFeedback["filesystem_ready"]=filesCtrl.ready();
    jsonFeedback["boot_restore_ok"]=bootRestoreOk;
    jsonFeedback["imu_present"] = busDevices.imuPresent();
    jsonFeedback["oled_present"] = screenCtrl.present();
    jsonFeedback["mission_running"] = missionRunning.load();
    auto net=wireless.networkStatus();
    jsonFeedback["ap_ssid"]=net.ssid;jsonFeedback["channel"]=net.channel;jsonFeedback["wifi_phase"]=net.phase;jsonFeedback["busy_env"]=net.busy;
    jsonFeedback["sta_rssi"]=net.staRssi;jsonFeedback["ap_client_rssi"]=net.apRssi;
    jsonFeedback["sta_state"] = net.state;
    jsonFeedback["sta_ip"] = wireless.getSTAIP();
    jsonFeedback["ap_ip"] = wireless.getAPIP();
    jsonFeedback["sta_ssid"] = WiFi.SSID();
    jsonFeedback["baud"] = jointsCtrl.baudrate;
    uint8_t m[6]; WiFi.macAddress(m);
    jsonFeedback["mac"]    = wireless.macToString(m);
    serializeJson(jsonFeedback, outputString);
    req->send(200, "application/json", outputString);
  });

  // Read-only telemetry: no command queue, serial output or WS broadcast.
  server.on("/api/chassis",HTTP_GET,[](AsyncWebServerRequest* req){
    JsonDocument result;chassis.snapshot(result);busDevices.chassisTilt(result);addRxHealth(result);
    auto net=wireless.networkStatus();result["channel"]=net.channel;result["ap_client_rssi"]=net.apRssi;
    result["web_dropped"]=WebControl::dropped.load();result["web_timeouts"]=WebControl::timeouts.load();result["web_queue_max_ms"]=WebControl::maxQueueMs.load();String payload;serializeJson(result,payload);
    auto* response=req->beginResponse(200,"application/json",payload);
    response->addHeader("Cache-Control","no-store");req->send(response);
  });
  server.on("/api/imu", HTTP_GET, [](AsyncWebServerRequest *req){
    JsonDocument command, result;
    command["T"] = 740;
    busDevices.handle(command, result);
    String payload;
    serializeJson(result, payload);
    auto* response = req->beginResponse(200, "application/json", payload);
    response->addHeader("Cache-Control", "no-store");
    req->send(response);
  });
  server.on("/api/result", HTTP_GET, [](AsyncWebServerRequest *req){
    xSemaphoreTake(resultMutex, portMAX_DELAY);
    String result = latestResult;
    xSemaphoreGive(resultMutex);
    req->send(200, "application/json", result);
  });

  // cmd：POST /api/cmd  ->
  server.on("/api/cmd", HTTP_POST, [](AsyncWebServerRequest *req){},
    NULL,
    [](AsyncWebServerRequest *req, uint8_t *data, size_t len, size_t index, size_t total){
      // Fragmented or oversized bodies are not commands; never copy beyond the buffer.
      if (index != 0) return;
      if (len != total || len == 0 || len >= CMD_MAX_LEN || memchr(data, '\0', len)) {
        req->send(413, "application/json", "{\"error\":\"command too large or fragmented\"}");
        return;
      }
      char cmdBuffer[CMD_MAX_LEN] = {};
      memcpy(cmdBuffer, data, len);
      JsonDocument command;
      if (deserializeJson(command, cmdBuffer) || !command["T"].is<int>() || (!command["reliable"].isNull() && !command["reliable"].is<bool>())) {
        req->send(400, "application/json", "{\"accepted\":false,\"error\":\"integer T required\"}");
        return;
      }
      if(!submitWebCommand(command,0)) {req->send(429,"application/json","{\"accepted\":false,\"error\":\"queue full or invalid control session\"}");return;}
      req->send(202, "application/json", "{\"accepted\":true,\"policy\":\"dual-slot\"}");
    }
  );

  // WebSocket
  ws.onEvent(handleWsEvent);
  server.addHandler(&ws);
}

void runMission(String missionName, int intervalTime, int loopTimes);
void runMissionTask(void *parameter) {
    runMission("boot_user", 0, -1);
    vTaskDelete(NULL);
}

/**
 * @brief Setup function to initialize the device and its peripherals.
 * 
 * - Waits for the internal capacitors of the joints to charge.
 * - Initializes communication interfaces (S.BUS or Serial0).
 * - Configures I2C communication with specified pins and clock speed.
 * - Sets up the buzzer and triggers a button buzzer action.
 * - Initializes USB CDC communication for the ESP32-S3.
 * - Configures and initializes joint control with specific parameters.
 * - Optionally initializes the screen controller for display (commented out).
 * - If file system usage is enabled, initializes the file system and checks/creates a boot mission.
 * - If ESP-NOW is enabled, initializes wireless communication and sets up a JSON command callback.
 */
void setup() {
  pinMode(21,OUTPUT);digitalWrite(21,LOW);
  /*
  Waits for the internal capacitors of the joints to charge.
  */
  delay(1000);

#ifdef UART0_AS_SBUS
    sbus.Begin();
    msg("S.BUS mode initialized.");
#else
    Serial0.begin(ESP32S3_BAUD_RATE);
    msg("Serial0 initialized for normal communication.");
    // Hardware UART does not require a connected terminal.
#endif
  msg("Device starting...");

  Wire.begin(IIC_SDA, IIC_SCL);
  Wire.setClock(400000);
  Wire.setTimeOut(20);
  // IMU initialization and continuous acquisition run after other peripherals start.
  resultMutex = xSemaphoreCreateMutex();
  configASSERT(resultMutex);

  bootId = esp_random();
  WebControl::epoch.store(esp_random()|1U);
  ingressReady.store(true);
  pinMode(21,OUTPUT); digitalWrite(21,LOW);

  // CAN-2.0
  CanStart();

  // fake args, it will be ignored by the USB stack, default baudrate is 12Mbps
  nativeCdc().setRxBufferSize(2048);
  usbRxEvents = xQueueCreate(16, sizeof(UsbRxEvent));
  if (usbRxEvents && xTaskCreatePinnedToCore(usbRxTask, "usb-json-rx", 6144, nullptr, 2, nullptr, 1) == pdPASS) {
    nativeCdc().onEvent(usbCdcEvent);
  } else {
    log_e("USB command receiver unavailable");
  }
  nativeCdc().begin(ESP32S3_BAUD_RATE);
  nativeCdc().setTxTimeoutMs(0);
  USB.begin();
  msg("ESP32-S3 USB CDC DONE!");

  // init serial for bus devs
  jointsCtrl.init(BUS_SERVO_BAUD_RATE);
  busDevices.begin(Serial1);
  chassis.begin();
  chassis.setSettingsPersistence(saveBootDocument);
  busDevices.setSettingsPersistence(saveBootDocument);

#ifdef USE_UI_CTRL
  screenCtrl.init();
  screenCtrl.displayText("LYgion", 0, 0, 2);
  screenCtrl.displayText("Robotics", 0, 16, 2);
  msg(screenCtrl.present()?"OLED initialized.":"OLED unavailable; chassis remains independent.");
#else
  msg("ScreenCtrl NOT initialized.");
#endif

#ifdef USE_FILE_SYSTEM
  filesCtrl.init();
  if(filesCtrl.ready()) {
    JsonDocument state,config;chassis.snapshot(state);config["T"]=809;
    for(const char* key:{"can_id","max_speed","min_duty","timeout_ms","current"})config[key]=state[key];
    std::string chassisDefault;serializeJson(config,chassisDefault);
    MissionStorage storage;
    const bool initialized=BootSettings::defaults(storage,{
      R"({"T":400,"mode":1,"ap_ssid":"Robot","ap_password":"12345678","sta_ssid":"","sta_password":""})",
      R"({"T":411,"mode":1})",R"({"T":416,"enable":false,"allow_all":false,"macs":[]})",
      R"({"T":417,"enable":false})",R"({"T":418,"enable":false})",chassisDefault});
    bootRestoreOk=restoreBootSettings()&&initialized;
  }
  if(!bootRestoreOk) {
    if(!bootWifiApplied)wireless.setWifiMode(1,"Robot","12345678",1,"","");
    msg("Startup settings unavailable or incomplete; inspect boot.mission. Remote JSON control disabled.");
    JsonDocument off,out;off["T"]=416;off["enable"]=false;wireless.command(off,out);
  }
  msg("File system initialized.");
#else
  msg("File system NOT initialized.");
#endif

#ifdef USE_ESP_NOW
  wireless.espnowInit(false);
  // wireless.espnowInit(true); // longRange Mode
#ifndef ESP_NOW_SYNC
  wireless.setJsonCommandCallback(addJsonCmd2Queue);
  wireless.setEventCallback(publishResult);
  xTaskCreate([](void*) { for(;;) { wireless.poll(); vTaskDelay(pdMS_TO_TICKS(10)); } }, "espnow-events", 6144, nullptr, 1, nullptr);
#else
  wireless.setRelativeStepsCtrlCallback(relativeStepsCtrl);
#endif
  msg("ESP-NOW initialized.");
#else
  msg("ESP-NOW NOT initialized.");
#endif

#ifndef USE_HUB_MOTORS
  msg("Hub motors NOT initialized.");
#endif

  // buttonUI
  /*
  Assign button events to menu actions
  must be after wifi function
  */
  // Lyo-D42 has no UI-module buttons. OLED is updated by the chassis view.

#ifdef USE_ROBOTIC_ARM
  jointsCtrl.setJointType(JOINT_TYPE_SC);
  jointsCtrl.setEncoderStepRange(1024, 220);
  // jointsCtrl.setJointsZeroPosArray(jointsZeroPos);
  jointsCtrl.allLedCtrl(40, 160, 0, 255);
  wireless.addMacToPeer(broadcastAddress);
  if (!filesCtrl.checkStepByType("boot", CMD_SET_JOINTS_ZERO)) {
    msg("No CMD_SET_JOINTS_ZERO found, torqueLock <OFF>");
    jointsCtrl.setJointsZeroPosArray(jointsZeroPos);
    jointsCtrl.torqueLockMode = false;
    jointsCtrl.fineTuningMode = true;
    jointsCtrl.allLedCtrl(40, 255, 128, 0);

    double maxSpeedBuffer = jointsCtrl.getMaxJointsSpeed();
    jointsCtrl.setMaxJointsSpeed(50);
    double anglesBuffer[4] = {0, 0, 0, -90};
    jointsCtrl.linkArmSCJointsCtrlAngle(anglesBuffer);
    delay(3500);
    jointsCtrl.allLedCtrl(40, 255, 32, 0);
    jointsCtrl.setMaxJointsSpeed(maxSpeedBuffer);

    jointsCtrl.torqueLock(254, 0);
    screenCtrl.changeSingleLine(1, "-----o---o     Manual", 0);
    screenCtrl.changeSingleLine(2, "     |   | Joint Pose", 0);
    screenCtrl.changeSingleLine(3, "     oo--o Status<OK>", 0);
    screenCtrl.changeSingleLine(4, "then longPress <Down>", 1);
  } else {
    double maxSpeedBuffer = jointsCtrl.getMaxJointsSpeed();
    jointsCtrl.setMaxJointsSpeed(0.1);
    jointsCtrl.linkArmFPVIK(LINK_AB + LINK_BF_1 + LINK_EF/2, 
                            0, 
                            LINK_BF_2,
                            GRIPPER_OPEN);
    msg("JointsCtrl initialized.");
    jointsCtrl.setMaxJointsSpeed(maxSpeedBuffer);

    String line_1 = "STA:" + wireless.getSTAIP();
    String line_2 = "MAC:" + wireless.getMac();
    String line_3;
    if (wireless.getEspNowMode() == 0) {
      jointsCtrl.allLedCtrl(40, 0, 0, 0);
      line_3 = "ESP-NOW <OFF>";
    } else if (wireless.getEspNowMode() == 1) {
      jointsCtrl.allLedCtrl(40, 64, 0, 255);
      line_3 = "ESP-NOW <ON>";
    } else if (wireless.getEspNowMode() == 2) {
      jointsCtrl.allLedCtrl(40, 64, 0, 255);
      line_3 = "ESP-NOW <ON>";
    }
    String line_4;
    if (jointsCtrl.espnowLeader) {
      jointsCtrl.allLedCtrl(40, 0, 32, 255);
      line_4 = "BRD Leader <ON>";
    } else {
      jointsCtrl.allLedCtrl(40, 0, 0, 0);
      line_4 = "BRD Leader <OFF>";
    }
    screenCtrl.changeSingleLine(1, line_1, 0);
    screenCtrl.changeSingleLine(2, line_2, 0);
    screenCtrl.changeSingleLine(3, line_3, 0);
    screenCtrl.changeSingleLine(4, line_4, 1);

    jointsCtrl.allLedCtrl(40, 0, 0, 0);
  }
#else
  screenCtrl.clearDisplay();
  String line_1 = filesCtrl.getValueByMissionNameAndKey("boot", CMD_SET_WIFI_MODE, "ap_ssid");
  String line_2 = "AP:" + wireless.getAPIP();
  String line_3 = "STA:" + wireless.getSTAIP();
  String line_4 = "MAC:" + wireless.getMac();
  screenCtrl.changeSingleLine(1, line_1, 0);
  screenCtrl.changeSingleLine(2, line_2, 0);
  screenCtrl.changeSingleLine(3, line_3, 0);
  screenCtrl.changeSingleLine(4, line_4, 1);
#endif

  setupHttpRoutes();
  // AsyncTCP requires initialized lwIP; the radio worker signals this after WiFi.mode succeeds.
  wireless.setNetworkReadyCallback([](){server.begin();});

  baudrate = jointsCtrl.baudrate;
  sta_ip = wireless.getSTAIP();
  ap_ip = wireless.getAPIP();
  mac_addr = wireless.getMac();
  
  // runMission("boot_user", 0, -1);
  // Lyo-D42 requires explicit T308 to run boot_user; never restore motion on boot.

  if (jointsCtrl.sbusCtrl) {
    jointsCtrl.allLedCtrl(40, 255, 255, 255);
  }

#ifdef CAN_BUS_MACHINE
  screenCtrl.init();
  screenCtrl.displayText("CAN-TEST", 0, 0, 4);
#endif

#ifdef TTL_ADAPTER_MACHINE
  screenCtrl.init();
  screenCtrl.displayText("TTLA IO", 0, 0, 4);
#endif
  // Same continuous sampling model as QMI-FINAL-1; HTTP/JSON only reads snapshots.
  const BaseType_t imuTaskCreated = xTaskCreate([](void*) {
    busDevices.startImuSampling();
    for (;;) { busDevices.pollImu(); vTaskDelay(pdMS_TO_TICKS(2) > 0 ? pdMS_TO_TICKS(2) : 1); }
  }, "ImuSampler", 4096, nullptr, 1, nullptr);
  if(imuTaskCreated != pdPASS) msg("IMU task unavailable; chassis remains independent.");
  wireless.startNetworkTask();
  // A separate low-priority task keeps OLED frame transmission out of loop()/UART.
  if(screenCtrl.present()) {
    const BaseType_t displayTask=xTaskCreate([](void*) {
      String previousNetwork;
      bool displayedRadioOff=false;
      uint32_t refreshed=millis()-60000; // First idle window may display voltage immediately.
      for(;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        uint32_t now=millis();
        const uint32_t activity=lastControlActivity.load();
        const bool missionActive=missionRunning.load();
        Wireless::NetworkStatus net;
        if(!wireless.tryDisplayStatus(net,displayedRadioOff,missionActive || uint32_t(now-activity)<1000))continue;
        String network=net.ssid+net.ap+net.sta+net.state+net.phase+String(net.channel)+String(net.busy);
        const bool radioOff=net.phase=="off";
        const bool radioChanged=radioOff!=displayedRadioOff;
        if(!displayRefreshDue(now,refreshed,activity,network!=previousNetwork,radioChanged,missionActive))continue;
        float voltage=-1;
        if(!chassis.idleDisplaySnapshot(voltage) && !radioChanged) continue;
        String first="CAN "+String(chassis.canId());
        String battery=voltage>=0?String(voltage,1)+"V":"--V";
        if(!radioOff) {
          first+=" CH "+String(net.channel);
          battery+=" "+net.ssid.substring(0,14);
        }
        const String ap=radioOff?"AP: off":"AP:"+net.ap;
        String sta;
        if(radioOff) sta="STA: off";
        else if(net.busy) sta="WiFi: busy env";
        else if(!net.sta.isEmpty()) sta="STA:"+net.sta;
        else if(net.state=="unconfigured") sta="STA: not set";
        else sta="STA:"+net.state+" "+net.phase;
        // A command can arrive while strings are prepared. Yield this refresh if so.
        if(!radioChanged && uint32_t(millis()-lastControlActivity.load())<1000)continue;
        if(screenCtrl.tryIdleFrame(first,battery,ap,sta)){
          refreshed=millis();previousNetwork=network;displayedRadioOff=radioOff;
        }
      }
    },"IdleOLED",3072,nullptr,1,nullptr);
    if(displayTask!=pdPASS) msg("OLED background refresh unavailable.");
  }

}

void delayInterruptible(int ms) {
    int elapsed = 0;
    int step = 10;
    while (elapsed < ms) {
        if (breakloop) {
            // breakloop = false;
            return;
        }
        int delayTime = (ms - elapsed > step) ? step : (ms - elapsed);
        delay(delayTime);
        elapsed += delayTime;
    }
}

void breakLoop() {
  breakloop = true;
  portENTER_CRITICAL(&commandMux);commandSlots.clear();portEXIT_CRITICAL(&commandMux);
}

bool runStep(String missionName, int step) {
  String outputString;
  JsonDocument jsonCmdReceive;
  DeserializationError err;
  outputString = filesCtrl.readStep(missionName, step);
  err = deserializeJson(jsonCmdReceive, outputString);
  if (err == DeserializationError::Ok) {
    uint32_t previous=commandReceived;bool previousValid=commandTimestampValid;commandReceived=millis();commandTimestampValid=true;
    jsonCmdReceiveHandler(jsonCmdReceive);commandReceived=previous;commandTimestampValid=previousValid;
    return true;
  } else {
    msg("JSON parsing error (this is a normal output when booting or running Mission): ");
    msg(err.c_str());
    return false;
  }
}

void executeMission(String missionName, int intervalTime, int loopTimes) {
  if (!filesCtrl.checkMission(missionName)) {
    return;
  }
  if (intervalTime < 0) {intervalTime = 0;}
  int j = 1;
  while (true) {
    msg("Running loop: ", false);
    msg(String(j));
    int i = 1;
    while (true) {
      if (breakloop) {
        breakloop = false;
        msg("breakloop");
        return;
      }
      if (runStep(missionName, i)) {
        msg("Step: ", false);
        msg(String(i));
        i++;
        delayInterruptible(intervalTime);
        delay(1); // Even zero-interval scripts must yield between commands.
      } else {
        msg("Mission Completed.");
        break;
      }
    }
    delay(1); // Yield even when an empty mission loops forever.
    j++;
    if (j > loopTimes && loopTimes != -1) {
      return;
    }
  }
}

void runMission(String missionName, int intervalTime, int loopTimes) {
  MissionGuard guard;
  if (!guard.acquired) return;
  MissionRunState state;
  breakloop.store(false);
  executeMission(missionName, intervalTime, loopTimes);
}

bool parseAndSubmit(const char* jsonString, uint32_t received) {
  if (!jsonString) return false;
  size_t len=strnlen(jsonString,CMD_MAX_LEN);
  if(!len || len>=CMD_MAX_LEN) return false;
  JsonDocument command;
  if(deserializeJson(command,jsonString,len)) return false;
  return enqueueParsedCommand(command, jsonString, received);
}

bool submitJsonCommand(const char* jsonString) {
  return parseAndSubmit(jsonString, millis());
}

bool enqueueParsedCommand(JsonDocument& command, const char* jsonString, uint32_t received) {
  if(!ingressReady.load() || !command["T"].is<int>()) return false;
  lastControlActivity.store(millis());
  if(!command["reliable"].isNull()&&!command["reliable"].is<bool>()) return false;
  int type=command["T"];
  if(type==800 || type==0) {
    if(type==800) chassis.requestStop();
    breakloop.store(true);
    portENTER_CRITICAL(&commandMux); commandSlots.clear(); portEXIT_CRITICAL(&commandMux);
    return true;
  }
  char safetyCommand[CMD_MAX_LEN];
  if(type==801 && command["enable"].is<bool>() && !command["enable"].as<bool>()) {
    chassis.requestStop();
    portENTER_CRITICAL(&commandMux);commandSlots.clear();portEXIT_CRITICAL(&commandMux);
    command.remove("_web");command.remove("_web_at");serializeJson(command,safetyCommand,sizeof(safetyCommand));jsonString=safetyCommand;
  }
  const bool reliable=(command["reliable"]|false) && !(type>=802&&type<=804);
  if(command["_web"].is<uint32_t>()) received=command["_web_at"].as<uint32_t>();
  bool accepted;
  portENTER_CRITICAL(&commandMux);
  accepted=commandSlots.push(jsonString,received,reliable);
  portEXIT_CRITICAL(&commandMux);
  // Reception stays nonblocking. A full reliable queue rejects the newest entry.
  return accepted;
}

void addJsonCmd2Queue(const char* jsonString) { submitJsonCommand(jsonString); }


void relativeStepsCtrl(int j0, int j1, int j2, int j3) {
  espNowPacket[0] = j0;
  espNowPacket[1] = j1;
  espNowPacket[2] = j2;
  espNowPacket[3] = j3;
  // jointsCtrl.relativeStepsCtrl(j0, j1, j2, j3);
}

void jsonCmdReceiveHandler(const JsonDocument& jsonCmdInput) {
  int* jointFeedback=nullptr;
  const int idType = jsonCmdInput["T"] | -1;
  lastControlActivity.store(millis());
  // Link probes fit in a few CDC packets and do not wait on the motor bus.
  if(idType==808 && jsonCmdInput["brief"]==true && jsonCmdInput["_can"].isNull()) {
    JsonDocument result;
    result["T"]=808; result["ok"]=true;
    if(jsonCmdInput["rid"].is<uint32_t>()) result["rid"]=jsonCmdInput["rid"];
    addRxHealth(result);
    publishResult(result);
    return;
  }
  if(idType==421) {
    JsonDocument out;exportBootSettings(jsonCmdInput,out);if(jsonCmdInput["rid"].is<uint32_t>())out["rid"]=jsonCmdInput["rid"];
    publishResult(out);return;
  }
  if(idType==800) breakLoop();
  JsonDocument chassisResult;
  if(chassis.handle(jsonCmdInput,chassisResult,commandTimestampValid?commandReceived:millis())) {
    if(idType==808) {busDevices.chassisTilt(chassisResult);addRxHealth(chassisResult);}
    if(jsonCmdInput["_web"].is<uint32_t>() && jsonCmdInput["rid"].isNull()) {
      if(chassisResult["ok"]==false) {
        const bool stale=chassisResult["error"]=="expired web command";
        if(!stale && jsonCmdInput["_web"]==WebControl::epoch.load())WebControl::revoke();
        JsonDocument reply;reply["control"]="rejected";reply["session"]=jsonCmdInput["_web"];reply["reason"]=stale?"stale":"fault";
        String text;serializeJson(reply,text);if(ws.availableForWriteAll())ws.textAll(text);
      }
    } else {
      const bool quietLight = idType==807 && jsonCmdInput["reply"]==false &&
          jsonCmdInput["reliable"]==false && jsonCmdInput["rid"].isNull() && chassisResult["ok"]==true;
      if(!quietLight) publishResult(chassisResult);
    }
    lyo_d42CanResult(jsonCmdInput,chassisResult);
    return;
  }
  // Reserve wheel IDs and broadcast writes; extension devices use the bus-device API.
  bool reserved=false;
  auto reservedId=[](int id){return id==0||id==lyo_d42::wheelIds[0]||id==lyo_d42::wheelIds[1]||id==254;};
  bool readOnly=idType==700||idType==723||idType==732||idType==104||idType==103||idType==15||idType==25||idType==35;
  const bool busWrite=(idType>=11&&idType<=119)||(idType>=200&&idType<=212)||(idType>=710&&idType<=739);
  if(busWrite&&!readOnly) {
    const bool sync=idType==16||idType==17||idType==26||idType==27||idType==36||idType==37;
    for(int type:{11,12,14,16,17,21,22,24,26,27,31,34,36,37,106,108,109,110,111,112,113,114,115,116,117,119,200,201,209,210,211,212,710,711,712,713,720,721,722,724,725,726,730})
      if(idType==type && (sync?!jsonCmdInput["id"].is<JsonArrayConst>():!jsonCmdInput["id"].is<int>())) reserved=true;
    if(idType==105 && (!jsonCmdInput["old_id"].is<int>()||!jsonCmdInput["new_id"].is<int>())) reserved=true;
    if(idType==208 && (!jsonCmdInput["old"].is<int>()||!jsonCmdInput["new"].is<int>())) reserved=true;
    for(const char* key:{"id","old_id","new_id","old","new","leader_id"}) {
      if(!jsonCmdInput[key].isNull()&&!jsonCmdInput[key].is<JsonArrayConst>()&&(!jsonCmdInput[key].is<int>()||jsonCmdInput[key].as<int>()<0||jsonCmdInput[key].as<int>()>254||reservedId(jsonCmdInput[key].as<int>()))) reserved=true;
      if(jsonCmdInput[key].is<JsonArrayConst>()&&(!sync||strcmp(key,"id")!=0)) reserved=true;
      if(jsonCmdInput[key].is<JsonArrayConst>()) for(JsonVariantConst v:jsonCmdInput[key].as<JsonArrayConst>()) if(!v.is<int>()||v.as<int>()<0||v.as<int>()>254||reservedId(v.as<int>())) reserved=true;
    }
  }
  if((idType>=130&&idType<=147)||idType==9999||idType==605||idType==180||idType==206||idType==10||idType==100||idType==118||idType==107) reserved=true;
  if(idType>=720 && idType<=726) {
    reserved=false;
    if(idType!=723) chassis.releaseForDebug();
  }
  if(reserved) {
    chassisResult["T"]=idType; chassisResult["ok"]=false;
    chassisResult["error"]="reserved chassis resource; use Lyo-D42 T800..810";
    if(jsonCmdInput["rid"].is<uint32_t>()) chassisResult["rid"]=jsonCmdInput["rid"];
    publishResult(chassisResult);return;
  }
  if(idType==600||idType==602) {
    JsonDocument stop,result;stop["T"]=800;chassis.handle(stop,result,millis());
  }
  if (idType == 13 || idType == 23 || idType == 33) {
    JsonDocument result; result["T"] = idType;
    if (jsonCmdInput["rid"].is<uint32_t>()) result["rid"] = jsonCmdInput["rid"];
    int oldId = jsonCmdInput["old_id"] | -1, newId = jsonCmdInput["new_id"] | -1;
    bool valid = jsonCmdInput["old_id"].is<int>() && jsonCmdInput["new_id"].is<int>() && oldId >= 0 && oldId <= 253 && newId >= 0 && newId <= 253 && oldId != newId;
    bool ok = valid && (idType == 13 ? jointsCtrl.changeIDSTSM(oldId,newId) : idType == 23 ? jointsCtrl.changeIDHL(oldId,newId) : jointsCtrl.changeIDSC(oldId,newId));
    result["ok"] = ok;
    if (ok) result["new_id"] = newId;
    else result["error"] = valid ? "ID change not verified; check connection, duplicate IDs and scan again" : "distinct old_id and new_id in 0..253 required";
    publishResult(result); return;
  }
  if (!validSyncCommand(jsonCmdInput)) {
    JsonDocument result;
    result["T"] = jsonCmdInput["T"];
    if (jsonCmdInput["rid"].is<uint32_t>()) result["rid"] = jsonCmdInput["rid"];
    result["ok"] = false;
    result["error"] = "invalid_sync_parameters";
    publishResult(result);
    return;
  }
  const int missionType = jsonCmdInput["T"] | -1;
  if (missionType >= 300 && missionType <= 310) {
    JsonDocument result;
    MissionGuard guard;
    MissionApi::handle(missionStorage, jsonCmdInput, result, !guard.acquired);
    const bool run = result["ok"].as<bool>() && (missionType == 307 || missionType == 308);
    if (run) {
      MissionRunState state;
      breakloop.store(false);
      publishResult(result);
      if (missionType == 307) runStep(jsonCmdInput["name"], jsonCmdInput["step"]);
      else executeMission(jsonCmdInput["name"], jsonCmdInput["interval"], jsonCmdInput["loop"]);
      result["status"] = "finished";
      publishResult(result);
    } else publishResult(result);
    return;
  }
  JsonDocument deviceResult;
  if (busDevices.handle(jsonCmdInput, deviceResult)) {
    publishResult(deviceResult);
    lyo_d42CanResult(jsonCmdInput, deviceResult);
    return;
  }
  JsonDocument jsonFeedback;
  String outputString;
  int cmdType;
  cmdType = jsonCmdInput["T"].as<int>();
  switch(cmdType){
  // for web ui ctrl
  case CMD_BREAK_LOOP:
                        breakLoop();
                        break;
  case CMD_WEB_SET_JOINTS_BAUD:
                        jointsCtrl.setBaudRate(jsonCmdInput["baud"]);
                        baudrate = jointsCtrl.baudrate;
                        break;
  
  case CMD_STSM_CTRL:
                        jointsCtrl.stepsCtrlSMST(jsonCmdInput["id"],
                                                 jsonCmdInput["pos"],
                                                 jsonCmdInput["spd"],
                                                 jsonCmdInput["acc"],
                                                 true);
                        break;
  case CMD_STSM_SET_MIDDLE:
                        jointsCtrl.setMiddleSTSM(jsonCmdInput["id"]);
                        break;
  case CMD_STSM_CHANGE_ID:
                        jointsCtrl.changeIDSTSM(jsonCmdInput["old_id"], 
                                                jsonCmdInput["new_id"]);
                        break;
  case CMD_STSM_TORQUE_LOCK:
                        jointsCtrl.torqueLockSTSM(jsonCmdInput["id"],
                                                  jsonCmdInput["state"]);
                        break;
  case CMD_STSM_FEEDBACK:
                        jointFeedback = jointsCtrl.feedbackSTSM(jsonCmdInput["id"]);
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_STSM_FEEDBACK;
                        if (jointFeedback[0] == -1) {
                          jsonFeedback["ps"] = -1;
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        } else {
                          jsonFeedback["ps"] = jointFeedback[0];
                          jsonFeedback["pos"] = jointFeedback[1];
                          jsonFeedback["spd"] = jointFeedback[2];
                          jsonFeedback["load"] = jointFeedback[3];
                          jsonFeedback["vol"] = jointFeedback[4];
                          jsonFeedback["temp"] = jointFeedback[5];
                          jsonFeedback["mov"] = jointFeedback[6];
                          jsonFeedback["curt"] = jointFeedback[7];
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_STSM_SYNC_CTRL:{
                        JsonArrayConst id  = jsonCmdInput["id"].as<JsonArrayConst>();
                        JsonArrayConst pos = jsonCmdInput["pos"].as<JsonArrayConst>();
                        JsonArrayConst spd = jsonCmdInput["spd"].as<JsonArrayConst>();
                        JsonArrayConst acc = jsonCmdInput["acc"].as<JsonArrayConst>();

                        int idn = jsonCmdInput["idn"].as<int>();

                        jointsCtrl.jsonSyncCtrlSMST(id, idn, pos, spd, acc);
                        break;
  }
  case CMD_STSM_SYNC_SIMPLE_CTRL:{
                        JsonArrayConst id  = jsonCmdInput["id"].as<JsonArrayConst>();
                        JsonArrayConst pos = jsonCmdInput["pos"].as<JsonArrayConst>();

                        int idn = jsonCmdInput["idn"].as<int>();

                        jointsCtrl.jsonSyncSimpleCtrlSMST(id, idn, pos);
                        break;
  }



  case CMD_HL_CTRL:
                        jointsCtrl.stepsCtrlHL(jsonCmdInput["id"],
                                               jsonCmdInput["pos"],
                                               jsonCmdInput["spd"],
                                               jsonCmdInput["acc"],
                                               jsonCmdInput["cl"],
                                               true);
                        break;
  case CMD_HL_SET_MIDDLE:
                        jointsCtrl.setMiddleHL(jsonCmdInput["id"]);
                        break;
  case CMD_HL_CHANGE_ID:
                        jointsCtrl.changeIDHL(jsonCmdInput["old_id"],
                                              jsonCmdInput["new_id"]);
                        break;
  case CMD_HL_TORQUE_LOCK:
                        jointsCtrl.torqueLockHL(jsonCmdInput["id"],
                                                jsonCmdInput["state"]);
                        break;
  case CMD_HL_FEEDBACK:
                        jointFeedback = jointsCtrl.feedbackHL(jsonCmdInput["id"]);
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_HL_FEEDBACK;
                        if (jointFeedback[0] == -1) {
                          jsonFeedback["ps"] = -1;
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        } else {
                          jsonFeedback["ps"] = jointFeedback[0];
                          jsonFeedback["pos"] = jointFeedback[1];
                          jsonFeedback["spd"] = jointFeedback[2];
                          jsonFeedback["load"] = jointFeedback[3];
                          jsonFeedback["vol"] = jointFeedback[4];
                          jsonFeedback["temp"] = jointFeedback[5];
                          jsonFeedback["mov"] = jointFeedback[6];
                          jsonFeedback["curt"] = jointFeedback[7];
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_HL_SYNC_CTRL:{
                        JsonArrayConst id  = jsonCmdInput["id"].as<JsonArrayConst>();
                        JsonArrayConst pos = jsonCmdInput["pos"].as<JsonArrayConst>();
                        JsonArrayConst spd = jsonCmdInput["spd"].as<JsonArrayConst>();
                        JsonArrayConst acc = jsonCmdInput["acc"].as<JsonArrayConst>();
                        JsonArrayConst tor = jsonCmdInput["tor"].as<JsonArrayConst>();

                        int idn = jsonCmdInput["idn"].as<int>();

                        jointsCtrl.jsonSyncCtrlHL(id, idn, pos, spd, acc, tor);
                        break;
  }
  case CMD_HL_SYNC_SIMPLE_CTRL:{
                        JsonArrayConst id  = jsonCmdInput["id"].as<JsonArrayConst>();
                        JsonArrayConst pos = jsonCmdInput["pos"].as<JsonArrayConst>();
                        JsonArrayConst tor = jsonCmdInput["tor"].as<JsonArrayConst>();

                        int idn = jsonCmdInput["idn"].as<int>();

                        jointsCtrl.jsonSyncSimpleCtrlHL(id, idn, pos, tor);
                        break;
  }




  case CMD_SC_CTRL:
                        jointsCtrl.stepsCtrlSC(jsonCmdInput["id"],
                                               jsonCmdInput["pos"],
                                               jsonCmdInput["time"],
                                               jsonCmdInput["spd"],
                                               true);
                        break;
  case CMD_SC_CHANGE_ID:
                        jointsCtrl.changeIDSC(jsonCmdInput["old_id"],
                                              jsonCmdInput["new_id"]);
                        break;
  case CMD_SC_TORQUE_LOCK:
                        jointsCtrl.torqueLockSC(jsonCmdInput["id"],
                                                jsonCmdInput["state"]);
                        break;
  case CMD_SC_FEEDBACK:
                        jointFeedback = jointsCtrl.feedbackSC(jsonCmdInput["id"]);
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_SC_FEEDBACK;
                        if (jointFeedback[0] == -1) {
                          jsonFeedback["ps"] = -1;
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        } else {
                          jsonFeedback["ps"] = jointFeedback[0];
                          jsonFeedback["pos"] = jointFeedback[1];
                          jsonFeedback["spd"] = jointFeedback[2];
                          jsonFeedback["load"] = jointFeedback[3];
                          jsonFeedback["vol"] = jointFeedback[4];
                          jsonFeedback["temp"] = jointFeedback[5];
                          jsonFeedback["mov"] = jointFeedback[6];
                          jsonFeedback["curt"] = jointFeedback[7];
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_SC_SYNC_CTRL:{
                        JsonArrayConst id  = jsonCmdInput["id"].as<JsonArrayConst>();
                        JsonArrayConst pos = jsonCmdInput["pos"].as<JsonArrayConst>();
                        JsonArrayConst spd = jsonCmdInput["spd"].as<JsonArrayConst>();

                        int idn = jsonCmdInput["idn"].as<int>();

                        jointsCtrl.jsonSyncCtrlSC(id, idn, pos, spd);
                        break;
  }
  case CMD_SC_SYNC_SIMPLE_CTRL:{
                        JsonArrayConst id  = jsonCmdInput["id"].as<JsonArrayConst>();
                        JsonArrayConst pos = jsonCmdInput["pos"].as<JsonArrayConst>();

                        int idn = jsonCmdInput["idn"].as<int>();

                        jointsCtrl.jsonSyncSimpleCtrlSC(id, idn, pos);
                        break;
  }



  case CMD_DELAY: 
                        delayInterruptible(jsonCmdInput["delay"]);
                        break;



  case CMD_SET_JOINTS_BAUD:
                        jointsCtrl.setBaudRate(jsonCmdInput["baud"]);
                        break;
  case CMD_SET_JOINTS_TYPE:
                        if (jointsCtrl.setJointType(jsonCmdInput["type"])) {
                          msg("Joint type set successfully.");
                        } else {
                          msg("Failed to set joint type.");
                        }
                        break;
  case CMD_SET_ENCODER:
                        if (jointsCtrl.setEncoderStepRange(jsonCmdInput["steps"], jsonCmdInput["angle"])) {
                          msg("Encoder step range set successfully.");
                        } else {
                          msg("Failed to set encoder step range.");
                        }
                        break;
  case CMD_SINGLE_FEEDBACK:
                        jointFeedback = jointsCtrl.singleFeedBack(jsonCmdInput["id"]);
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_SINGLE_FEEDBACK;
                        if (jointFeedback[0] == -1) {
                          jsonFeedback["ps"] = -1;
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        } else {
                          jsonFeedback["ps"] = jointFeedback[0];
                          jsonFeedback["pos"] = jointFeedback[1];
                          jsonFeedback["spd"] = jointFeedback[2];
                          jsonFeedback["load"] = jointFeedback[3];
                          jsonFeedback["vol"] = jointFeedback[4];
                          jsonFeedback["temp"] = jointFeedback[5];
                          jsonFeedback["mov"] = jointFeedback[6];
                          jsonFeedback["curt"] = jointFeedback[7];
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_PING:
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_PING;
                        if (jointsCtrl.ping(jsonCmdInput["id"])) {
                          jsonFeedback["ps"] = 1;
                        } else {
                          jsonFeedback["ps"] = -1;
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_CHANGE_ID:
                        jointsCtrl.changeID(jsonCmdInput["old_id"], 
                                            jsonCmdInput["new_id"]);
                        break;
  case CMD_SET_MIDDLE:
                        if (jointsCtrl.setMiddle(jsonCmdInput["id"])) {
                          msg("Joint middle set successfully.");
                        } else {
                          msg("Failed to set joint middle.");
                        }
                        break;
  case CMD_MOVE_MIDDLE:
                        jointsCtrl.moveMiddle(jsonCmdInput["id"]);
                        break;
  case CMD_TORQUE_LOCK:
                        jointsCtrl.torqueLock(jsonCmdInput["id"], 
                                              jsonCmdInput["state"]);
                        break;
  case CMD_STEPS_CTRL_SC:
                        jointsCtrl.stepsCtrlSC(jsonCmdInput["id"], 
                                               jsonCmdInput["pos"], 
                                               jsonCmdInput["time"], 
                                               jsonCmdInput["spd"], 
                                               jsonCmdInput["move"]);
                        break;
  case CMD_STEPS_CTRL_SMST:
                        jsonFeedback["ok"] = false;
                        jsonFeedback["error"] = "unsupported_command";
                        break;
  case CMD_STEPS_CTRL_HL:
                        jsonFeedback["ok"] = false;
                        jsonFeedback["error"] = "unsupported_command";
                        break;
  case CMD_ANGLE_CTRL_SC:
                        jointsCtrl.angleCtrlSC(jsonCmdInput["id"], 
                                               jsonCmdInput["mid"], 
                                               jsonCmdInput["ang"], 
                                               jsonCmdInput["spd"], 
                                               jsonCmdInput["move"]);
                        break;
  case CMD_RAD_CTRL_SC:
                        jointsCtrl.radCtrlSC(jsonCmdInput["id"],
                                             jsonCmdInput["mid"],
                                             jsonCmdInput["rad"],
                                             jsonCmdInput["spd"],
                                             jsonCmdInput["move"]);
                        break;
  case CMD_MOVE_TRIGGER:
                        jointsCtrl.moveTrigger();
                        break;
  case CMD_TORQUE_LIMIT:
                        jointsCtrl.setTorqueLimitSC(jsonCmdInput["id"],
                                                    jsonCmdInput["limit"]);
                        break;


  // --- --- --- for applications: LyLinkArm --- --- ---
  case CMD_GET_JOINTS_ZERO:
                        memcpy(jointsZeroPos, jointsCtrl.getJointsZeroPosArray(), sizeof(jointsZeroPos));
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_GET_JOINTS_ZERO;
                        for (int i = 0; i < JOINTS_NUM; i++) {  
                            jsonFeedback["pos"][i] = jointsZeroPos[i];
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_SET_JOINTS_ZERO:
                        for (int i = 0; i < JOINTS_NUM; i++) {
                            jointsZeroPos[i] = jsonCmdInput["pos"][i];
                            
                        }
                        jointsCtrl.setJointsZeroPosArray(jointsZeroPos);
                        break;
  case CMD_GET_LINK_ARM_POS:
                        memcpy(jointsCurrentPos, jointsCtrl.getLinkArmPosSC(), sizeof(jointsCurrentPos));
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_GET_LINK_ARM_POS;
                        for (int i = 0; i < JOINTS_NUM; i++) {
                            jsonFeedback["pos"][i] = jointsCurrentPos[i];
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_SET_LINK_ARM_ZERO:
                        jointsCtrl.setCurrentSCPosMiddle();
                        memcpy(jointsCurrentPos, jointsCtrl.getLinkArmPosSC(), sizeof(jointsCurrentPos));
                        jsonFeedback.clear();
                        jsonFeedback["T"] = CMD_SET_JOINTS_ZERO;
                        for (int i = 0; i < JOINTS_NUM; i++) {
                            jsonFeedback["pos"][i] = jointsCurrentPos[i];
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_LINK_ARM_SC_JOINTS_CTRL_ANGLE:
                        for (int i = 0; i < JOINTS_NUM; i++) {
                            jointsGoalBuffer[i] = jsonCmdInput["ang"][i];
                        }
                        jointsCtrl.linkArmSCJointsCtrlAngle(jointsGoalBuffer);
                        break;
  case CMD_LINK_ARM_SC_JOINTS_CTRL_RAD:
                        for (int i = 0; i < JOINTS_NUM; i++) {
                            jointsGoalBuffer[i] = jsonCmdInput["rad"][i];
                        }
                        jointsCtrl.linkArmSCJointsCtrlRad(jointsGoalBuffer);
                        break;
  case CMD_XYZG_CTRL:
                        memcpy(xyzgIK,
                        jointsCtrl.linkArmSpaceIK(jsonCmdInput["xyzg"][0],
                                                  jsonCmdInput["xyzg"][1],
                                                  jsonCmdInput["xyzg"][2],
                                                  jsonCmdInput["xyzg"][3]),
                        sizeof(xyzgIK));
                        if (xyzgIK[0] == -1) {
                          jsonFeedback.clear();
                          jsonFeedback["T"] = -CMD_XYZG_CTRL;
                          jsonFeedback["ik"] = xyzgIK[0];
                          for (int i = 0; i < JOINTS_NUM; i++) {
                            jsonFeedback["xyzg"][i] = xyzgIK[i + 1];
                          }
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_FPV_ABS_CTRL:
                        memcpy(rbzgIKFeedback, 
                               jointsCtrl.linkArmFPVIK(jsonCmdInput["rbzg"][0],
                                                      jsonCmdInput["rbzg"][1],
                                                      jsonCmdInput["rbzg"][2],
                                                      jsonCmdInput["rbzg"][3]), 
                               sizeof(rbzgIKFeedback));
                        if (rbzgIKFeedback[0] == -1) {
                          jsonFeedback.clear();
                          jsonFeedback["T"] = -CMD_FPV_ABS_CTRL;
                          jsonFeedback["ik"] = rbzgIKFeedback[0];
                          for (int i = 0; i < JOINTS_NUM; i++) {
                            jsonFeedback["rbzg"][i] = rbzgIKFeedback[i + 1];
                          }
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_SMOOTH_XYZG_CTRL:
                        memcpy(xyzgIKFeedback, 
                          jointsCtrl.smoothXYZGCtrl(jsonCmdInput["xyzg"][0],
                                                    jsonCmdInput["xyzg"][1],
                                                    jsonCmdInput["xyzg"][2],
                                                    jsonCmdInput["xyzg"][3],
                                                    jsonCmdInput["spd"]), 
                          sizeof(xyzgIKFeedback));
                        if (xyzgIKFeedback[0] == -1) {
                          jsonFeedback.clear();
                          jsonFeedback["T"] = -CMD_SMOOTH_XYZG_CTRL;
                          jsonFeedback["ik"] = xyzgIKFeedback[0];
                          for (int i = 0; i < JOINTS_NUM; i++) {
                            jsonFeedback["xyzg"][i] = xyzgIKFeedback[i + 1];
                          }
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_SMOOTH_FPV_ABS_CTRL:
                        memcpy(rbzgIKFeedback, 
                               jointsCtrl.smoothFPVAbsCtrl(jsonCmdInput["rbzg"][0],
                                                           jsonCmdInput["rbzg"][1],
                                                           jsonCmdInput["rbzg"][2],
                                                           jsonCmdInput["rbzg"][3],
                                                           jsonCmdInput["spd"],
                                                           jsonCmdInput["br"]), 
                               sizeof(rbzgIKFeedback));
                        if (rbzgIKFeedback[0] == -1) {
                          jsonFeedback.clear();
                          jsonFeedback["T"] = -CMD_FPV_ABS_CTRL;
                          jsonFeedback["ik"] = rbzgIKFeedback[0];
                          for (int i = 0; i < JOINTS_NUM; i++) {
                            jsonFeedback["rbzg"][i] = rbzgIKFeedback[i + 1];
                          }
                          serializeJson(jsonFeedback, outputString);
                          msg(outputString);
                        }
                        break;
  case CMD_SET_MAX_JOINTS_SPEED:
                        jointsCtrl.setMaxJointsSpeed(jsonCmdInput["spd"]);
                        break;
  case CMD_GET_JOINT_FB_RADS:
                        memcpy(jointFBRads, jointsCtrl.getJointFBRads(), sizeof(jointFBRads));
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_GET_JOINT_FB_RADS;
                        for (int i = 0; i < JOINTS_NUM; i++) {
                          jsonFeedback["fb-rads"][i] = jointFBRads[i];
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_GET_JOINT_GOAL_RADS:
                        memcpy(jointsGoalBuffer, jointsCtrl.getJointGoalRads(), sizeof(jointsGoalBuffer));
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_GET_JOINT_GOAL_RADS;
                        for (int i = 0; i < JOINTS_NUM; i++) {
                          jsonFeedback["goal-rads"][i] = jointsGoalBuffer[i];
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_GET_XYZG_IK:
                        memcpy(xyzgIK, jointsCtrl.getXYZGIK(), sizeof(xyzgIK));
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_GET_XYZG_IK;
                        for (int i = 0; i < JOINTS_NUM + 1; i++) {
                          jsonFeedback["xyzg"][i] = xyzgIK[i];
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_GET_RBZG_IK:
                        memcpy(rbzgIK, jointsCtrl.getRBZGIK(), sizeof(rbzgIK));
                        jsonFeedback.clear();
                        jsonFeedback["T"] = -CMD_GET_RBZG_IK;
                        for (int i = 0; i < JOINTS_NUM + 1; i++) {
                          jsonFeedback["rbzg"][i] = rbzgIK[i];
                        }
                        serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_SET_LINK_ARM_FEEDBACK_FLAG:
                        if (jsonCmdInput["flag"] == 0) {
                          jointsCtrl.setLinkArmFeedbackFlag(false, jsonCmdInput["hz"]);
                        } else if (jsonCmdInput["flag"] == 1) {
                          jointsCtrl.setLinkArmFeedbackFlag(true, jsonCmdInput["hz"]);
                        }
                        break;
  case CMD_CONST_CTRL:
                        if (jsonCmdInput["flag"] == 0) {
                          jointsCtrl.constantCtrl(false, -1, 0);
                        } else if (jsonCmdInput["flag"] == 1) {
                          jointsCtrl.constantCtrl(true, jsonCmdInput["axis"], jsonCmdInput["delta"]);
                        }
                        break;
  case CMD_JOINT_CALIB:
                        jointsCtrl.setJointsZeroPosArray(jointsZeroPos);
                        jointsCtrl.torqueLockMode = false;
                        jointsCtrl.fineTuningMode = true;
                        jointsCtrl.allLedCtrl(40, 255, 32, 0);
                        jointsCtrl.torqueLock(254, 0);
                        screenCtrl.changeSingleLine(1, "-----o---o     Manual", 0);
                        screenCtrl.changeSingleLine(2, "     |   | Joint Pose", 0);
                        screenCtrl.changeSingleLine(3, "     oo--o Status<OK>", 0);
                        screenCtrl.changeSingleLine(4, "then longPress <Down>", 1);
                        break;






  case CMD_HUB_MOTOR_CTRL:
                        jointsCtrl.hubMotorCtrl(jsonCmdInput["A"], 
                                                jsonCmdInput["B"], 
                                                jsonCmdInput["C"], 
                                                jsonCmdInput["D"]);
                        break;





  case CMD_SET_SINGLE_COLOR:
                        jointsCtrl.singleLedCtrl(jsonCmdInput["id"],
                                                 jsonCmdInput["set"][0],
                                                 jsonCmdInput["set"][1],
                                                 jsonCmdInput["set"][2],
                                                 jsonCmdInput["set"][3]);
                        break;
  case CMD_SET_ALL_COLOR:
                        jointsCtrl.allLedCtrl(jsonCmdInput["id"],
                                              jsonCmdInput["set"][0],
                                              jsonCmdInput["set"][1],
                                              jsonCmdInput["set"][2]);
                        break;
  case CMD_DISPLAY_SINGLE:
                        screenCtrl.changeSingleLine(jsonCmdInput["line"], 
                                                    jsonCmdInput["text"], 
                                                    jsonCmdInput["update"]);
                        break;
  case CMD_DISPLAY_UPDATE:
                        screenCtrl.updateFrame();
                        break;
                        
  case CMD_DISPLAY_FRAME:
                        screenCtrl.changeSingleLine(1, jsonCmdInput["l1"], false);
                        screenCtrl.changeSingleLine(2, jsonCmdInput["l2"], false);
                        screenCtrl.changeSingleLine(3, jsonCmdInput["l3"], false);
                        screenCtrl.changeSingleLine(4, jsonCmdInput["l4"], true);
                        break;
  case CMD_DISPLAY_CLEAR:
                        screenCtrl.clearDisplay();
                        break;
  case CMD_BUZZER_CTRL:
                        tone(BUZZER_PIN, jsonCmdInput["freq"]);
                        tuneStartTime = millis();
                        while (millis() - tuneStartTime < jsonCmdInput["duration"]) {
                          if (breakloop) {
                            noTone(BUZZER_PIN);
                            digitalWrite(BUZZER_PIN, HIGH);
                            break;
                          }
                          delay(1); // Keep scheduler/idle tasks running during long tones.
                        }
                        noTone(BUZZER_PIN);
                        digitalWrite(BUZZER_PIN, HIGH);
                        break;
  // case CMD_BUTTONS:
  //                       buttonInteractionCtrl(jsonCmdInput["L"],
  //                                             jsonCmdInput["I0"],
  //                                             jsonCmdInput["I1"],
  //                                             jsonCmdInput["I2"]);
  //                       break;
  case CMD_NODE_CHANG_ID:
                        jointsCtrl.ttlnChangeID(jsonCmdInput["old"],
                                                jsonCmdInput["new"]);
                        break;
  case CMD_NODE_CTRL_PWM:
                        jointsCtrl.ttlnCtrlPWM(jsonCmdInput["id"],
                                               jsonCmdInput["ch"],
                                               jsonCmdInput["pwm"]);
                        break;
  case CMD_NODE_SINGLE_LED:
                        jointsCtrl.ttlnCtrlSingleLed(jsonCmdInput["id"],
                                                     jsonCmdInput["ch"],
                                                     jsonCmdInput["r"],
                                                     jsonCmdInput["g"],
                                                     jsonCmdInput["b"]);
                        break;
  case CMD_NODE_FLUSH:
                        jointsCtrl.ttlnLedFlush(jsonCmdInput["id"],
                                                jsonCmdInput["num"]);
                        break;
  case CMD_NODE_CTRL_ALL_LED:
                        jointsCtrl.ttlnCtrlAllLed(jsonCmdInput["id"],
                                                  jsonCmdInput["num"],
                                                  jsonCmdInput["r"],
                                                  jsonCmdInput["g"],
                                                  jsonCmdInput["b"]);
                        break;


  case CMD_FORMAT_FLASH:
    filesCtrl.flash();
    break;

  case CMD_SET_WIFI_MODE:
    applyWifiSettings(jsonCmdInput,jsonFeedback,!replayingBoot);
    lyo_d42CanResult(jsonCmdInput,jsonFeedback);
    break;
  case CMD_WIFI_INFO:
                        outputString = filesCtrl.findCmdByType("boot", CMD_SET_WIFI_MODE);
                        deserializeJson(jsonFeedback, outputString);
                        jsonFeedback.remove("channel");
                        jsonFeedback["actual_channel"]=wireless.networkStatus().channel;
                        jsonFeedback.remove("ap_password");
                        jsonFeedback.remove("sta_password");
                        outputString = ""; serializeJson(jsonFeedback, outputString);
                        msg(outputString);
                        break;
  case CMD_GET_AP_IP:
                        outputString = wireless.getAPIP();
                        jsonFeedback["ap_ip"] = outputString;
                        msg(outputString);
                        break;
  case CMD_GET_STA_IP:
                        outputString = wireless.getSTAIP();
                        jsonFeedback["sta_ip"] = outputString;
                        msg(outputString);
                        break;



  case CMD_INIT_ESP_NOW:
                        wireless.espnowInit(jsonCmdInput["longrange"]);
                        break;
  case CMD_SET_ESP_NOW_MODE:
  case CMD_ADD_MAC:
  case 416: case 417: case 418: case 419: case 420: case CMD_DELETE_MAC: {
    wireless.command(jsonCmdInput,jsonFeedback,replayingBoot?nullptr:saveBootDocument);
    jsonFeedback.remove("config");
    break;
  }
  case CMD_GET_MAC:
                        outputString = wireless.getMac();
                        jsonFeedback["mac"] = outputString;
                        msg(outputString);
                        break;
  case CMD_ESP_NOW_SEND:
                        jsonFeedback["ok"]=wireless.sendEspNow(jsonCmdInput["mac"], jsonCmdInput["data"]);
                        break;
  case CMD_CAN_SEND:
                        jsonFeedback["ok"]=sendJsonAsCAN(jsonCmdInput);
                        if(!jsonFeedback["ok"].as<bool>()) jsonFeedback["error"]="CAN 2.0A requires id 0..2047, ext false, data 0..8 bytes; or TX queue unavailable";
                        break;



  case CMD_ESP32_REBOOT:
                        ESP.restart();
                        break;
  case CMD_RESET:
                        filesCtrl.flash();
                        break;
  case CMD_GET_MSG_OUTPUT:
                        jsonFeedback["echo"] = echoMsgFlag;
                        jsonFeedback["uart"] = uartMsgFlag;
                        jsonFeedback["usb"] = usbMsgFlag;
                        getMsgStatus();
                        break;
  case CMD_SET_MSG_OUTPUT:
    applyMessageOutputs(jsonCmdInput,jsonFeedback,!replayingBoot);
    break;
  case CMD_SERIAL_FORWARDING:
                        if (jsonCmdInput["sf"] == 1){
                          serialForwarding = true;
                        } else if (jsonCmdInput["sf"] == 0) {
                          serialForwarding = false;
                        }
                        break;
  
  case CMD_TEST:
                        jointsCtrl.setBaudRate(1000000);
                        // jointsCtrl.stepsCtrlSC(254, 200, 0, 0, true);
                        jointsCtrl.stepsCtrlSMST(254, 0, 0, 0, true);
                        msg("test - 1");
                        delay(2000);
                        // jointsCtrl.stepsCtrlSC(254, 800, 0, 0, true);
                        jointsCtrl.stepsCtrlSMST(254, 4000, 0, 0, true);
                        msg("test - 2");
                        delay(2000);
                        // jointsCtrl.stepsCtrlSC(254, 200, 0, 0, true);
                        jointsCtrl.stepsCtrlSMST(254, 0, 0, 0, true);
                        msg("test - 3");
                        delay(2000);
                        // jointsCtrl.stepsCtrlSC(254, 800, 0, 0, true);
                        jointsCtrl.stepsCtrlSMST(254, 4000, 0, 0, true);
                        msg("test - 4");
                        break;
  
  default:
    jsonFeedback["ok"] = false;
    jsonFeedback["error"] = "unsupported_command";
    break;
  }
  if (!replayingBoot && idType>=411 && idType<=420 && !jsonCmdInput["rid"].is<uint32_t>()) publishResult(jsonFeedback);
  if (jsonCmdInput["rid"].is<uint32_t>()) {
    // Shared HTTP/WS results must not expose Wi-Fi credentials.
    jsonFeedback.remove("ap_password");
    jsonFeedback.remove("sta_password");
    jsonFeedback["rid"] = jsonCmdInput["rid"];
    jsonFeedback["command_T"] = jsonCmdInput["T"];
    jsonFeedback["dispatched"] = true;
    publishResult(jsonFeedback);
  }
}


// Keep Arduino's 2 KiB USB event stack out of JSON parsing. Backpressure on
// this bounded queue preserves ordering instead of overwriting unclassified input.
void usbCdcEvent(void*, esp_event_base_t base, int32_t id, void* arg) {
  if (base != ARDUINO_USB_CDC_EVENTS) return;
  UsbRxEvent event{UsbRxKind::data, 0, millis()};
  auto* info = static_cast<arduino_usb_cdc_event_data_t*>(arg);
  if (id == ARDUINO_USB_CDC_RX_EVENT) {
    event.length = info->rx.len;
  } else if (id == ARDUINO_USB_CDC_RX_OVERFLOW_EVENT) {
    usbRxLostBytes.fetch_add(info->rx_overflow.dropped_bytes);
    event.kind = UsbRxKind::loss;
  } else if (id == ARDUINO_USB_CDC_DISCONNECTED_EVENT) {
    event.kind = UsbRxKind::disconnect;
  } else {
    return;
  }
  xQueueSend(usbRxEvents, &event, portMAX_DELAY);
}

void processUsbEvent(const UsbRxEvent& event, CommandLineBuffer<CMD_MAX_LEN>& line, bool& gap) {
  if (event.kind != UsbRxKind::data) {
    gap = event.kind == UsbRxKind::loss;
    line.reset(gap);
    return;
  }
  // In this Arduino core overflow is posted BEFORE the RX event for the
  // retained prefix (if any). Discard partial lines on both sides of the gap.
  size_t remaining = event.length;
  uint8_t bytes[64];
  while (remaining) {
    const size_t want = remaining < sizeof(bytes) ? remaining : sizeof(bytes);
    const size_t n = nativeCdc().read(bytes, want);
    if (!n || n > want) {
      line.reset(true);
      return;
    }
    for (size_t i = 0; i < n; ++i) {
      line.push(bytes[i], [&](const char* json) { parseAndSubmit(json, event.received); });
    }
    remaining -= n;
  }
  if (gap) {
    line.reset(true);
    gap = false;
  }
}

void usbRxTask(void*) {
  CommandLineBuffer<CMD_MAX_LEN> line;
  bool gap = false;
  size_t burstBytes = 0;
  for (;;) {
    UsbRxEvent event;
    xQueueReceive(usbRxEvents, &event, portMAX_DELAY);
    processUsbEvent(event, line, gap);
    // Yield even if the sender keeps the FIFO permanently ready.
    burstBytes += event.length;
    if (burstBytes >= 1024) {
      vTaskDelay(1);
      burstBytes = 0;
    }
  }
}

void serialCtrl() {
  if(Serial0.available()>0) lastControlActivity.store(millis());
  if (serialForwarding) {
    BusGuard busGuard;
    // Serial0 -> Serial1
    int budget = 128;
    while (budget-- > 0 && Serial0.available() && Serial1.availableForWrite() > 0) {
      Serial1.write(uint8_t(Serial0.read()));
    }
    // Serial1 -> Serial0
    budget = 128;
    while (budget-- > 0 && Serial1.available() && Serial0.availableForWrite() > 0) {
      Serial0.write(uint8_t(Serial1.read()));
    }
  } else {
    static CommandLineBuffer<CMD_MAX_LEN> line;
    int remaining = Serial0.available();
    while (remaining-- > 0) {
      int value = Serial0.read();
      if (value < 0) break;
      line.push(static_cast<char>(value), addJsonCmd2Queue);
    }
  } 
}

static unsigned long executeCount = 0;
static unsigned long lastPrintTime = 0;
const unsigned long PRINT_INTERVAL = 5000;
void printExecuteFrequency() {
  executeCount++;
  unsigned long currentTime;
  currentTime = millis();
  if (currentTime - lastPrintTime >= PRINT_INTERVAL) {
    float frequency = (float)executeCount / (PRINT_INTERVAL / 1000.0f);
    usbOutput.println(frequency);
    lastPrintTime = currentTime;
    executeCount = 0;
  }
}


void loop() {
  // unsigned long startMicros = micros();
#ifndef TTL_ADAPTER_MACHINE
  serialCtrl();
#endif

  // CAN reception runs independently of mission execution.
  // unsigned long endMicros = micros();
  // unsigned long elapsedTime = endMicros - startMicros;
  // usbOutput.println(elapsedTime);

#ifdef UART0_AS_SBUS
  if (sbus.Read()) {
    /* Grab the received data */
    sbusData = sbus.data();
    /* Display the received data */
    for (int8_t i = 0; i < sbusData.NUM_CH; i++) {
      usbOutput.print(sbusData.ch[i]);
      usbOutput.print("\t");
    }
    /* Display lost frames and failsafe data */
    usbOutput.print(sbusData.lost_frame);
    usbOutput.print("\t");
    usbOutput.println(sbusData.failsafe);

    float speed_limit = 1.0;
    if (sbusData.ch[4] < 300) {
      speed_limit = 0.33;
    } else if (sbusData.ch[4] == 1002) {
      speed_limit = 0.66;
    } else if (sbusData.ch[4] > 1700) {
      speed_limit = 1.0;
    }

    float speed_input = constrain(float(sbusData.ch[2] - SBUS_MID)/SBUS_RAN, -1.0, 1.0);
    float turn_input = - constrain(float(sbusData.ch[3] - SBUS_MID)/SBUS_RAN, -1.0, 1.0);

    float left_speed = (speed_input) * speed_limit * 6000.0 - (turn_input * 0.33 * 6000.0);
    float right_speed = (speed_input) * speed_limit * 6000.0 + (turn_input * 0.33 * 6000.0);

    jointsCtrl.hubMotorCtrl(left_speed, -(right_speed), right_speed, left_speed);
  }
#endif

#ifdef USE_ROBOTIC_ARM
  static unsigned long lastFeedbackTime = 0;
  if (jointsCtrl.linkArmFeedbackFlag && (millis() - lastFeedbackTime >= (1000 / jointsCtrl.linkArmFeedbackHz)) && !jointsCtrl.espnowLeader && wireless.getEspNowMode() == 0) {
    lastFeedbackTime = millis();
    memcpy(jointFBRads, jointsCtrl.getJointFBRads(), sizeof(jointFBRads));
    memcpy(jointFBTorques, jointsCtrl.getLinkArmTorqueSC(), sizeof(jointFBTorques));
    jsonFeedback.clear();
    jsonFeedback["T"] = -CMD_GET_JOINT_FB_RADS;
    jsonFeedback["fpv"][0] = jointsCtrl.rbzgIK[0];
    for (int i = 0; i < JOINTS_NUM; i++) {
      jsonFeedback["rads"][i] = String(jointFBRads[i], 3).toDouble();
      jsonFeedback["tors"][i] = jointFBTorques[i];
      jsonFeedback["fpv"][i+1] = jointsCtrl.rbzgIK[i+1];
    }
    serializeJson(jsonFeedback, outputString);
    // ws.textAll(outputString);
    msg(outputString);
  }

  if (jointsCtrl.sbusCtrl && !jointsCtrl.espnowLeader && wireless.getEspNowMode() == 0) {
    jointsCtrl.readSBUS();
    if (jointsCtrl.sbus[8] == SBUS_MAX) {
      jointsCtrl.fpv_r = 260.5;
      jointsCtrl.fpv_b = 0;
      jointsCtrl.fpv_z = 122.38;
      jointsCtrl.fpv_g = 0;
      jointsCtrl.linkArmFPVIK(260.5, 0, 122.38, 0);
    } else if (jointsCtrl.sbus[7] == SBUS_MAX) {
      jointsCtrl.torqueLock(254, 0);
    } else {
      if (jointsCtrl.sbus[0] == 0) {
        jointsCtrl.fpv_z = jointsCtrl.rbzgIK[3] + (SBUS_MID - jointsCtrl.sbus[2])*0.0036;
        jointsCtrl.fpv_b = jointsCtrl.rbzgIK[2] + (jointsCtrl.sbus[1] - SBUS_MID)*0.000018;
        jointsCtrl.fpv_r = jointsCtrl.mapDouble(jointsCtrl.sbus[10], SBUS_MAX, SBUS_MIN, 0, 320);
        if (jointsCtrl.sbus[6] == SBUS_MIN) {
          jointsCtrl.torqueLock(SERVO_ARRAY_3, 0);
        } else if (jointsCtrl.sbus[6] == SBUS_MID) {
          jointsCtrl.fpv_g = GRIPPER_OPEN;
        } else if (jointsCtrl.sbus[6] == SBUS_MAX) {
          jointsCtrl.fpv_g = GRIPPER_CLOSE;
        }

        jointsCtrl.linkArmFPVIK(jointsCtrl.fpv_r, jointsCtrl.fpv_b, jointsCtrl.fpv_z, jointsCtrl.fpv_g);

        float speed_limit = 1.0;
        if (jointsCtrl.sbus[5] == SBUS_MIN) {
          speed_limit = 0.33;
        } else if (jointsCtrl.sbus[5] == SBUS_MID) {
          speed_limit = 0.66;
        } else if (jointsCtrl.sbus[5] == SBUS_MAX) {
          speed_limit = 1.0;
        }

        double speed_input = constrain(float(jointsCtrl.sbus[3] - SBUS_MID)/SBUS_RAN, -1.0, 1.0);
        double turn_input = - constrain(float(jointsCtrl.sbus[4] - SBUS_MID)/SBUS_RAN, -1.0, 1.0);

        int left_speed = (speed_input) * speed_limit * 6000.0 - (turn_input * 0.33 * 6000.0);
        int right_speed = (speed_input) * speed_limit * 6000.0 + (turn_input * 0.33 * 6000.0);

        delay(2);
        jointsCtrl.hubMotorCtrl(left_speed, right_speed, right_speed, left_speed);
        delay(2);
      } else {
        jointsCtrl.hubMotorCtrl(0, 0, 0, 0);
        jointsCtrl.torqueLock(254, 0);
      }
    }
  }

  if (jointsCtrl.espnowLeader && !jointsCtrl.sbusCtrl) {
    // jsonFeedback.clear();
    // jsonFeedback["T"] = CMD_LINK_ARM_SC_JOINTS_CTRL_RAD;
    // jsonFeedback["rad"][0] = jointFBRads[0];
    // jsonFeedback["rad"][1] = jointFBRads[1];
    // jsonFeedback["rad"][2] = jointFBRads[2];
    // jsonFeedback["rad"][3] = jointFBRads[3];
    // wireless.sendEspNowJson(broadcastAddress, jsonFeedback);
    memcpy(jointsRelativesSteps, jointsCtrl.getRelativeSteps(), sizeof(jointsRelativesSteps));
    wireless.sendEspNowSteps(broadcastAddress, jointsRelativesSteps[0], jointsRelativesSteps[1], jointsRelativesSteps[2], jointsRelativesSteps[3]);
  }

  if (!jointsCtrl.sbusCtrl && wireless.getEspNowMode() == 0 && !jointsCtrl.espnowLeader) {
    jointsCtrl.constantCtrlLoop();
  }
#endif


  DualSlot::Item item;bool pending;
  portENTER_CRITICAL(&commandMux);pending=commandSlots.pop(item);portEXIT_CRITICAL(&commandMux);
  if(pending) {
    JsonDocument command;
    if(!deserializeJson(command,item.json)) {
      if(command["_web"].is<uint32_t>()) {
        const auto elapsed=int32_t(millis()-item.received);
        const uint32_t age=elapsed>0?uint32_t(elapsed):0;
        if(age>WebControl::maxQueueMs.load())WebControl::maxQueueMs=age;
      }
      commandReceived=item.received;commandTimestampValid=true;
      jsonCmdReceiveHandler(command);
      commandReceived=0;commandTimestampValid=false;
    }
  }

  // Chassis UI requests compact telemetry; no periodic legacy T50 broadcast.

  // Network cleanup is independent of the deferred OLED refresh.
  static uint32_t cleanupAt=0;
  if(uint32_t(millis()-cleanupAt)>=3000) {cleanupAt=millis();ws.cleanupClients(4);}
  // printExecuteFrequency();

  if(wireless.getEspNowMode() != 0) {
    jointsCtrl.relativeStepsCtrl(espNowPacket[0], espNowPacket[1], espNowPacket[2], espNowPacket[3]);
  }

#ifdef CAN_BUS_MACHINE
  canTestMachine();
#endif
#ifdef TTL_ADAPTER_MACHINE
  msg("TTL Adapter Test");
  jointsCtrl.ttlTestMachine();
#endif
  delay(1); // Continuous command/serial traffic must not starve idle tasks.
}

