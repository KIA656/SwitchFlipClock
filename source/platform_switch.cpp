#include "platform_switch.hpp"

#include <algorithm>

SwitchPlatform::~SwitchPlatform() {
    shutdown();
}

bool SwitchPlatform::init(bool initialKeepAwake) {
    if (initialized_) {
        return true;
    }

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad_);
    hidInitializeTouchScreen();

    if (R_SUCCEEDED(romfsInit())) {
        romfsInit_ = true;
    }

    // Horizon 16.0.0+ requires PlServiceType_User for shared system fonts.
    if (R_SUCCEEDED(plInitialize(PlServiceType_User))) {
        plInit_ = true;
    }

    if (R_SUCCEEDED(psmInitialize())) {
        psmInit_ = true;
    }

    if (R_SUCCEEDED(setsysInitialize())) {
        SetSysProductModel model = static_cast<SetSysProductModel>(0);
        if (R_SUCCEEDED(setsysGetProductModel(&model))) {
            isOled_ = (model == SetSysProductModel_Aula);
        }
        setsysExit();
    }

    if (R_SUCCEEDED(lblInitialize())) {
        lblInit_ = true;
        float b = 0.5f;
        if (R_SUCCEEDED(lblGetCurrentBrightnessSetting(&b))) {
            initialBrightness_ = std::clamp(b, 0.05f, 1.0f);
            currentBrightness_ = initialBrightness_;
            hasInitialBrightness_ = true;
        }
        bool autoB = false;
        if (R_SUCCEEDED(lblIsAutoBrightnessControlEnabled(&autoB))) {
            initialAutoBrightness_ = autoB;
        }
    }

    initialized_ = true;
    setKeepAwake(initialKeepAwake);
    return true;
}

void SwitchPlatform::setKeepAwake(bool enabled) {
    if (!initialized_) {
        return;
    }
    keepAwake_ = enabled;
    if (enabled) {
        appletSetAutoSleepDisabled(true);
        appletSetMediaPlaybackState(true);
        appletSetIdleTimeDetectionExtension(AppletIdleTimeDetectionExtension_ExtendedUnsafe);
    } else {
        appletSetIdleTimeDetectionExtension(AppletIdleTimeDetectionExtension_None);
        appletSetMediaPlaybackState(false);
        appletSetAutoSleepDisabled(false);
    }
}

void SwitchPlatform::shutdown() {
    if (!initialized_) {
        return;
    }

    // Always restore normal system sleep and idle behavior on exit.
    setKeepAwake(false);

    // Restore user's original backlight settings if we adjusted brightness.
    if (lblInit_) {
        if (brightnessModified_ && hasInitialBrightness_) {
            lblSetCurrentBrightnessSetting(initialBrightness_);
            if (initialAutoBrightness_) {
                lblEnableAutoBrightnessControl();
            }
        }
        lblExit();
        lblInit_ = false;
    }

    if (psmInit_) {
        psmExit();
        psmInit_ = false;
    }

    // Important: caller must close all SDL_ttf fonts before calling platform.shutdown().
    if (plInit_) {
        plExit();
        plInit_ = false;
    }

    if (romfsInit_) {
        romfsExit();
        romfsInit_ = false;
    }

    initialized_ = false;
}

bool SwitchPlatform::getSharedFontData(PlFontData& outFont) const {
    if (!plInit_) {
        return false;
    }
    if (R_SUCCEEDED(plGetSharedFontByType(&outFont, PlSharedFontType_ChineseSimplified))) {
        if (outFont.address != nullptr && outFont.size > 0) {
            return true;
        }
    }
    if (R_SUCCEEDED(plGetSharedFontByType(&outFont, PlSharedFontType_Standard))) {
        if (outFont.address != nullptr && outFont.size > 0) {
            return true;
        }
    }
    return false;
}

bool SwitchPlatform::getLocalTime(DateTime& outDt, uint32_t& outWday) const {
    u64 timestamp = 0;
    if (R_FAILED(timeGetCurrentTime(TimeType_LocalSystemClock, &timestamp))) {
        return false;
    }

    TimeCalendarTime cal = {};
    TimeCalendarAdditionalInfo info = {};
    if (R_FAILED(timeToCalendarTimeWithMyRule(timestamp, &cal, &info))) {
        return false;
    }

    outDt.year = static_cast<int>(cal.year);
    outDt.month = static_cast<int>(cal.month);
    outDt.day = static_cast<int>(cal.day);
    outDt.hour = static_cast<int>(cal.hour);
    outDt.minute = static_cast<int>(cal.minute);
    outDt.second = static_cast<int>(cal.second);
    outWday = info.wday;
    return true;
}

PowerStatus SwitchPlatform::getPowerStatus() const {
    PowerStatus status;
    if (!psmInit_) {
        return status;
    }

    u32 pct = 0;
    if (R_SUCCEEDED(psmGetBatteryChargePercentage(&pct))) {
        status.batteryPercent = std::min<uint32_t>(pct, 100U);
        status.valid = true;
    }

    PsmChargerType charger = PsmChargerType_Unconnected;
    if (R_SUCCEEDED(psmGetChargerType(&charger))) {
        status.isCharging = (charger != PsmChargerType_Unconnected);
    }

    return status;
}

bool SwitchPlatform::isHandheld() const {
    return appletGetOperationMode() == AppletOperationMode_Handheld;
}

float SwitchPlatform::getBrightness() const {
    if (brightnessModified_) {
        return currentBrightness_;
    }
    if (!lblInit_) {
        return currentBrightness_;
    }
    float b = currentBrightness_;
    if (R_SUCCEEDED(lblGetCurrentBrightnessSetting(&b))) {
        return std::clamp(b, 0.0f, 1.0f);
    }
    return currentBrightness_;
}

void SwitchPlatform::setBrightness(float value) {
    if (!lblInit_ || !isHandheld()) {
        return;
    }

    if (!brightnessModified_) {
        lblDisableAutoBrightnessControl();
        brightnessModified_ = true;
    }

    currentBrightness_ = std::clamp(value, 0.05f, 1.0f);
    lblSetCurrentBrightnessSetting(currentBrightness_);
}

void SwitchPlatform::adjustBrightness(float delta) {
    if (!lblInit_ || !isHandheld()) {
        return;
    }

    if (!brightnessModified_) {
        lblDisableAutoBrightnessControl();
        float cur = currentBrightness_;
        if (R_SUCCEEDED(lblGetCurrentBrightnessSetting(&cur))) {
            currentBrightness_ = std::clamp(cur, 0.05f, 1.0f);
        }
        brightnessModified_ = true;
    }

    currentBrightness_ = std::clamp(currentBrightness_ + delta, 0.05f, 1.0f);
    lblSetCurrentBrightnessSetting(currentBrightness_);
}

InputState SwitchPlatform::pollInput() {
    InputState input;
    padUpdate(&pad_);
    input.down = padGetButtonsDown(&pad_);
    input.held = padGetButtons(&pad_);

    HidTouchScreenState touch = {};
    if (hidGetTouchScreenStates(&touch, 1) > 0 && touch.count > 0) {
        const int curX = static_cast<int>(touch.touches[0].x);
        const int curY = static_cast<int>(touch.touches[0].y);
        if (!prevTouchDown_) {
            touchStartX_ = curX;
            touchStartY_ = curY;
            touchLastX_ = curX;
            touchLastY_ = curY;
            touchSwipeFired_ = false;
        } else {
            touchLastX_ = curX;
            touchLastY_ = curY;
            const int dx = curX - touchStartX_;
            const int dy = curY - touchStartY_;
            if (!touchSwipeFired_ && (std::abs(dx) >= 38 || std::abs(dy) >= 32)) {
                input.swiped = true;
                input.swipeDx = dx;
                input.swipeDy = dy;
                input.swipeStartX = touchStartX_;
                input.swipeStartY = touchStartY_;
                touchSwipeFired_ = true;
            }
        }
        prevTouchDown_ = true;
    } else {
        if (prevTouchDown_ && !touchSwipeFired_) {
            const int dx = touchLastX_ - touchStartX_;
            const int dy = touchLastY_ - touchStartY_;
            if (std::abs(dx) < 24 && std::abs(dy) < 24) {
                input.tapped = true;
                input.tapX = touchLastX_;
                input.tapY = touchLastY_;
            }
        }
        prevTouchDown_ = false;
        touchSwipeFired_ = false;
    }

    return input;
}

bool SwitchPlatform::showTextInput(const char* header, const std::string& initial, std::string& outText) const {
    SwkbdConfig kbd;
    if (R_FAILED(swkbdCreate(&kbd, 0))) {
        return false;
    }

    swkbdConfigMakePresetDefault(&kbd);
    if (header) {
        swkbdConfigSetHeaderText(&kbd, header);
    }
    swkbdConfigSetInitialText(&kbd, initial.c_str());

    char buf[128] = {};
    const Result rc = swkbdShow(&kbd, buf, sizeof(buf));
    swkbdClose(&kbd);

    if (R_SUCCEEDED(rc) && buf[0] != '\0') {
        outText = buf;
        return true;
    }
    return false;
}
