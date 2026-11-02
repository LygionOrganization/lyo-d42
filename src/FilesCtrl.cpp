#include "UsbOutput.h"
#include "FilesCtrl.h"
#include "BootSettings.h"
#include "MissionStorage.h"
#include <esp_partition.h>
#include <esp_system.h>
#include "FS.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

JsonDocument cmdJson;

namespace {
bool erasedFilesystemPartition() {
    const esp_partition_t* partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs");
    if(!partition)return false;
    uint8_t bytes[1024];
    for(size_t offset=0;offset<partition->size;offset+=sizeof(bytes)) {
        size_t count=std::min(sizeof(bytes),size_t(partition->size-offset));
        if(esp_partition_read(partition,offset,bytes,count)!=ESP_OK)return false;
        for(size_t i=0;i<count;++i)if(bytes[i]!=0xFF)return false;
        delay(1);
    }
    return true;
}
}
void FilesCtrl::init() {
    if(flashStatus)return;
    flashStatus=LittleFS.begin(false);
    // Only an entirely erased partition is eligible for automatic first-use format.
    // A mount error on previously used flash must preserve all user files.
    if(!flashStatus && erasedFilesystemPartition())
        flashStatus=LittleFS.format()&&LittleFS.begin(false);
    usbOutput.println(flashStatus?"LittleFS ready":"LittleFS mount failed; existing data preserved");
}
void FilesCtrl::flash() {
    // Formatting is allowed only through the explicit user command.
    LittleFS.end();
    flashStatus=LittleFS.format()&&LittleFS.begin(false);
    usbOutput.println(flashStatus?"LittleFS explicitly formatted":"LittleFS format failed");
}

void FilesCtrl::scan() {
    if (flashStatus) {
        File root = LittleFS.open("/");
        File file = root.openNextFile();
        usbOutput.println("=== Scaning Files ===");
        Serial0.println("=== Scaning Files ===");
        while (file) {
            usbOutput.print("file name: ");
            usbOutput.print(file.name());
            usbOutput.print(" file size: ");
            usbOutput.println(file.size());
            Serial0.print("file name: ");
            Serial0.print(file.name());
            Serial0.print(" file size: ");
            Serial0.println(file.size());
            file = root.openNextFile();
        }
    }
}

void FilesCtrl::createMission(String missionName, String contentInput) {
    if (flashStatus) {
        if (LittleFS.exists("/" + missionName + ".mission")) {
            usbOutput.println("file already exists");
            Serial0.println("file already exists");
            return;
        }
        File createFile = LittleFS.open("/" + missionName + ".mission", FILE_WRITE);
        createFile.close();
        File file = LittleFS.open("/" + missionName + ".mission", FILE_APPEND);
        if (file) {
            if(file.println(contentInput) == 0){
                usbOutput.println("file write failed");
                Serial0.println("file write failed");
            } else {
                usbOutput.println("file write succeed");
                Serial0.println("file write succeed");
            }
            file.close();
            usbOutput.println("file created");
            Serial0.println("file created");
        } else {
            usbOutput.println("file creation failed");
            Serial0.println("file creation failed");
        }
    }
}

void FilesCtrl::missionContent(String missionName) {
    File file = LittleFS.open("/" + missionName + ".mission", "r");
    if (!file) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return;
    }
    String firstLine = file.readStringUntil('\n');
    usbOutput.println("=== File Content ===");
    usbOutput.print("File Name: ");
    usbOutput.println(missionName);
    usbOutput.print("Intro: ");
    usbOutput.println(firstLine);
    Serial0.println("=== File Content ===");
    Serial0.print("File Name: ");
    Serial0.println(missionName);
    Serial0.print("Intro: ");
    Serial0.println(firstLine);
    int _lineNum = 0;
    while (file.available()) {
		_lineNum++;
		String line = file.readStringUntil('\n');
		usbOutput.print("[StepNum: ");usbOutput.print(_lineNum);usbOutput.print(" ] - ");
		usbOutput.println(line);
        Serial0.print("[StepNum: ");Serial0.print(_lineNum);Serial0.print(" ] - ");
		Serial0.println(line);
    }
    file.close();
}

void FilesCtrl::appendStep(String missionName, String jsonCmd) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return;
    }
    DeserializationError err = deserializeJson(cmdJson, jsonCmd);
	if (err == DeserializationError::Ok) {
		usbOutput.println("json parsing succeed.");
        Serial0.println("json parsing succeed.");
        File file = LittleFS.open("/" + missionName + ".mission", "a");
        if(!file){
            usbOutput.println("Error opening file for appending.");
            Serial0.println("Error opening file for appending.");
            return;
        }
        file.println(jsonCmd);
        file.close();
        usbOutput.println("=== Edited File ===");
        Serial0.println("=== Edited File ===");
        FilesCtrl::missionContent(missionName);
		cmdJson.clear();
	} else {
		cmdJson.clear();
		usbOutput.println("[deserializeJson err]");
        Serial0.println("[deserializeJson err]");
	}
}

void FilesCtrl::insertStep(String missionName, int stepNum, String jsonCmd) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return;
    }
    DeserializationError err = deserializeJson(cmdJson, jsonCmd);
    if (err == DeserializationError::Ok) {
        usbOutput.println("json parsing succeed.");
        Serial0.println("json parsing succeed.");
        File file = LittleFS.open("/" + missionName + ".mission", "r");
        if(!file){
        usbOutput.println("Error opening file for inserting.");
        Serial0.println("Error opening file for inserting.");
        return;
        }
        String _content = "";
        _content += file.readStringUntil('\n') + "\n";
        for (int i = 0; i < stepNum - 1; i++) {
            _content += file.readStringUntil('\n') + "\n";
        }
        _content += jsonCmd + "\n";
        while (file.available()) {
            _content += file.readStringUntil('\n') + "\n";
        }
        file.close();
        file = LittleFS.open("/" + missionName + ".mission", "w");
        if(!file){
        usbOutput.println("Error opening file for inserting.");
        Serial0.println("Error opening file for inserting.");
        return;
        }
        file.print(_content);
        file.close();
        usbOutput.println("=== Edited File ===");
        Serial0.println("=== Edited File ===");
        FilesCtrl::missionContent(missionName);
        cmdJson.clear();
    } else {
        cmdJson.clear();
        usbOutput.println("[deserializeJson err]");
        Serial0.println("[deserializeJson err]");
    }
}

void FilesCtrl::replaceStep(String missionName, int stepNum, String jsonCmd) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return;
    }
    if (stepNum < 1) {
        usbOutput.println("stepNum should be greater than 0.");
        Serial0.println("stepNum should be greater than 0.");
        return;
    }
    DeserializationError err = deserializeJson(cmdJson, jsonCmd);
    if (err == DeserializationError::Ok) {
        usbOutput.println("json parsing succeed.");
        Serial0.println("json parsing succeed.");
        File file = LittleFS.open("/" + missionName + ".mission", "r");
        if(!file){
        usbOutput.println("Error opening file for replacing.");
        Serial0.println("Error opening file for replacing.");
        return;
        }
        String _content = "";
        _content += file.readStringUntil('\n') + "\n";
        for (int i = 0; i < stepNum - 1; i++) {
            _content += file.readStringUntil('\n') + "\n";
        }
        _content += jsonCmd + "\n";
        file.readStringUntil('\n');
        while (file.available()) {
            _content += file.readStringUntil('\n') + "\n";
        }
        file.close();
        file = LittleFS.open("/" + missionName + ".mission", "w");
        if(!file){
        usbOutput.println("Error opening file for replacing.");
        Serial0.println("Error opening file for replacing.");
        return;
        }
        file.print(_content);
        file.close();
        usbOutput.println("=== Edited File ===");
        Serial0.println("=== Edited File ===");
        FilesCtrl::missionContent(missionName);
        cmdJson.clear();
    } else {
        cmdJson.clear();
        usbOutput.println("[deserializeJson err]");
        Serial0.println("[deserializeJson err]");
    }
}

void FilesCtrl::deleteStep(String missionName, int stepNum) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return;
    }
    if (stepNum < 1) {
        usbOutput.println("stepNum should be greater than 0.");
        Serial0.println("stepNum should be greater than 0.");
        return;
    }
    File file = LittleFS.open("/" + missionName + ".mission", "r");
    if(!file){
        usbOutput.println("Error opening file for deleting.");
        Serial0.println("Error opening file for deleting.");
        return;
    }
    String _content = "";
    _content += file.readStringUntil('\n') + "\n";
    for (int i = 0; i < stepNum - 1; i++) {
        _content += file.readStringUntil('\n') + "\n";
    }
    file.readStringUntil('\n');
    while (file.available()) {
        _content += file.readStringUntil('\n') + "\n";
    }
    file.close();
    file = LittleFS.open("/" + missionName + ".mission", "w");
    if(!file){
        usbOutput.println("Error opening file for deleting.");
        Serial0.println("Error opening file for deleting.");
        return;
    }
    file.print(_content);
    file.close();
    usbOutput.println("=== Edited File ===");
    Serial0.println("=== Edited File ===");
    FilesCtrl::missionContent(missionName);
}

String FilesCtrl::readStep(String missionName, int stepNum) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return "";
    }
    if (stepNum < 1) {
        usbOutput.println("stepNum should be greater than 0.");
        Serial0.println("stepNum should be greater than 0.");
        return "";
    }
    File file = LittleFS.open("/" + missionName + ".mission", "r");
    if(!file){
        usbOutput.println("Error opening file for reading.");
        Serial0.println("Error opening file for reading.");
        return "";
    }
    String _content = "";
    file.readStringUntil('\n');
    for (int i = 0; i < stepNum - 1; i++) {
        file.readStringUntil('\n');
    }
    _content += file.readStringUntil('\n');
    file.close();
    return _content;
}

void FilesCtrl::deleteMission(String missionName) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return;
    }
    LittleFS.remove("/" + missionName + ".mission");
    usbOutput.println("file deleted.");
    Serial0.println("file deleted.");
}

bool FilesCtrl::checkMission(String missionName) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        return false;
    }
    return true;
}

bool FilesCtrl::checkStepByType(String missionName, int cmdType) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        return false;
    }
    File file = LittleFS.open("/" + missionName + ".mission", "r");
    if(!file){
        usbOutput.println("Error opening file for reading.");
        return false;
    }
    file.readStringUntil('\n');
    while (file.available()) {
        String _content = file.readStringUntil('\n');
        DeserializationError err = deserializeJson(cmdJson, _content);
        if (err == DeserializationError::Ok) {
            if (cmdJson["T"].as<int>() == cmdType) {
                cmdJson.clear();
                return true;
            }
        }
        cmdJson.clear();
    }
    return false;
}

bool FilesCtrl::checkReplaceStep(String missionName, String jsonCmd) {
    if(!flashStatus)return false;
    MissionStorage storage;
    return BootSettings::save(storage,("/"+missionName+".mission").c_str(),jsonCmd.c_str());
}

String FilesCtrl::findCmdByType(String missionName, int cmdType) {
    if (!LittleFS.exists("/" + missionName + ".mission")) {
        usbOutput.println("file not found.");
        Serial0.println("file not found.");
        return "";
    }

    File file = LittleFS.open("/" + missionName + ".mission", "r");
    if (!file) {
        usbOutput.println("Error opening file for reading.");
        Serial0.println("Error opening file for reading.");
        return "";
    }

    String line;
    String targetCmd = "";
    while (file.available()) {
        line = file.readStringUntil('\n');
        DeserializationError lineErr = deserializeJson(cmdJson, line);
        if (lineErr == DeserializationError::Ok && cmdJson["T"] == cmdType) {
            targetCmd = line;
            break;
        }
    }
    file.close();

    return targetCmd;
}

String FilesCtrl::getValueByMissionNameAndKey(String missionName, int cmdType, String keyName) {
    String keyValue;
    String targetCmd = findCmdByType(missionName, cmdType);
    DeserializationError lineErr = deserializeJson(cmdJson, targetCmd);
    if (lineErr == DeserializationError::Ok) {
        keyValue = cmdJson[keyName].as<const char*>();
    }
    return keyValue;
}