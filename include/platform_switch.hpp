#pragma once

#include "countdown.hpp"

#include <switch.h>
#include <cstdint>
#include <string>

struct PowerStatus {
    uint32_t batteryPercent = 100;
    bool isCharging = false;
    bool valid = false;
};

struct InputState {
    uint64_t down = 0;
    uint64_t held = 0;
    bool tapped = false;
    int tapX = 0;
    int tapY = 0;
    bool swiped = false;
    int swipeDx = 0;
    int swipeDy = 0;
    int swipeStartX = 0;
    int swipeStartY = 0;
};

class SwitchPlatform {
public:
    SwitchPlatform() = default;
    ~SwitchPlatform();

    SwitchPlatform(const SwitchPlatform&) = delete;
    SwitchPlatform& operator=(const SwitchPlatform&) = delete;

    bool init(bool initialKeepAwake = true);
    void shutdown();

    void setKeepAwake(bool enabled);
    bool isKeepAwake() const { return keepAwake_; }
    bool isOledModel() const { return isOled_; }

    bool getSharedFontData(PlFontData& outFont) const;
    bool getLocalTime(DateTime& outDt, uint32_t& outWday) const;
    PowerStatus getPowerStatus() const;

    bool isHandheld() const;
    float getBrightness() const;
    void setBrightness(float value);
    void adjustBrightness(float delta);

    InputState pollInput();
    bool showTextInput(const char* header, const std::string& initial, std::string& outText) const;

private:
    bool initialized_ = false;
    bool keepAwake_ = false;
    bool isOled_ = false;
    bool romfsInit_ = false;
    bool plInit_ = false;
    bool psmInit_ = false;
    bool lblInit_ = false;

    bool hasInitialBrightness_ = false;
    bool initialAutoBrightness_ = false;
    bool brightnessModified_ = false;
    float initialBrightness_ = 0.5f;
    float currentBrightness_ = 0.5f;

    PadState pad_ = {};
    bool prevTouchDown_ = false;
    int touchStartX_ = 0;
    int touchStartY_ = 0;
    int touchLastX_ = 0;
    int touchLastY_ = 0;
    bool touchSwipeFired_ = false;
};
