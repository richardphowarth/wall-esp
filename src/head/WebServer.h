#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebServer.h>
#include "ServoManager.h"

class HeadWebServer
{
public:
    explicit HeadWebServer(ServoManager &servoManager);

    bool begin();
    void handleClient();

private:
    ServoManager &servoManager_;
    WebServer server_;

    void registerRoutes();
    bool ensureJsonBody(JsonDocument &document);
    int getServoIndexFromBody(JsonVariantConst body);
    void sendJsonError(int statusCode, const char *message);
    void sendJsonSuccess(const JsonDocument &payload);
    void sendServoList();
    void sendServoStateResponse(size_t index, const char *message);
    void appendServo(JsonArray servos, size_t index) const;

    void handleMove();
    void handleSetCalibration();
    void handleSave();
    void handleSaveAll();
    void handleReload();
    void handleReset();
    void handleCenter();
    void handleCenterAll();
};
