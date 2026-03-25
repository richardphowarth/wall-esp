#include "WebServer.h"

HeadWebServer::HeadWebServer(ServoManager &servoManager)
    : servoManager_(servoManager), server_(80)
{
}

bool HeadWebServer::begin()
{
    if (!LittleFS.begin(true))
    {
        Serial.println("LittleFS mount failed");
        return false;
    }

    registerRoutes();
    server_.begin();
    Serial.println("Head web server started");
    return true;
}

void HeadWebServer::handleClient()
{
    server_.handleClient();
}

void HeadWebServer::registerRoutes()
{
    server_.on("/", HTTP_GET, [this]() {
        File file = LittleFS.open("/index.html", "r");
        if (!file)
        {
            sendJsonError(500, "Missing index.html");
            return;
        }

        server_.streamFile(file, "text/html");
        file.close();
    });

    server_.on("/app.css", HTTP_GET, [this]() {
        File file = LittleFS.open("/app.css", "r");
        if (!file)
        {
            sendJsonError(500, "Missing app.css");
            return;
        }

        server_.streamFile(file, "text/css");
        file.close();
    });

    server_.on("/app.js", HTTP_GET, [this]() {
        File file = LittleFS.open("/app.js", "r");
        if (!file)
        {
            sendJsonError(500, "Missing app.js");
            return;
        }

        server_.streamFile(file, "application/javascript");
        file.close();
    });

    server_.on("/api/servos", HTTP_GET, [this]() { sendServoList(); });
    server_.on("/api/servo/move", HTTP_POST, [this]() { handleMove(); });
    server_.on("/api/servo/setCalibration", HTTP_POST, [this]() { handleSetCalibration(); });
    server_.on("/api/servo/save", HTTP_POST, [this]() { handleSave(); });
    server_.on("/api/servo/saveAll", HTTP_POST, [this]() { handleSaveAll(); });
    server_.on("/api/servo/reload", HTTP_POST, [this]() { handleReload(); });
    server_.on("/api/servo/reset", HTTP_POST, [this]() { handleReset(); });
    server_.on("/api/servo/center", HTTP_POST, [this]() { handleCenter(); });
    server_.on("/api/servo/centerAll", HTTP_POST, [this]() { handleCenterAll(); });

    server_.onNotFound([this]() {
        if (server_.uri().startsWith("/api/"))
        {
            sendJsonError(404, "Not found");
            return;
        }

        File file = LittleFS.open("/index.html", "r");
        if (!file)
        {
            sendJsonError(500, "Missing index.html");
            return;
        }

        server_.streamFile(file, "text/html");
        file.close();
    });
}

bool HeadWebServer::ensureJsonBody(JsonDocument &document)
{
    if (!server_.hasArg("plain"))
    {
        sendJsonError(400, "Missing JSON body");
        return false;
    }

    DeserializationError error = deserializeJson(document, server_.arg("plain"));
    if (error)
    {
        sendJsonError(400, "Invalid JSON body");
        return false;
    }

    return true;
}

int HeadWebServer::getServoIndexFromBody(JsonVariantConst body)
{
    if (!body["id"].is<const char *>())
    {
        return -1;
    }

    return servoManager_.findServoIndexById(body["id"].as<String>());
}

void HeadWebServer::sendJsonError(int statusCode, const char *message)
{
    StaticJsonDocument<128> document;
    document["ok"] = false;
    document["error"] = message;

    String response;
    serializeJson(document, response);
    server_.send(statusCode, "application/json", response);
}

void HeadWebServer::sendJsonSuccess(const JsonDocument &payload)
{
    String response;
    serializeJson(payload, response);
    server_.send(200, "application/json", response);
}

void HeadWebServer::appendServo(JsonArray servos, size_t index) const
{
    const ServoManager::ServoDefinition &definition = servoManager_.getDefinition(index);
    const ServoManager::ServoCalibration &calibration = servoManager_.getCalibration(index);
    const ServoManager::ServoRuntimeState &runtime = servoManager_.getRuntimeState(index);

    JsonObject servo = servos.createNestedObject();
    servo["id"] = definition.id;
    servo["name"] = definition.name;
    servo["boardIndex"] = definition.boardIndex;
    servo["channel"] = definition.channel;
    servo["currentUs"] = runtime.currentUs;
    servo["minUs"] = calibration.minUs;
    servo["centerUs"] = calibration.centerUs;
    servo["maxUs"] = calibration.maxUs;
    servo["invert"] = calibration.invert;
}

void HeadWebServer::sendServoList()
{
    StaticJsonDocument<2048> document;
    document["ok"] = true;
    document["hardMinUs"] = ServoManager::HARD_MIN_US;
    document["hardMaxUs"] = ServoManager::HARD_MAX_US;

    JsonArray servos = document.createNestedArray("servos");
    for (size_t index = 0; index < servoManager_.getServoCount(); ++index)
    {
        if (servoManager_.isServoActive(index))
        {
            appendServo(servos, index);
        }
    }

    sendJsonSuccess(document);
}

void HeadWebServer::sendServoStateResponse(size_t index, const char *message)
{
    StaticJsonDocument<512> document;
    document["ok"] = true;
    document["message"] = message;
    JsonArray servos = document.createNestedArray("servos");
    appendServo(servos, index);
    sendJsonSuccess(document);
}

void HeadWebServer::handleMove()
{
    StaticJsonDocument<256> body;
    if (!ensureJsonBody(body))
    {
        return;
    }

    int servoIndex = getServoIndexFromBody(body.as<JsonVariantConst>());
    if (servoIndex < 0 || !body["us"].is<uint16_t>())
    {
        sendJsonError(400, "Invalid servo id or pulse");
        return;
    }

    if (!servoManager_.moveServoUs(static_cast<size_t>(servoIndex), body["us"].as<uint16_t>()))
    {
        sendJsonError(400, "Move failed");
        return;
    }

    sendServoStateResponse(static_cast<size_t>(servoIndex), "Servo moved");
}

void HeadWebServer::handleSetCalibration()
{
    StaticJsonDocument<256> body;
    if (!ensureJsonBody(body))
    {
        return;
    }

    int servoIndex = getServoIndexFromBody(body.as<JsonVariantConst>());
    if (servoIndex < 0 ||
        !body["minUs"].is<uint16_t>() ||
        !body["centerUs"].is<uint16_t>() ||
        !body["maxUs"].is<uint16_t>() ||
        !body["invert"].is<bool>())
    {
        sendJsonError(400, "Invalid calibration payload");
        return;
    }

    if (!servoManager_.setCalibration(
            static_cast<size_t>(servoIndex),
            body["minUs"].as<uint16_t>(),
            body["centerUs"].as<uint16_t>(),
            body["maxUs"].as<uint16_t>(),
            body["invert"].as<bool>()))
    {
        sendJsonError(400, "Calibration update failed");
        return;
    }

    if (!servoManager_.saveCalibration(static_cast<size_t>(servoIndex)))
    {
        sendJsonError(500, "Calibration save failed");
        return;
    }

    sendServoStateResponse(static_cast<size_t>(servoIndex), "Calibration updated and saved");
}

void HeadWebServer::handleSave()
{
    StaticJsonDocument<128> body;
    if (!ensureJsonBody(body))
    {
        return;
    }

    int servoIndex = getServoIndexFromBody(body.as<JsonVariantConst>());
    if (servoIndex < 0)
    {
        sendJsonError(400, "Invalid servo id");
        return;
    }

    if (!servoManager_.saveCalibration(static_cast<size_t>(servoIndex)))
    {
        sendJsonError(400, "Save failed");
        return;
    }

    sendServoStateResponse(static_cast<size_t>(servoIndex), "Calibration saved");
}

void HeadWebServer::handleSaveAll()
{
    servoManager_.saveAllCalibrations();
    StaticJsonDocument<128> document;
    document["ok"] = true;
    document["message"] = "All calibrations saved";
    sendJsonSuccess(document);
}

void HeadWebServer::handleReload()
{
    servoManager_.reloadAllCalibrations();
    servoManager_.centerAll();
    sendServoList();
}

void HeadWebServer::handleReset()
{
    StaticJsonDocument<128> body;
    if (!ensureJsonBody(body))
    {
        return;
    }

    int servoIndex = getServoIndexFromBody(body.as<JsonVariantConst>());
    if (servoIndex < 0)
    {
        sendJsonError(400, "Invalid servo id");
        return;
    }

    if (!servoManager_.resetCalibration(static_cast<size_t>(servoIndex)))
    {
        sendJsonError(400, "Reset failed");
        return;
    }

    if (!servoManager_.saveCalibration(static_cast<size_t>(servoIndex)))
    {
        sendJsonError(500, "Reset save failed");
        return;
    }

    servoManager_.centerServo(static_cast<size_t>(servoIndex));
    sendServoStateResponse(static_cast<size_t>(servoIndex), "Calibration reset and saved");
}

void HeadWebServer::handleCenter()
{
    StaticJsonDocument<128> body;
    if (!ensureJsonBody(body))
    {
        return;
    }

    int servoIndex = getServoIndexFromBody(body.as<JsonVariantConst>());
    if (servoIndex < 0)
    {
        sendJsonError(400, "Invalid servo id");
        return;
    }

    if (!servoManager_.centerServo(static_cast<size_t>(servoIndex)))
    {
        sendJsonError(400, "Center failed");
        return;
    }

    sendServoStateResponse(static_cast<size_t>(servoIndex), "Servo centered");
}

void HeadWebServer::handleCenterAll()
{
    servoManager_.centerAll();
    sendServoList();
}
