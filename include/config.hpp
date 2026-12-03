#pragma once

#include "countdown.hpp"

#include <string>
#include <vector>

struct AppConfig {
    int language = 0;           // 0 = zh, 1 = en
    bool keepAwake = true;      // Prevent console auto-sleep & screen dim
    int burnInMode = 1;         // 0 = Off, 1 = Standard Shift, 2 = Strict OLED Guard
    int dateFormat = 0;         // 0..4 (includes YYMMDD)

    bool countdownEnabled = true;
    std::string targetTitle = "重要日程";
    DateTime targetDate = {2026, 12, 19, 8, 30, 0};

    int themeIndex = 0;         // 0..2
    int clockFontIndex = 0;     // 0..3 built-in, 4+ custom SD fonts
    std::string customClockFont = "";

    int timerSound = 0;         // 0..3
    int timerPresetSec = 900;   // Default 15 min

    bool use24Hour = true;
    bool showSeconds = true;
    bool minimalHud = false;
};

inline constexpr const char* kDefaultConfigPath = "sdmc:/config/SwitchFlipClock/config.ini";
inline constexpr const char* kCustomFontsDir = "sdmc:/config/SwitchFlipClock/fonts";
inline constexpr int kBuiltInClockFontCount = 4;

void ensureConfigDir();
AppConfig loadConfig(const char* path = kDefaultConfigPath);
bool saveConfig(const AppConfig& cfg, const char* path = kDefaultConfigPath);

int getPresetTitleCount();
const char* getPresetTitle(int idx, int lang);

std::vector<std::string> scanCustomFonts(const char* dirPath = kCustomFontsDir);
std::string getClockFontDisplayName(int fontIndex, int lang, const std::vector<std::string>& customFonts);
