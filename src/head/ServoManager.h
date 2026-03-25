#pragma once

#include <Adafruit_PWMServoDriver.h>
#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>

class ServoManager
{
public:
    struct ServoDefinition
    {
        const char *id;
        const char *name;
        uint8_t boardIndex;
        uint8_t channel;
        uint16_t defaultMinUs;
        uint16_t defaultCenterUs;
        uint16_t defaultMaxUs;
        bool defaultInvert;
        bool enabled;
    };

    struct ServoCalibration
    {
        uint16_t minUs;
        uint16_t centerUs;
        uint16_t maxUs;
        bool invert;
    };

    struct ServoRuntimeState
    {
        uint16_t currentUs;
    };

    static constexpr size_t MAX_BOARDS = 2;
    static constexpr size_t SERVO_COUNT = 8;
    static constexpr uint16_t HARD_MIN_US = 700;
    static constexpr uint16_t HARD_MAX_US = 2300;

    bool begin();
    size_t getServoCount() const;
    bool isServoActive(size_t index) const;
    int findServoIndexById(const String &id) const;

    const ServoDefinition &getDefinition(size_t index) const;
    const ServoCalibration &getCalibration(size_t index) const;
    const ServoRuntimeState &getRuntimeState(size_t index) const;

    bool moveServoUs(size_t index, uint16_t requestedUs);
    bool centerServo(size_t index);
    void centerAll();

    bool setCalibration(size_t index, uint16_t minUs, uint16_t centerUs, uint16_t maxUs, bool invert);
    bool saveCalibration(size_t index);
    void saveAllCalibrations();
    bool resetCalibration(size_t index);
    void reloadAllCalibrations();

    uint16_t clampToHardLimits(uint16_t valueUs) const;

private:
    static constexpr uint8_t PCA9685_ADDRESS_BASE = 0x40;
    static constexpr uint16_t PCA9685_FREQUENCY_HZ = 50;

    static const ServoDefinition kServoDefinitions[SERVO_COUNT];

    ServoCalibration calibrations_[SERVO_COUNT] = {};
    ServoRuntimeState runtimeStates_[SERVO_COUNT] = {};
    Adafruit_PWMServoDriver boards_[MAX_BOARDS] = {
        Adafruit_PWMServoDriver(PCA9685_ADDRESS_BASE + 0),
        Adafruit_PWMServoDriver(PCA9685_ADDRESS_BASE + 1),
    };
    bool boardInitialized_[MAX_BOARDS] = {};
    Preferences preferences_;

    void initializeDefaults();
    void initializeBoards();
    void loadCalibration(size_t index);
    void writeServo(size_t index, uint16_t pulseUs);
    void sanitizeCalibration(ServoCalibration &calibration) const;
    uint16_t sanitizeCalibrationPoint(uint16_t pulseUs) const;
    String makePreferenceKey(const char *servoId, const char *field) const;
};
