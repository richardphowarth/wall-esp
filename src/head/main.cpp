#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include "shared.h"
#include "ServoManager.h"
#include "WebServer.h"

namespace
{
constexpr int LED_PIN = 2;
constexpr char kSetupApName[] = "WALLE-Head-Setup";
constexpr char kSetupApPassword[] = "";
constexpr unsigned long COMMAND_TIMEOUT_MS = 500;
constexpr float INPUT_MAX = 512.0f;
constexpr float YAW_MIN = -45.0f;
constexpr float YAW_MAX = 45.0f;
constexpr float PITCH_MIN = -20.0f;
constexpr float PITCH_MAX = 20.0f;
constexpr float EYES_MIN = -20.0f;
constexpr float EYES_MAX = 20.0f;
constexpr float YAW_MAX_SPEED_DPS = 90.0f;
constexpr float PITCH_MAX_SPEED_DPS = 70.0f;
constexpr float EYES_MAX_SPEED_DPS = 120.0f;

ServoManager servoManager;
HeadWebServer headWebServer(servoManager);

HeadCommand latestCmd = {};
bool hasCommand = false;
uint32_t lastSeq = 0;
unsigned long lastPacketTime = 0;
unsigned long lastStatsTime = 0;
uint32_t packetsReceived = 0;
uint32_t packetsMissed = 0;
uint32_t packetsRejected = 0;

float currentYaw = 0.0f;
float currentPitch = 0.0f;
float currentEyes = 0.0f;
float targetYaw = 0.0f;
float targetPitch = 0.0f;
float targetEyes = 0.0f;

unsigned long lastUpdateMicros = 0;

float clampf(float value, float minValue, float maxValue)
{
    if (value < minValue)
    {
        return minValue;
    }

    if (value > maxValue)
    {
        return maxValue;
    }

    return value;
}

float mapInputToAngle(int16_t input, float minAngle, float maxAngle)
{
    float normalized = clampf(static_cast<float>(input) / INPUT_MAX, -1.0f, 1.0f);
    if (normalized >= 0.0f)
    {
        return normalized * maxAngle;
    }

    return -normalized * -minAngle;
}

float moveTowards(float current, float target, float maxDelta)
{
    if (target > current)
    {
        current += maxDelta;
        if (current > target)
        {
            current = target;
        }
    }
    else if (target < current)
    {
        current -= maxDelta;
        if (current < target)
        {
            current = target;
        }
    }

    return current;
}

void startSetupWifi()
{
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(kSetupApName, kSetupApPassword);

    Serial.println("Setup AP started");
    Serial.print("SSID: ");
    Serial.println(kSetupApName);
    Serial.print("AP IP: ");
    Serial.println(WiFi.softAPIP());

    // Future: enable setup AP only after a controller-triggered setup request.
}

void updateLedStatus(unsigned long now)
{
    digitalWrite(LED_PIN, (hasCommand && (now - lastPacketTime <= COMMAND_TIMEOUT_MS)) ? HIGH : LOW);
}

void writeHeadServos(float yawDeg, float pitchDeg, float eyesDeg)
{
    // Future extension: this controller-facing motion layer should map intent
    // onto the calibrated per-servo pose system once pose designer support
    // exists. The calibration UI directly drives raw servo pulse widths today.
    (void)yawDeg;
    (void)pitchDeg;
    (void)eyesDeg;
}

void setSafeTargets()
{
    targetYaw = 0.0f;
    targetPitch = 0.0f;
    targetEyes = 0.0f;
}

void applyLatestCommandToTargets()
{
    targetYaw = clampf(mapInputToAngle(latestCmd.headYaw, YAW_MIN, YAW_MAX), YAW_MIN, YAW_MAX);
    targetPitch = clampf(mapInputToAngle(latestCmd.headPitch, PITCH_MIN, PITCH_MAX), PITCH_MIN, PITCH_MAX);
    targetEyes = clampf(mapInputToAngle(latestCmd.eyeTilt, EYES_MIN, EYES_MAX), EYES_MIN, EYES_MAX);

    if (latestCmd.motionFlags & MOTION_RETURN_HOME)
    {
        setSafeTargets();
    }
}

void updateMotion(float dtSeconds)
{
    currentYaw = moveTowards(currentYaw, targetYaw, YAW_MAX_SPEED_DPS * dtSeconds);
    currentPitch = moveTowards(currentPitch, targetPitch, PITCH_MAX_SPEED_DPS * dtSeconds);
    currentEyes = moveTowards(currentEyes, targetEyes, EYES_MAX_SPEED_DPS * dtSeconds);
    writeHeadServos(currentYaw, currentPitch, currentEyes);
}

void handleHeadCommand(const HeadCommand &cmd)
{
    if (cmd.hdr.version != PROTOCOL_VERSION || cmd.hdr.type != PKT_HEAD_COMMAND || cmd.hdr.sender != NODE_CONTROLLER)
    {
        packetsRejected++;
        return;
    }

    if (hasCommand)
    {
        if (cmd.hdr.seq == lastSeq)
        {
            return;
        }

        if (cmd.hdr.seq < lastSeq)
        {
            packetsRejected++;
            return;
        }

        if (cmd.hdr.seq > lastSeq + 1)
        {
            packetsMissed += (cmd.hdr.seq - lastSeq - 1);
        }
    }

    latestCmd = cmd;
    lastSeq = cmd.hdr.seq;
    lastPacketTime = millis();
    packetsReceived++;
    hasCommand = true;
}

void handleAnimationTrigger(const AnimationTrigger &anim)
{
    if (anim.hdr.version != PROTOCOL_VERSION || anim.hdr.type != PKT_ANIMATION_TRIGGER)
    {
        packetsRejected++;
        return;
    }

    // Future extension: load animation clips from LittleFS and trigger them
    // from incoming controller packets once the animation recorder exists.
    (void)anim;
}

void onDataRecv(const uint8_t *mac, const uint8_t *data, int len)
{
    (void)mac;

    if (len < static_cast<int>(sizeof(PacketHeader)))
    {
        packetsRejected++;
        return;
    }

    const PacketHeader *hdr = reinterpret_cast<const PacketHeader *>(data);
    switch (hdr->type)
    {
    case PKT_HEAD_COMMAND:
        if (len == static_cast<int>(sizeof(HeadCommand)))
        {
            handleHeadCommand(*reinterpret_cast<const HeadCommand *>(data));
        }
        else
        {
            packetsRejected++;
        }
        break;

    case PKT_ANIMATION_TRIGGER:
        if (len == static_cast<int>(sizeof(AnimationTrigger)))
        {
            handleAnimationTrigger(*reinterpret_cast<const AnimationTrigger *>(data));
        }
        else
        {
            packetsRejected++;
        }
        break;

    default:
        packetsRejected++;
        break;
    }
}
}

void setup()
{
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    Serial.println("Head calibration node starting...");
    startSetupWifi();

    if (esp_now_init() != ESP_OK)
    {
        Serial.println("ESP-NOW initialization failed");
    }
    else
    {
        esp_now_register_recv_cb(onDataRecv);
        Serial.println("ESP-NOW receive ready");
    }

    if (!servoManager.begin())
    {
        Serial.println("Servo manager initialization failed");
    }
    else
    {
        Serial.println("Servo manager ready");
    }

    if (!headWebServer.begin())
    {
        Serial.println("Web server initialization failed");
    }

    lastUpdateMicros = micros();
}

void loop()
{
    unsigned long now = millis();
    unsigned long nowMicros = micros();
    float dtSeconds = (nowMicros - lastUpdateMicros) / 1000000.0f;
    lastUpdateMicros = nowMicros;

    if (!hasCommand || (now - lastPacketTime > COMMAND_TIMEOUT_MS))
    {
        setSafeTargets();
    }
    else
    {
        switch (latestCmd.hdr.mode)
        {
        case MODE_SAFE:
            setSafeTargets();
            break;

        case MODE_MANUAL:
        case MODE_MANUAL_ASSIST:
        case MODE_ANIMATION:
        case MODE_IDLE:
        default:
            applyLatestCommandToTargets();
            break;
        }
    }

    updateMotion(dtSeconds);
    updateLedStatus(now);
    headWebServer.handleClient();

    if (now - lastStatsTime >= 5000)
    {
        lastStatsTime = now;
        Serial.printf(
            "[Head] Uptime: %lus | Packets: %lu | Missed: %lu | Rejected: %lu | Free Heap: %u | Yaw: %.1f | Pitch: %.1f | Eyes: %.1f\n",
            now / 1000,
            packetsReceived,
            packetsMissed,
            packetsRejected,
            ESP.getFreeHeap(),
            currentYaw,
            currentPitch,
            currentEyes);
    }

    delay(5);
}
