#pragma once

#include "countdown.hpp"

#include <string>
#include <vector>

struct AppConfig {
    bool countdownEnabled = true;
    std::string targetTitle = "重要日程";
    DateTime targetDate = {2026, 12, 19, 8, 30, 0};
    int themeIndex = 0;
    int fontIndex = 0;
    std::string customFontFile = "";
    bool use24Hour = true;
    bool showSeconds = true;
    bool oledPixelShift = true;
    bool minimalHud = false;
};

inline constexpr const char* kDefaultConfigPath = "sdmc:/config/SwitchFlipClock/config.ini";
inline constexpr const char* kCustomFontsDir = "sdmc:/config/SwitchFlipClock/fonts";
inline constexpr int kBuiltInFontCount = 3;

void ensureConfigDir();
AppConfig loadConfig(const char* path = kDefaultConfigPath);
bool saveConfig(const AppConfig& cfg, const char* path = kDefaultConfigPath);

int getPresetTitleCount();
const char* getPresetTitle(int idx);

const char* getBuiltInFontName(int idx);
std::vector<std::string> scanCustomFonts(const char* dirPath = kCustomFontsDir);
std::string getFontDisplayName(int fontIndex, const std::vector<std::string>& customFonts);
