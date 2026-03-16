#pragma once

#include <stdint.h>

/*
    Shared protocol definitions for WALL-E ESP-NOW network

    Nodes:
        CONTROLLER
        HEAD
        ARMS

    All nodes must include this file so packet structures remain identical.
*/

#define PROTOCOL_VERSION 1

// -----------------------------------------------------------------------------
// Node IDs
// -----------------------------------------------------------------------------

enum NodeId : uint8_t
{
    NODE_CONTROLLER = 1,
    NODE_HEAD = 2,
    NODE_ARMS = 3
};

// -----------------------------------------------------------------------------
// Packet types
// -----------------------------------------------------------------------------

enum PacketType : uint8_t
{
    PKT_HEARTBEAT = 1,
    PKT_HEAD_COMMAND = 2,
    PKT_ARM_COMMAND = 3,
    PKT_ANIMATION_TRIGGER = 4,
    PKT_STATUS = 5,
    PKT_ESTOP = 6
};

// -----------------------------------------------------------------------------
// Control modes
// -----------------------------------------------------------------------------

enum ControlMode : uint8_t
{
    MODE_SAFE = 0,
    MODE_MANUAL = 1,
    MODE_MANUAL_ASSIST = 2,
    MODE_ANIMATION = 3,
    MODE_IDLE = 4
};

// -----------------------------------------------------------------------------
// Button flags
// -----------------------------------------------------------------------------

enum ButtonFlags : uint16_t
{
    BTN_A = 1 << 0,
    BTN_B = 1 << 1,
    BTN_X = 1 << 2,
    BTN_Y = 1 << 3,
    BTN_LB = 1 << 4,
    BTN_RB = 1 << 5,
    BTN_VIEW = 1 << 6,
    BTN_MENU = 1 << 7
};

// -----------------------------------------------------------------------------
// Motion flags
// -----------------------------------------------------------------------------

enum MotionFlags : uint8_t
{
    MOTION_NONE = 0,
    MOTION_RETURN_HOME = 1 << 0,
    MOTION_HOLD_POSE = 1 << 1,
    MOTION_MIRROR_ARMS = 1 << 2
};

// -----------------------------------------------------------------------------
// Packet header (present in every packet)
// -----------------------------------------------------------------------------

struct __attribute__((packed)) PacketHeader
{
    uint8_t version; // protocol version
    uint8_t type;    // PacketType
    uint8_t sender;  // NodeId
    uint8_t mode;    // ControlMode
    uint32_t seq;    // sequence number
};

// -----------------------------------------------------------------------------
// Head command packet
// -----------------------------------------------------------------------------

struct __attribute__((packed)) HeadCommand
{
    PacketHeader hdr;

    int16_t headYaw; // stick value or target (-512..512)
    int16_t headPitch;
    int16_t eyeTilt;

    uint16_t buttons;
    uint8_t motionFlags;
};

// -----------------------------------------------------------------------------
// Arm command packet
// -----------------------------------------------------------------------------

struct __attribute__((packed)) ArmCommand
{
    PacketHeader hdr;

    int16_t leftArm;
    int16_t rightArm;
    int16_t armBias;

    uint16_t buttons;
    uint8_t motionFlags;
};

// -----------------------------------------------------------------------------
// Animation trigger packet
// -----------------------------------------------------------------------------

enum AnimationId : uint16_t
{
    ANIM_NONE = 0,
    ANIM_CURIOUS = 1,
    ANIM_SAD = 2,
    ANIM_EXCITED = 3,
    ANIM_SURPRISED = 4,
    ANIM_IDLE_SCAN = 5
};

struct __attribute__((packed)) AnimationTrigger
{
    PacketHeader hdr;

    uint16_t animationId;
    uint8_t priority;
};

// -----------------------------------------------------------------------------
// Heartbeat packet
// -----------------------------------------------------------------------------

struct __attribute__((packed)) HeartbeatPacket
{
    PacketHeader hdr;

    uint32_t uptimeMs;
};

// -----------------------------------------------------------------------------
// Status packet (node -> controller)
// -----------------------------------------------------------------------------

enum FaultFlags : uint8_t
{
    FAULT_NONE = 0,
    FAULT_STALE_COMMAND = 1 << 0,
    FAULT_LIMIT_REACHED = 1 << 1,
    FAULT_BROWNOUT = 1 << 2
};

struct __attribute__((packed)) StatusPacket
{
    PacketHeader hdr;

    uint8_t nodeState;
    uint8_t faultFlags;
    uint32_t lastCommandAgeMs;
};