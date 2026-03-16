#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <Bluepad32.h>
#include "config.h"
#include "shared.h"

GamepadPtr myGamepad;

static const int LED_PIN = 2;

uint32_t seqNum = 0;
uint32_t packetsSent = 0;
unsigned long lastStatsTime = 0;
unsigned long lastSendTime = 0;

ControlMode currentMode = MODE_MANUAL_ASSIST;
bool lastRbState = false;

int16_t applyDeadzone(int16_t value, int16_t deadzone = 40)
{
    return (abs(value) < deadzone) ? 0 : value;
}

uint16_t readButtons(GamepadPtr gp)
{
    uint16_t buttons = 0;
    if (!gp)
        return 0;

    buttons |= (gp->a() ? BTN_A : 0);
    buttons |= (gp->b() ? BTN_B : 0);
    buttons |= (gp->x() ? BTN_X : 0);
    buttons |= (gp->y() ? BTN_Y : 0);
    buttons |= (gp->l1() ? BTN_LB : 0);
    buttons |= (gp->r1() ? BTN_RB : 0);
    buttons |= (gp->miscSelect() ? BTN_VIEW : 0);
    buttons |= (gp->miscStart() ? BTN_MENU : 0);

    return buttons;
}

void onConnectedGamepad(GamepadPtr gp)
{
    myGamepad = gp;
    digitalWrite(LED_PIN, HIGH);
    Serial.printf("Gamepad connected: %s\n", myGamepad->getModelName().c_str());
}

void onDisconnectedGamepad(GamepadPtr gp)
{
    Serial.printf("Gamepad disconnected: %s\n", gp->getModelName().c_str());
    digitalWrite(LED_PIN, LOW);
    myGamepad = nullptr;
}

void onDataSent(const uint8_t *mac_addr, esp_now_send_status_t status)
{
    if (status != ESP_NOW_SEND_SUCCESS)
    {
        Serial.printf("Data send failed, status: %d\n", status);
    }
}

bool addPeer(const uint8_t *mac)
{
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, mac, 6);
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    return esp_now_add_peer(&peerInfo) == ESP_OK;
}

void setup()
{
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    WiFi.mode(WIFI_STA);

    if (esp_now_init() != ESP_OK)
    {
        Serial.println("ESP-NOW initialization failed");
        return;
    }

    esp_now_register_send_cb(onDataSent);

    if (!addPeer(HEAD_NODE_MAC))
    {
        Serial.println("Failed to add HEAD peer");
    }
    if (!addPeer(ARM_NODE_MAC))
    {
        Serial.println("Failed to add ARM peer");
    }

    BP32.setup(&onConnectedGamepad, &onDisconnectedGamepad);
    BP32.forgetBluetoothKeys();
}

void updateModeFromController(GamepadPtr gp)
{
    if (!gp || !gp->isConnected())
    {
        currentMode = MODE_SAFE;
        lastRbState = false;
        return;
    }

    bool rb = gp->r1();
    if (rb && !lastRbState)
    {
        currentMode = (currentMode == MODE_MANUAL) ? MODE_MANUAL_ASSIST : MODE_MANUAL;
        Serial.printf("Mode changed to: %u\n", currentMode);
    }
    lastRbState = rb;
}

void buildHeadCommand(HeadCommand &cmd)
{
    memset(&cmd, 0, sizeof(cmd));

    cmd.hdr.version = 1;
    cmd.hdr.type = PKT_HEAD_COMMAND;
    cmd.hdr.mode = currentMode;
    cmd.hdr.seq = seqNum;

    if (myGamepad && myGamepad->isConnected())
    {
        cmd.headYaw = applyDeadzone(myGamepad->axisX());
        cmd.headPitch = applyDeadzone(myGamepad->axisY());
        cmd.eyeTilt = applyDeadzone(myGamepad->axisRX()) / 2;
        cmd.buttons = readButtons(myGamepad);
    }
}

void buildArmCommand(ArmCommand &cmd)
{
    memset(&cmd, 0, sizeof(cmd));

    cmd.hdr.version = 1;
    cmd.hdr.type = PKT_ARM_COMMAND;
    cmd.hdr.mode = currentMode;
    cmd.hdr.seq = seqNum;

    if (myGamepad && myGamepad->isConnected())
    {
        int16_t armLift = applyDeadzone(myGamepad->axisRY());
        int16_t armBias = applyDeadzone(myGamepad->axisRX());

        cmd.leftArm = armLift;
        cmd.rightArm = armLift;
        cmd.armBias = armBias;
        cmd.buttons = readButtons(myGamepad);
    }
}

void loop()
{
    BP32.update();
    updateModeFromController(myGamepad);

    unsigned long now = millis();

    if (now - lastSendTime >= 20)
    {
        lastSendTime = now;
        seqNum++;

        HeadCommand headCmd;
        ArmCommand armCmd;

        buildHeadCommand(headCmd);
        buildArmCommand(armCmd);

        esp_now_send(HEAD_NODE_MAC, reinterpret_cast<uint8_t *>(&headCmd), sizeof(headCmd));
        esp_now_send(ARM_NODE_MAC, reinterpret_cast<uint8_t *>(&armCmd), sizeof(armCmd));
        packetsSent += 2;
    }

    if (now - lastStatsTime >= 5000)
    {
        lastStatsTime = now;
        Serial.printf("[Controller] Uptime: %lus | Packets Sent: %lu | Free Heap: %u | Mode: %u\n",
                      now / 1000, packetsSent, ESP.getFreeHeap(), currentMode);
    }
}