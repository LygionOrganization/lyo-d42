#ifndef WIRELESS_H
#define WIRELESS_H

#include <Arduino.h>
#include <esp_now.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>
#include <mutex>
#include <array>
#include <vector>
#include <deque>
#include <atomic>
#include <freertos/queue.h>


// #define ESP_NOW_SYNC // comment this out to use ESP-NOW for JSON communication

typedef std::array<uint8_t, 6> MacAddress;

typedef void (*JsonCommandCallback)(const char* jsonString);
typedef void (*RelativeStepsCtrlCallback)(int j0, int j1, int j2, int j3);

static uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

class Wireless{
    public:
        void startNetworkTask();
        void setNetworkReadyCallback(void (*callback)()) { networkReadyCallback=callback; }
        void networkTick();
        struct NetworkStatus { String ap, sta, state, phase, ssid; int channel=0, staRssi=1, apRssi=1; bool busy=false; };
        NetworkStatus networkStatus();
        bool tryDisplayStatus(NetworkStatus& out, bool displayedRadioOff, bool radioChangesOnly);
        bool setAP(String ssid, String password, int wifiChannel);
        bool setSTA(String ssid, String password);
        bool setWifiMode(int mode, String ap_ssid, String ap_password, int wifiChannel, String sta_ssid, String sta_password);
        int getRSSI_AP();
        int getRSSI_STA();
        String getAPIP();
        String getSTAIP();
        String getSTAState();

        void printKnownMacs();
        bool isKnownMac(const uint8_t *mac);
        void OnDataRecv(const uint8_t *mac_addr, const uint8_t *data, int data_len);
        static void IRAM_ATTR staticRecvCallback(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len);
        
        void espnowInit(bool longRange);
        bool setEspNowMode(int mode);
        int getEspNowMode();
        void macStringToByteArray(const String& macString, uint8_t* byteArray);
        String macToString(uint8_t mac[6]);
        String getMac();
        bool sendEspNowSteps(uint8_t mac[6], int j0, int j1, int j2, int j3);
        bool sendEspNow(String macInput, String data);
        bool sendEspNowJson(uint8_t mac[6], const JsonDocument& jsonCmdInput);
        void setJsonCommandCallback(JsonCommandCallback callback);
        void setRelativeStepsCtrlCallback(RelativeStepsCtrlCallback callback);
        bool addMacToPeerString(String macInput);
        static bool normalizeMac(String& mac);
        bool command(const JsonDocument& in, JsonDocument& out, bool (*persist)(const JsonDocument&) = nullptr);
        void poll();
        void setEventCallback(void (*callback)(const JsonDocument&)) { eventCallback = callback; }
        void addMacToPeer(uint8_t mac[6]);
    private:
        struct WifiConfig { int mode; char ap[33], pass[64], sta[33], password[64]; };
        QueueHandle_t configQueue=nullptr;
        std::mutex networkMutex;
        NetworkStatus cached;
        WifiConfig active{};
        uint32_t networkAt=0;
        int phase=0, selectedChannel=1;
        bool connectedOnce=false, everConnected=false;
        std::atomic<bool> radioReady{false}, requestedLongRange{false};
        struct Packet { uint8_t mac[6]; char text[250]; };
        std::atomic<QueueHandle_t> rxQueue{nullptr};
        void (*networkReadyCallback)()=nullptr;
        bool servicesStarted=false;
        bool radioPeerExists(const uint8_t* mac); // Caller holds mutex.
        std::recursive_mutex mutex;
        std::atomic<int> receiveMode{1};
        bool initialized = false, jsonEnabled = false, allowAll = false, ledNotice = false, buzzerNotice = false;
        std::vector<String> controllers;
        std::deque<String> history;
        uint32_t sequence = 0;
        std::atomic<uint32_t> dropped{0};
        void (*eventCallback)(const JsonDocument&) = nullptr;
        bool staConfigured = false;
        unsigned long staStarted = 0;
        std::vector<MacAddress> knownMacs;
};

#endif
