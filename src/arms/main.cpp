#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include "shared.h"

static const int LED_PIN = 2;

// -----------------------------------------------------------------------------
// State
// -----------------------------------------------------------------------------

ArmCommand latestCmd = {};
bool hasCommand = false;

uint32_t lastSeq = 0;
unsigned long lastPacketTime = 0;
unsigned long lastStatsTime = 0;

uint32_t packetsReceived = 0;
uint32_t packetsMissed = 0;
uint32_t packetsRejected = 0;

// Smoothed arm state
float currentLeftArm = 0.0f;
float currentRightArm = 0.0f;
float currentArmBias = 0.0f;

float targetLeftArm = 0.0f;
float targetRightArm = 0.0f;
float targetArmBias = 0.0f;

unsigned long lastUpdateMicros = 0;

// -----------------------------------------------------------------------------
// Config
// -----------------------------------------------------------------------------

static constexpr unsigned long COMMAND_TIMEOUT_MS = 500;

// Incoming controller range assumed:
// -512 .. +512
static constexpr float INPUT_MAX = 512.0f;

// Arm angle limits in degrees
static constexpr float LEFT_ARM_MIN = -10.0f;
static constexpr float LEFT_ARM_MAX = 90.0f;

static constexpr float RIGHT_ARM_MIN = -10.0f;
static constexpr float RIGHT_ARM_MAX = 90.0f;

static constexpr float ARM_BIAS_MIN = -20.0f;
static constexpr float ARM_BIAS_MAX = 20.0f;

// Motion tuning
static constexpr float ARM_MAX_SPEED_DPS = 80.0f;
static constexpr float BIAS_MAX_SPEED_DPS = 100.0f;

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

float clampf(float value, float minValue, float maxValue)
{
    if (value < minValue)
        return minValue;
    if (value > maxValue)
        return maxValue;
    return value;
}

float mapInputToAngle(int16_t input, float minAngle, float maxAngle)
{
    float normalized = clampf(static_cast<float>(input) / INPUT_MAX, -1.0f, 1.0f);

    if (normalized >= 0.0f)
    {
        return normalized * maxAngle;
    }
    else
    {
        return -normalized * -minAngle;
    }
}

float moveTowards(float current, float target, float maxDelta)
{
    if (target > current)
    {
        current += maxDelta;
        if (current > target)
            current = target;
    }
    else if (target < current)
    {
        current -= maxDelta;
        if (current < target)
            current = target;
    }
    return current;
}

void updateLedStatus(unsigned long now)
{
    if (!hasCommand || (now - lastPacketTime > COMMAND_TIMEOUT_MS))
    {
        digitalWrite(LED_PIN, LOW);
        return;
    }

    digitalWrite(LED_PIN, HIGH);
}

// Replace this with actual PCA9685 output later
void writeArmServos(float leftArmDeg, float rightArmDeg, float armBiasDeg)
{
    // TODO:
    // 1. convert degrees to calibrated servo target angles
    // 2. apply bias if you want asymmetry logic here
    // 3. convert angles to PCA9685 pulse values
    // 4. write to channels

    (void)leftArmDeg;
    (void)rightArmDeg;
    (void)armBiasDeg;
}

void setSafeTargets()
{
    targetLeftArm = 0.0f;
    targetRightArm = 0.0f;
    targetArmBias = 0.0f;
}

void applyLatestCommandToTargets()
{
    float baseLeft = clampf(
        mapInputToAngle(latestCmd.leftArm, LEFT_ARM_MIN, LEFT_ARM_MAX),
        LEFT_ARM_MIN,
        LEFT_ARM_MAX);

    float baseRight = clampf(
        mapInputToAngle(latestCmd.rightArm, RIGHT_ARM_MIN, RIGHT_ARM_MAX),
        RIGHT_ARM_MIN,
        RIGHT_ARM_MAX);

    float bias = clampf(
        mapInputToAngle(latestCmd.armBias, ARM_BIAS_MIN, ARM_BIAS_MAX),
        ARM_BIAS_MIN,
        ARM_BIAS_MAX);

    if (latestCmd.motionFlags & MOTION_MIRROR_ARMS)
    {
        float mirrored = (baseLeft + baseRight) * 0.5f;
        baseLeft = mirrored;
        baseRight = mirrored;
    }

    targetLeftArm = clampf(baseLeft + bias, LEFT_ARM_MIN, LEFT_ARM_MAX);
    targetRightArm = clampf(baseRight - bias, RIGHT_ARM_MIN, RIGHT_ARM_MAX);
    targetArmBias = bias;

    if (latestCmd.motionFlags & MOTION_RETURN_HOME)
    {
        setSafeTargets();
    }
}

void updateMotion(float dtSeconds)
{
    currentLeftArm = moveTowards(currentLeftArm, targetLeftArm, ARM_MAX_SPEED_DPS * dtSeconds);
    currentRightArm = moveTowards(currentRightArm, targetRightArm, ARM_MAX_SPEED_DPS * dtSeconds);
    currentArmBias = moveTowards(currentArmBias, targetArmBias, BIAS_MAX_SPEED_DPS * dtSeconds);

    writeArmServos(currentLeftArm, currentRightArm, currentArmBias);
}

// -----------------------------------------------------------------------------
// ESP-NOW receive
// -----------------------------------------------------------------------------

void handleArmCommand(const ArmCommand &cmd)
{
    if (cmd.hdr.version != PROTOCOL_VERSION)
    {
        packetsRejected++;
        return;
    }

    if (cmd.hdr.type != PKT_ARM_COMMAND)
    {
        packetsRejected++;
        return;
    }

    if (cmd.hdr.sender != NODE_CONTROLLER)
    {
        packetsRejected++;
        return;
    }

    if (hasCommand)
    {
        if (cmd.hdr.seq == lastSeq)
        {
            return; // duplicate packet
        }

        if (cmd.hdr.seq < lastSeq)
        {
            packetsRejected++;
            return; // stale/out-of-order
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
    if (anim.hdr.version != PROTOCOL_VERSION)
    {
        packetsRejected++;
        return;
    }

    if (anim.hdr.type != PKT_ANIMATION_TRIGGER)
    {
        packetsRejected++;
        return;
    }

    // Later:
    // trigger arm animation based on anim.animationId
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
    case PKT_ARM_COMMAND:
        if (len == static_cast<int>(sizeof(ArmCommand)))
        {
            handleArmCommand(*reinterpret_cast<const ArmCommand *>(data));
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

// -----------------------------------------------------------------------------
// Setup / loop
// -----------------------------------------------------------------------------

void setup()
{
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    Serial.println("Arm Node Starting...");

    WiFi.mode(WIFI_STA);

    if (esp_now_init() != ESP_OK)
    {
        Serial.println("ESP-NOW initialization failed");
        return;
    }

    esp_now_register_recv_cb(onDataRecv);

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

    if (now - lastStatsTime >= 5000)
    {
        lastStatsTime = now;
        Serial.printf(
            "[Arms] Uptime: %lus | Packets: %lu | Missed: %lu | Rejected: %lu | Free Heap: %u | Left: %.1f | Right: %.1f | Bias: %.1f\n",
            now / 1000,
            packetsReceived,
            packetsMissed,
            packetsRejected,
            ESP.getFreeHeap(),
            currentLeftArm,
            currentRightArm,
            currentArmBias);
    }

    delay(5);
}