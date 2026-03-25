#include "ServoManager.h"

const ServoManager::ServoDefinition ServoManager::kServoDefinitions[SERVO_COUNT] = {
    {"LEFT_EYE", "Left Eye", 0, 0, 1100, 1500, 1900, false, true},
    {"RIGHT_EYE", "Right Eye", 0, 1, 1100, 1500, 1900, true, true},
    {"LEFT_BROW", "Left Brow", 0, 2, 1100, 1500, 1900, false, true},
    {"RIGHT_BROW", "Right Brow", 0, 3, 1100, 1500, 1900, true, true},
    {"LEFT_PANEL", "Left Panel", 0, 4, 1000, 1500, 2000, false, true},
    {"RIGHT_PANEL", "Right Panel", 0, 5, 1000, 1500, 2000, true, true},
    {"NECK_YAW", "Neck Yaw", 0, 6, 1000, 1500, 2000, false, false},
    {"NECK_PITCH", "Neck Pitch", 0, 7, 1000, 1500, 2000, false, false},
};

bool ServoManager::begin()
{
    initializeDefaults();
    initializeBoards();

    if (!preferences_.begin("servo-cal", false))
    {
        Serial.println("Preferences initialization failed");
        return false;
    }

    reloadAllCalibrations();
    centerAll();
    return true;
}

size_t ServoManager::getServoCount() const
{
    return SERVO_COUNT;
}

bool ServoManager::isServoActive(size_t index) const
{
    return index < SERVO_COUNT && kServoDefinitions[index].enabled;
}

int ServoManager::findServoIndexById(const String &id) const
{
    for (size_t index = 0; index < SERVO_COUNT; ++index)
    {
        if (id.equals(kServoDefinitions[index].id))
        {
            return static_cast<int>(index);
        }
    }

    return -1;
}

const ServoManager::ServoDefinition &ServoManager::getDefinition(size_t index) const
{
    return kServoDefinitions[index];
}

const ServoManager::ServoCalibration &ServoManager::getCalibration(size_t index) const
{
    return calibrations_[index];
}

const ServoManager::ServoRuntimeState &ServoManager::getRuntimeState(size_t index) const
{
    return runtimeStates_[index];
}

bool ServoManager::moveServoUs(size_t index, uint16_t requestedUs)
{
    if (!isServoActive(index))
    {
        return false;
    }

    uint16_t clampedUs = clampToHardLimits(requestedUs);
    writeServo(index, clampedUs);
    runtimeStates_[index].currentUs = clampedUs;
    return true;
}

bool ServoManager::centerServo(size_t index)
{
    if (!isServoActive(index))
    {
        return false;
    }

    return moveServoUs(index, calibrations_[index].centerUs);
}

void ServoManager::centerAll()
{
    for (size_t index = 0; index < SERVO_COUNT; ++index)
    {
        if (isServoActive(index))
        {
            centerServo(index);
        }
    }
}

bool ServoManager::setCalibration(size_t index, uint16_t minUs, uint16_t centerUs, uint16_t maxUs, bool invert)
{
    if (!isServoActive(index))
    {
        return false;
    }

    ServoCalibration calibration = {
        sanitizeCalibrationPoint(minUs),
        sanitizeCalibrationPoint(centerUs),
        sanitizeCalibrationPoint(maxUs),
        invert,
    };
    sanitizeCalibration(calibration);
    calibrations_[index] = calibration;
    return true;
}

bool ServoManager::saveCalibration(size_t index)
{
    if (!isServoActive(index))
    {
        return false;
    }

    const ServoDefinition &definition = kServoDefinitions[index];
    const ServoCalibration &calibration = calibrations_[index];
    preferences_.putUShort(makePreferenceKey(definition.id, "min").c_str(), calibration.minUs);
    preferences_.putUShort(makePreferenceKey(definition.id, "center").c_str(), calibration.centerUs);
    preferences_.putUShort(makePreferenceKey(definition.id, "max").c_str(), calibration.maxUs);
    preferences_.putBool(makePreferenceKey(definition.id, "invert").c_str(), calibration.invert);
    return true;
}

void ServoManager::saveAllCalibrations()
{
    for (size_t index = 0; index < SERVO_COUNT; ++index)
    {
        if (isServoActive(index))
        {
            saveCalibration(index);
        }
    }
}

bool ServoManager::resetCalibration(size_t index)
{
    if (!isServoActive(index))
    {
        return false;
    }

    const ServoDefinition &definition = kServoDefinitions[index];
    calibrations_[index] = {
        definition.defaultMinUs,
        definition.defaultCenterUs,
        definition.defaultMaxUs,
        definition.defaultInvert,
    };
    runtimeStates_[index].currentUs = definition.defaultCenterUs;
    return true;
}

void ServoManager::reloadAllCalibrations()
{
    for (size_t index = 0; index < SERVO_COUNT; ++index)
    {
        if (isServoActive(index))
        {
            loadCalibration(index);
        }
    }
}

uint16_t ServoManager::clampToHardLimits(uint16_t valueUs) const
{
    return constrain(valueUs, HARD_MIN_US, HARD_MAX_US);
}

void ServoManager::initializeDefaults()
{
    for (size_t index = 0; index < SERVO_COUNT; ++index)
    {
        const ServoDefinition &definition = kServoDefinitions[index];
        calibrations_[index] = {
            definition.defaultMinUs,
            definition.defaultCenterUs,
            definition.defaultMaxUs,
            definition.defaultInvert,
        };
        runtimeStates_[index].currentUs = definition.defaultCenterUs;
    }
}

void ServoManager::initializeBoards()
{
    Wire.begin();

    for (size_t boardIndex = 0; boardIndex < MAX_BOARDS; ++boardIndex)
    {
        bool boardUsed = false;
        for (size_t servoIndex = 0; servoIndex < SERVO_COUNT; ++servoIndex)
        {
            if (kServoDefinitions[servoIndex].enabled && kServoDefinitions[servoIndex].boardIndex == boardIndex)
            {
                boardUsed = true;
                break;
            }
        }

        if (!boardUsed)
        {
            continue;
        }

        boards_[boardIndex].begin();
        boards_[boardIndex].setOscillatorFrequency(27000000);
        boards_[boardIndex].setPWMFreq(PCA9685_FREQUENCY_HZ);
        boardInitialized_[boardIndex] = true;
        delay(10);
    }
}

void ServoManager::loadCalibration(size_t index)
{
    const ServoDefinition &definition = kServoDefinitions[index];
    ServoCalibration calibration = {
        preferences_.getUShort(makePreferenceKey(definition.id, "min").c_str(), definition.defaultMinUs),
        preferences_.getUShort(makePreferenceKey(definition.id, "center").c_str(), definition.defaultCenterUs),
        preferences_.getUShort(makePreferenceKey(definition.id, "max").c_str(), definition.defaultMaxUs),
        preferences_.getBool(makePreferenceKey(definition.id, "invert").c_str(), definition.defaultInvert),
    };

    sanitizeCalibration(calibration);
    calibrations_[index] = calibration;
    runtimeStates_[index].currentUs = calibration.centerUs;
}

void ServoManager::writeServo(size_t index, uint16_t pulseUs)
{
    const ServoDefinition &definition = kServoDefinitions[index];
    if (definition.boardIndex >= MAX_BOARDS || !boardInitialized_[definition.boardIndex])
    {
        return;
    }

    uint16_t outputUs = pulseUs;
    const ServoCalibration &calibration = calibrations_[index];
    if (calibration.invert)
    {
        outputUs = calibration.minUs + calibration.maxUs - pulseUs;
        outputUs = clampToHardLimits(outputUs);
    }

    // Future extension: tighten per-servo hardware limits here if a linkage
    // proves it needs narrower bounds than the global clamp.
    boards_[definition.boardIndex].writeMicroseconds(definition.channel, outputUs);
}

void ServoManager::sanitizeCalibration(ServoCalibration &calibration) const
{
    calibration.minUs = sanitizeCalibrationPoint(calibration.minUs);
    calibration.centerUs = sanitizeCalibrationPoint(calibration.centerUs);
    calibration.maxUs = sanitizeCalibrationPoint(calibration.maxUs);

    if (calibration.minUs > calibration.maxUs)
    {
        uint16_t temp = calibration.minUs;
        calibration.minUs = calibration.maxUs;
        calibration.maxUs = temp;
    }

    calibration.centerUs = constrain(calibration.centerUs, calibration.minUs, calibration.maxUs);
}

uint16_t ServoManager::sanitizeCalibrationPoint(uint16_t pulseUs) const
{
    return clampToHardLimits(pulseUs);
}

String ServoManager::makePreferenceKey(const char *servoId, const char *field) const
{
    String servoKey = "uk";
    if (strcmp(servoId, "LEFT_EYE") == 0)
        servoKey = "le";
    else if (strcmp(servoId, "RIGHT_EYE") == 0)
        servoKey = "re";
    else if (strcmp(servoId, "LEFT_BROW") == 0)
        servoKey = "lb";
    else if (strcmp(servoId, "RIGHT_BROW") == 0)
        servoKey = "rb";
    else if (strcmp(servoId, "LEFT_PANEL") == 0)
        servoKey = "lp";
    else if (strcmp(servoId, "RIGHT_PANEL") == 0)
        servoKey = "rp";
    else if (strcmp(servoId, "NECK_YAW") == 0)
        servoKey = "ny";
    else if (strcmp(servoId, "NECK_PITCH") == 0)
        servoKey = "np";

    String fieldKey = "uk";
    if (strcmp(field, "min") == 0)
        fieldKey = "mn";
    else if (strcmp(field, "center") == 0)
        fieldKey = "ct";
    else if (strcmp(field, "max") == 0)
        fieldKey = "mx";
    else if (strcmp(field, "invert") == 0)
        fieldKey = "iv";

    return servoKey + "." + fieldKey;
}
