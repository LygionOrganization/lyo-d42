#include "UsbOutput.h"
#include "Wireless.h"
#include "EspNowPolicy.h"
#include "WifiPolicy.h"
#include <algorithm>

JsonCommandCallback jsonCommandCallback = nullptr;
RelativeStepsCtrlCallback relativeStepsCtrlCallback = nullptr;;
Wireless* g_pThis = nullptr;

#define WIFI_MODE_NONE 0
#define WIFI_MODE_AP_STA 1

JsonDocument jsonCmdReceiveEspnow;

#ifndef ESP_NOW_SYNC
typedef struct struct_message {
    char message[250];
  } struct_message;
#else
typedef struct struct_message {
    int j0;
    int j1;
    int j2;
    int j3;
  } struct_message;
#endif
struct_message espNowMessage;
struct_message espNowMegsRecv;
esp_now_peer_info_t peerInfo;

int wifiMode = 1;
int maxClients = 1;
bool statusAP = false;
bool statusSTA = false;

bool Wireless::setAP(String ssid, String password, int wifiChannel) {
    if (wifiMode == WIFI_MODE_NONE) {
        usbOutput.println("WiFi mode is None, skip configuring Access Point");
        Serial0.println("WiFi mode is None, skip configuring Access Point");
        return false;
    }
    if (ssid.length() == 0) {
        usbOutput.println("SSID is empty, skip configuring Access Point");
        Serial0.println("SSID is empty, skip configuring Access Point");
        return false;
    }
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(ssid.c_str(), password.c_str(), wifiChannel, 0, maxClients);
    if (WiFi.softAPIP()) {
        usbOutput.println("Access Point started");
        usbOutput.print("IP Address: ");
        usbOutput.println(WiFi.softAPIP());
        Serial0.println("Access Point started");
        Serial0.print("IP Address: ");
        Serial0.println(WiFi.softAPIP());
        return true;
    } else {
        usbOutput.println("Failed to start Access Point");
        Serial0.println("Failed to start Access Point");
        return false;
    }
}

bool Wireless::setSTA(String ssid, String password) {
    WiFi.disconnect(false, false);
    staConfigured = !ssid.isEmpty();
    staStarted = millis();
    if (!staConfigured || wifiMode == WIFI_MODE_NONE) return true;
    WiFi.setAutoReconnect(false);
    WiFi.begin(ssid.c_str(), password.c_str());
    return true; // Connection proceeds in the Wi-Fi task.
}

String Wireless::getSTAState() { return networkStatus().state; }
Wireless::NetworkStatus Wireless::networkStatus() {
    std::lock_guard<std::mutex> lock(networkMutex); return cached;
}
bool Wireless::tryDisplayStatus(NetworkStatus& out, bool displayedRadioOff, bool radioChangesOnly) {
    std::unique_lock<std::mutex> lock(networkMutex,std::try_to_lock);
    if(!lock.owns_lock()) return false;
    if(radioChangesOnly && (cached.phase=="off")==displayedRadioOff) return false;
    out=cached;
    return true;
}
bool Wireless::setWifiMode(int mode, String ap, String pass, int, String sta, String password) {
    if(!configQueue) configQueue=xQueueCreate(1,sizeof(WifiConfig));
    if(!configQueue)return false;
    WifiConfig c{};c.mode=mode;
    ap.toCharArray(c.ap,sizeof(c.ap));pass.toCharArray(c.pass,sizeof(c.pass));
    sta.toCharArray(c.sta,sizeof(c.sta));password.toCharArray(c.password,sizeof(c.password));
    return xQueueOverwrite(configQueue,&c)==pdTRUE;
}
void Wireless::startNetworkTask() {
    if(xTaskCreate([](void* p){for(;;){auto* self=static_cast<Wireless*>(p);self->networkTick();vTaskDelay(pdMS_TO_TICKS(self->phase>=4||!wifiMode?1000:100));}},
        "WifiStartup",6144,this,1,nullptr)!=pdPASS) {
        std::lock_guard<std::mutex> lock(networkMutex);cached.state="failed";cached.phase="task failed";
    }
}
void Wireless::networkTick() {
    if(configQueue && xQueueReceive(configQueue,&active,0)==pdTRUE) {
        // Serialize driver lifetime against commands inspecting/modifying peers.
        std::lock_guard<std::recursive_mutex> radioLock(mutex);
        WiFi.setAutoReconnect(false);WiFi.disconnect(false,false);
        esp_wifi_scan_stop();WiFi.scanDelete();
        wifiMode=active.mode;connectedOnce=false;everConnected=false;networkAt=millis();
        if(!wifiMode) {
            radioReady=false;
            if(initialized){esp_now_deinit();initialized=false;}
            if(auto queue=rxQueue.load())xQueueReset(queue);
            WiFi.mode(WIFI_OFF);phase=0;
        }
        else {
            if(!WiFi.mode(WIFI_STA)) {
                radioReady=false;phase=5;
                std::lock_guard<std::mutex> lock(networkMutex);
                cached.state="failed";cached.phase="radio init failed";return;
            }
            WiFi.setSleep(false);radioReady=true;
            espnowInit(false);
            {std::lock_guard<std::recursive_mutex> lock(mutex);
             if(initialized)for(auto& mac:knownMacs){esp_now_peer_info_t peer{};memcpy(peer.peer_addr,mac.data(),6);peer.ifidx=WIFI_IF_STA;if(!radioPeerExists(peer.peer_addr) && esp_now_add_peer(&peer)!=ESP_OK)jsonEnabled=false;}}
            // WiFi.mode has initialized esp_netif/lwIP. Do not start TCP in setup().
            if(!servicesStarted && networkReadyCallback){networkReadyCallback();servicesStarted=true;}
            staConfigured=active.sta[0]!=0;
            if(staConfigured){WiFi.begin(active.sta,active.password);phase=1;}
            else {WiFi.scanNetworks(true);phase=2;}
        }
    }
    if(wifiMode && radioReady) {
        if(phase==1 && WiFi.status()==WL_CONNECTED && WiFi.localIP()) {selectedChannel=WiFi.channel();connectedOnce=true;everConnected=true;phase=3;}
        if(phase==1 && WifiStartup::transition(phase,false,true,millis()-networkAt)==2) {
            WiFi.disconnect(false,false);WiFi.scanNetworks(true);phase=2;
        }
        if(phase==2) {
            int n=WiFi.scanComplete();
            if(WifiStartup::transition(phase,false,n==WIFI_SCAN_RUNNING,millis()-networkAt)==3) {
                WifiChannelScores scores;
                for(int i=0;i<n;++i)scores.add(WiFi.channel(i),WiFi.RSSI(i));
                selectedChannel=scores.best();
                {std::lock_guard<std::mutex> lock(networkMutex);cached.busy=scores.busy();}
                esp_wifi_scan_stop();WiFi.scanDelete();phase=3;
            }
        }
        if(phase==3) {
            bool ok=WiFi.softAP(active.ap,active.pass,selectedChannel,0,1);
            if(ok && requestedLongRange)espnowInit(true);
            phase=ok?4:5; // One bounded attempt; failure never restarts the robot.
        }
        if(phase==4 && connectedOnce && WiFi.status()!=WL_CONNECTED) {
            WiFi.disconnect(false,false);connectedOnce=false;
            // No reconnect or scan after startup. AP retains the last shared channel.
        }
    }
    if(wifiMode && !radioReady)return;
    NetworkStatus status;status.ssid=active.ap;
    status.ap=wifiMode?WiFi.softAPIP().toString():"";
    status.sta=WiFi.status()==WL_CONNECTED&&WiFi.localIP()?WiFi.localIP().toString():"";
    status.channel=wifiMode?WiFi.channel():0;
    status.staRssi=getRSSI_STA();status.apRssi=wifiMode?getRSSI_AP():1;
    status.phase=!wifiMode?"off":phase==1?"connecting":phase==2?"scanning":phase==5?"AP failed":"ready";
    status.state=!wifiMode?"disabled":!staConfigured?"unconfigured":!status.sta.isEmpty()?"connected":phase==1?"connecting":everConnected?"disconnected":"failed";
    std::lock_guard<std::mutex> lock(networkMutex);status.busy=cached.busy;cached=status;
}

int Wireless::getRSSI_STA() {
    if (WiFi.status() == WL_CONNECTED) {
        int rssi = WiFi.RSSI();
        return rssi;
    } else {
        return 1;
    }
}

int Wireless::getRSSI_AP() {
    wifi_sta_list_t stationList{};
    if(esp_wifi_ap_get_sta_list(&stationList)!=ESP_OK || !stationList.num)return 1;
    return stationList.sta[0].rssi;
}

String Wireless::getAPIP() {
    if (WiFi.softAPIP()) {
        return WiFi.softAPIP().toString();
    } else {
        return "";
    }
}

String Wireless::getSTAIP() {
    if (WiFi.status() == WL_CONNECTED && WiFi.localIP()) {
        return WiFi.localIP().toString();
    } else {
        return "";
    }
}



void Wireless::printKnownMacs() {
    usbOutput.println("--- Known MAC Addresses ---");
    if (knownMacs.empty()) {
        usbOutput.println("Empty");
        return;
    }
    for (size_t i = 0; i < knownMacs.size(); ++i) {
        usbOutput.print("Index ");
        usbOutput.print(i);
        usbOutput.print(": ");
        for (int j = 0; j < 6; ++j) {
            usbOutput.printf("%02X", knownMacs[i][j]);
            if (j < 5) usbOutput.print(":");
        }
        usbOutput.println();
    }
    usbOutput.println("--------------------------");
}

bool Wireless::isKnownMac(const uint8_t *mac) {
    for (const auto& knownMac : knownMacs) {
        if (memcmp(knownMac.data(), mac, 6) == 0) {
            return true;
        }
    }
    return false;
}

void Wireless::OnDataRecv(const uint8_t *mac_addr, const uint8_t *data, int data_len) {
    // Wi-Fi callback only copies bounded data; parsing, USB and commands run in a task.
    auto queue=rxQueue.load();
    if (!radioReady || receiveMode.load()==0 || !queue || data_len < 1 || data_len > 250) return;
    Packet p{}; memcpy(p.mac, mac_addr, 6);
    memcpy(p.text, data, data_len); p.text[249] = 0;
    if (xQueueSend(queue, &p, 0) != pdTRUE) ++dropped;
}

void IRAM_ATTR Wireless::staticRecvCallback(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len) {
    if (g_pThis) {
        g_pThis->OnDataRecv(info->src_addr, incomingData, len);
    }
}

void Wireless::espnowInit(bool longRange) {
    if(longRange)requestedLongRange=true;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!radioReady)return;
    longRange=requestedLongRange.load();
    if (!rxQueue) rxQueue = xQueueCreate(16, sizeof(Packet));
    if (!rxQueue) return;
    if (longRange) {
        if (esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N | WIFI_PROTOCOL_LR) == ESP_OK) {
            usbOutput.println("Long Range Mode enabled for STA");
        } else {
            usbOutput.println("Failed to enable Long Range Mode for STA");
        }

        if (esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N | WIFI_PROTOCOL_LR) == ESP_OK) {
            usbOutput.println("Long Range Mode enabled for AP");
        } else {
            usbOutput.println("Failed to enable Long Range Mode for AP");
        }
    }

    if (initialized) return;
    if (esp_now_init() != ESP_OK) {
        usbOutput.println("Error initializing ESP-NOW");
        return;
    }

    initialized = true;
    g_pThis = this;
    esp_now_register_recv_cb(staticRecvCallback);

    // example for adding known MACs
    // MacAddress defaultMac1 = {0x24, 0x6F, 0x28, 0xAB, 0xCD, 0xEF};
    // MacAddress defaultMac2 = {0x24, 0x6F, 0x28, 0x12, 0x34, 0x56};

    // knownMacs.push_back(defaultMac1);
    // knownMacs.push_back(defaultMac2);
}

int Wireless::getEspNowMode() {
    return receiveMode;
}

bool Wireless::setEspNowMode(int mode) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (mode == 0) {
        receiveMode = 0;
        return true;
    } else if (mode == 1) {
        receiveMode = 1;
        return true;
    } else {
        return false;
    }
}

String Wireless::macToString(uint8_t mac[6]) {
    char macStr[18]; // 6 pairs of 2 characters + null terminator
    snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X", 
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(macStr);
}

String Wireless::getMac() { return WiFi.macAddress(); }

void Wireless::macStringToByteArray(const String& macString, uint8_t* byteArray) {
    for (int i = 0; i < 6; i++) {
      byteArray[i] = strtol(macString.substring(i * 3, i * 3 + 2).c_str(), NULL, 16);
    }
    return;
}

bool Wireless::sendEspNowSteps(uint8_t mac[6], int j0, int j1, int j2, int j3) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!radioReady || !initialized)return false;
#ifdef ESP_NOW_SYNC
    espNowMessage.j0 = j0;
    espNowMessage.j1 = j1;
    espNowMessage.j2 = j2;
    espNowMessage.j3 = j3;
    if (esp_now_send(mac, (uint8_t*)&espNowMessage, sizeof(struct_message)) != ESP_OK) {
        // usbOutput.println("Failed to send data");
        return false;
    } else {
        // usbOutput.println("Data sent successfully");
        return true;
    }
#else
return false;
#endif
}

bool Wireless::sendEspNow(String macInput, String data) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (!radioReady || !initialized || !normalizeMac(macInput)) return false;
#ifndef ESP_NOW_SYNC
    if (macInput.length() != 17) {
        usbOutput.println("invalid MAC address format.");
        return false;
    }

    if (data.length() >= sizeof(struct_message::message)) {
        usbOutput.println("Data too long for struct message buffer.");
        return false;
    }

    uint8_t macArray[6];
    macStringToByteArray(macInput, macArray);

    memset(&espNowMessage, 0, sizeof(espNowMessage));
    strcpy(espNowMessage.message, data.c_str());

    if (esp_now_send(macArray, (uint8_t*)&espNowMessage, sizeof(struct_message)) != ESP_OK) {
        // usbOutput.println("Failed to send data");
        return false;
    } else {
        // usbOutput.println("Data sent successfully");
        return true;
    }
#else
    return false;
#endif
}

bool Wireless::sendEspNowJson(uint8_t mac[6], const JsonDocument& jsonCmdInput) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if(!radioReady || !initialized)return false;
#ifndef ESP_NOW_SYNC
    serializeJson(jsonCmdInput, espNowMessage.message, sizeof(espNowMessage.message));

    // if (esp_now_send(mac, (uint8_t*)outputString, strlen(outputString)) != ESP_OK) {
    if (esp_now_send(mac, (uint8_t*)&espNowMessage, sizeof(struct_message)) != ESP_OK) {
        // usbOutput.println("Failed to send data");
        return false;
    } else {
        // usbOutput.println("Data sent successfully");
        return true;
    }
#else
    return false;
#endif
}

void Wireless::setJsonCommandCallback(JsonCommandCallback callback) {
    jsonCommandCallback = callback;
}

void Wireless::setRelativeStepsCtrlCallback(RelativeStepsCtrlCallback callback) {
    relativeStepsCtrlCallback = callback;
}

bool Wireless::normalizeMac(String& mac) {
    mac.replace(":", ""); mac.toUpperCase();
    if (mac.length() != 12) return false;
    for (char c : mac) if (!isxdigit((unsigned char)c)) return false;
    String result;
    for (int i=0;i<12;i+=2) { if(i) result += ":"; result += mac.substring(i,i+2); }
    mac=result; return true;
}
bool Wireless::radioPeerExists(const uint8_t* mac) {
    return EspNowPolicy::peerExists(radioReady.load(),initialized,[&](){return esp_now_is_peer_exist(mac);});
}
bool Wireless::addMacToPeerString(String macInput) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (!normalizeMac(macInput)) return false;
    if(!radioReady) {
        uint8_t bytes[6];macStringToByteArray(macInput,bytes);
        if(!isKnownMac(bytes)){MacAddress address;memcpy(address.data(),bytes,6);knownMacs.push_back(address);}return true;
    }
    espnowInit(false); if (!initialized) return false;
    uint8_t mac[6]; macStringToByteArray(macInput, mac);
    const bool known=isKnownMac(mac);
    esp_now_peer_info_t peer{}; memcpy(peer.peer_addr,mac,6); peer.ifidx=WIFI_IF_STA;
    if (!radioPeerExists(mac) && esp_now_add_peer(&peer)!=ESP_OK) return false;
    if(!known){MacAddress address; memcpy(address.data(),mac,6); knownMacs.push_back(address);} return true;
}
void Wireless::addMacToPeer(uint8_t mac[6]) { addMacToPeerString(macToString(mac)); }

bool Wireless::command(const JsonDocument& in, JsonDocument& out, bool (*persist)(const JsonDocument&)) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    int t=in["T"]|-1; out["T"]=t; out["ok"]=false;
    auto fail=[&](const char* e){out["error"]=e;return false;};
    auto save=[&]() {
        out["config"]["T"]=t;
        JsonDocument config;config.set(out["config"]);
        if(persist && !persist(config))return fail("boot_save_failed_settings_unchanged");
        if(persist)out["saved"]=true;
        return true;
    };
    if(t==411) {
        if(!in["mode"].is<int>() || in["mode"].as<int>()<0 || in["mode"].as<int>()>1) return fail("invalid_receive_mode");
        out["config"]["mode"]=in["mode"];
        if(!save())return false;
        setEspNowMode(in["mode"]);
    } else if(t==414) {
        String mac=in["mac"]|"";
        if(!normalizeMac(mac))return fail("invalid_mac");
        uint8_t bytes[6];macStringToByteArray(mac,bytes);
        bool known=isKnownMac(bytes),radioPeer=radioPeerExists(bytes);
        if(!addMacToPeerString(mac)) return fail("peer_add_failed");
        out["config"]["mac"]=mac;
        if(!save()) {
            if(!known) {
                if(radioReady && initialized && !radioPeer && esp_now_del_peer(bytes)!=ESP_OK)out["error"]="boot_save_failed_peer_rollback_failed";
                knownMacs.erase(std::remove_if(knownMacs.begin(),knownMacs.end(),[&](const MacAddress& v){return memcmp(v.data(),bytes,6)==0;}),knownMacs.end());
            }
            return false;
        }
    } else if(t==422) {
        String mac=in["mac"]|"";
        if(!in["mac"].is<const char*>() || !normalizeMac(mac))return fail("invalid_mac");
        if(!persist)return fail("settings_storage_unavailable");
        uint8_t bytes[6];macStringToByteArray(mac,bytes);
        const bool radioPeer=radioPeerExists(bytes),known=isKnownMac(bytes);
        esp_now_peer_info_t previous{};
        // Retain the full radio configuration so a failed file commit can be rolled back.
        if(radioPeer && (esp_now_get_peer(bytes,&previous)!=ESP_OK || esp_now_del_peer(bytes)!=ESP_OK))return fail("peer_delete_failed_settings_unchanged");
        out["config"]["mac"]=mac;
        if(!save()) {
            if(radioPeer && esp_now_add_peer(&previous)!=ESP_OK) {
                jsonEnabled=false;out["json_control_disabled"]=true;
                out["error"]="boot_save_failed_peer_restore_failed";
            }
            return false;
        }
        knownMacs.erase(std::remove_if(knownMacs.begin(),knownMacs.end(),[&](const MacAddress& v){return memcmp(v.data(),bytes,6)==0;}),knownMacs.end());
        controllers.erase(std::remove(controllers.begin(),controllers.end(),mac),controllers.end());
        out["mac"]=mac;out["removed"]=known||radioPeer;
    } else if(t==416) {
        if((!in["enable"].isNull()&&!in["enable"].is<bool>()) || (!in["allow_all"].isNull()&&!in["allow_all"].is<bool>()) || (!in["macs"].isNull()&&!in["macs"].is<JsonArrayConst>())) return fail("invalid_control_policy");
        std::vector<String> list=in["macs"].isNull()?controllers:std::vector<String>();
        auto validController=[&](String& mac) {
            uint8_t bytes[6];
            if(!normalizeMac(mac)||mac=="FF:FF:FF:FF:FF:FF") return false;
            macStringToByteArray(mac,bytes); return isKnownMac(bytes);
        };
        if(!in["macs"].isNull()) for(JsonVariantConst v:in["macs"].as<JsonArrayConst>()) {
            String mac=v.as<String>();
            if(!v.is<const char*>() || !validController(mac)) return fail("controller_must_be_unicast_peer");
            if(std::find(list.begin(),list.end(),mac)==list.end()) list.push_back(mac);
        }
        if(!in["mac"].isNull()) {
            String mac=in["mac"].as<String>();
            if(!in["mac"].is<const char*>() || !in["allowed"].is<bool>() || !validController(mac)) return fail("invalid_controller_patch");
            list.erase(std::remove(list.begin(),list.end(),mac),list.end());
            if(in["allowed"].as<bool>())list.push_back(mac);
        }
        std::sort(list.begin(),list.end(),[](const String& a,const String& b){return a.compareTo(b)<0;});
        const bool nextEnabled=in["enable"]|jsonEnabled,nextAll=in["allow_all"]|allowAll;
        out["config"]["enable"]=nextEnabled; out["config"]["allow_all"]=nextAll;
        auto a=out["config"]["macs"].to<JsonArray>(); for(auto& mac:list) a.add(mac);
        if(!save())return false;
        controllers=list;jsonEnabled=nextEnabled;allowAll=nextAll;
    } else if(t==417 || t==418) {
        if(!in["enable"].is<bool>()) return fail("enable_must_be_boolean");
        out["config"]["enable"]=in["enable"];
        if(!save())return false;
        (t==417?ledNotice:buzzerNotice)=in["enable"].as<bool>();
    } else if(t==419) {
        if(!in["text"].is<const char*>() || !in["macs"].is<JsonArrayConst>()) return fail("invalid_chat");
        String text=in["text"].as<String>(); if(text.isEmpty()) return fail("empty_message");
        JsonDocument frame; frame["espnow_chat"]=1; frame["text"]=text;
        String wire; serializeJson(frame,wire); if(wire.length()>249) return fail("message_too_long");
        std::vector<String> targets;
        for(JsonVariantConst v:in["macs"].as<JsonArrayConst>()) {
            String mac=v.as<String>(); if(!v.is<const char*>() || !normalizeMac(mac)) return fail("invalid_mac");
            uint8_t bytes[6]; macStringToByteArray(mac,bytes);
            if(!isKnownMac(bytes) && mac!="FF:FF:FF:FF:FF:FF") return fail("recipient_must_be_peer");
            if(std::find(targets.begin(),targets.end(),mac)==targets.end()) targets.push_back(mac);
        }
        if(targets.empty() || targets.size()>20) return fail("select_1_to_20_recipients");
        auto results=out["results"].to<JsonArray>(); bool ok=true;
        for(auto& mac:targets) { bool sent=addMacToPeerString(mac)&&sendEspNow(mac,wire); auto r=results.add<JsonObject>(); r["mac"]=mac;r["accepted"]=sent;ok &= sent; }
        out["ok"]=ok; out["delivery"]="stack_submission_only"; return ok;
    } else if(t==420) {
        out["mac"]=getMac(); out["mode"]=receiveMode.load(); out["enable"]=jsonEnabled; out["allow_all"]=allowAll;
        out["led"]=ledNotice;out["buzzer"]=buzzerNotice;out["buzzer_supported"]=false;out["ready"]=radioReady.load()&&initialized;
        out["channel"]=WiFi.channel(); out["dropped"]=dropped.load(); out["latest"]=sequence;
        auto peers=out["peers"].to<JsonArray>(); for(auto& mac:knownMacs) peers.add(macToString(mac.data()));
        auto macs=out["macs"].to<JsonArray>();for(auto& mac:controllers) macs.add(mac);
        auto events=out["events"].to<JsonArray>(); uint32_t after=in["after"]|0U; unsigned count=0;
        for(auto& entry:history) {JsonDocument event;deserializeJson(event,entry); if(event["seq"].as<uint32_t>()>after && count++<6) events.add(event.as<JsonObjectConst>());}
        if(!history.empty()) {JsonDocument first;deserializeJson(first,history.front());out["oldest"]=first["seq"];}
    } else return fail("unknown_espnow_command");
    if(t!=419 && t!=420) out["config"]["T"]=t;
    out["ok"]=true; return true;
}

void Wireless::poll() {
    Packet packet;
    auto queue=rxQueue.load();
    if(!queue || xQueueReceive(queue,&packet,0)!=pdTRUE) return;
    JsonDocument event, parsed; bool execute=false, flash=false;
    {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if(!radioReady || !initialized || !receiveMode) return;
        String mac=macToString(packet.mac);
        bool valid=!deserializeJson(parsed,packet.text);
        bool chat=valid && parsed["espnow_chat"]==1 && parsed["text"].is<const char*>();
        bool json=valid && EspNowPolicy::isCommand(parsed);
        execute=valid && EspNowPolicy::mayExecute(receiveMode.load()!=0,jsonEnabled,allowAll,std::find(controllers.begin(),controllers.end(),mac)!=controllers.end(),parsed);
        event["T"]=419;event["event"]="espnow_rx";event["seq"]=++sequence;event["mac"]=mac;
        event["text"]=chat?parsed["text"].as<String>():String(packet.text);event["kind"]=json?"json":"text";event["authorized"]=execute;
        String encoded;serializeJson(event,encoded);history.push_back(encoded);if(history.size()>32)history.pop_front();
        flash=ledNotice;
    }
    if(eventCallback) eventCallback(event);
    extern void espNowReceiveNotice(bool flash);
    espNowReceiveNotice(flash);
    if(execute && jsonCommandCallback) jsonCommandCallback(packet.text);
}
