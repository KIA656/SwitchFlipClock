#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <sys/stat.h>

namespace {

const char* kPresetTitles[] = {
    "重要日程",
    "2027考研初试",
    "期末考试",
    "英语六级",
    "项目截止",
    "纪念日",
    "假期倒计时"
};

constexpr int kPresetTitleCount = static_cast<int>(sizeof(kPresetTitles) / sizeof(kPresetTitles[0]));

const char* kBuiltInFontNames[kBuiltInFontCount] = {
    "机械粗体",
    "经典衬线",
    "复古数码"
};

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

bool parseIntSafe(const std::string& s, int& out) {
    if (s.empty()) {
        return false;
    }
    char* endPtr = nullptr;
    errno = 0;
    long val = std::strtol(s.c_str(), &endPtr, 10);
    if (errno != 0 || endPtr == s.c_str()) {
        return false;
    }
    while (*endPtr != '\0') {
        if (!std::isspace(static_cast<unsigned char>(*endPtr))) {
            return false;
        }
        ++endPtr;
    }
    out = static_cast<int>(val);
    return true;
}

bool parseBoolSafe(const std::string& s, bool& out) {
    std::string lower;
    lower.reserve(s.size());
    for (char ch : s) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") {
        out = true;
        return true;
    }
    if (lower == "0" || lower == "false" || lower == "no" || lower == "off") {
        out = false;
        return true;
    }
    return false;
}

bool parseDate(const std::string& s, DateTime& dt) {
    int y = 0, m = 0, d = 0;
    if (std::sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3) {
        return false;
    }
    y = std::clamp(y, 2024, 2099);
    m = std::clamp(m, 1, 12);
    d = std::clamp(d, 1, daysInMonth(y, m));
    dt.year = y;
    dt.month = m;
    dt.day = d;
    return true;
}

bool parseTimeHM(const std::string& s, DateTime& dt) {
    int h = 0, m = 0;
    if (std::sscanf(s.c_str(), "%d:%d", &h, &m) != 2) {
        return false;
    }
    dt.hour = std::clamp(h, 0, 23);
    dt.minute = std::clamp(m, 0, 59);
    dt.second = 0;
    return true;
}

bool hasFontExtension(const std::string& name) {
    if (name.size() < 4) {
        return false;
    }
    std::string ext = name.substr(name.size() - 4);
    for (char& ch : ext) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return ext == ".ttf" || ext == ".otf";
}

void clampConfig(AppConfig& cfg) {
    cfg.targetDate.year = std::clamp(cfg.targetDate.year, 2024, 2099);
    cfg.targetDate.month = std::clamp(cfg.targetDate.month, 1, 12);
    cfg.targetDate.day = std::clamp(cfg.targetDate.day, 1, daysInMonth(cfg.targetDate.year, cfg.targetDate.month));
    cfg.targetDate.hour = std::clamp(cfg.targetDate.hour, 0, 23);
    cfg.targetDate.minute = std::clamp(cfg.targetDate.minute, 0, 59);
    cfg.targetDate.second = 0;

    cfg.themeIndex = std::clamp(cfg.themeIndex, 0, 3);
    if (cfg.fontIndex < 0) {
        cfg.fontIndex = 0;
    }
    if (cfg.targetTitle.empty()) {
        cfg.targetTitle = "倒计时目标";
    }
}

} // namespace

void ensureConfigDir() {
    mkdir("sdmc:/config", 0777);
    mkdir("sdmc:/config/SwitchFlipClock", 0777);
    mkdir(kCustomFontsDir, 0777);
}

AppConfig loadConfig(const char* path) {
    AppConfig cfg;
    ensureConfigDir();

    FILE* fp = std::fopen(path, "r");
    if (!fp) {
        saveConfig(cfg, path);
        return cfg;
    }

    char lineBuf[512];
    while (std::fgets(lineBuf, sizeof(lineBuf), fp) != nullptr) {
        std::string line = trim(lineBuf);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') {
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = trim(line.substr(0, eq));
        const std::string val = trim(line.substr(eq + 1));

        if (key == "countdown_enabled") {
            parseBoolSafe(val, cfg.countdownEnabled);
        } else if (key == "target_title" || key == "exam_title") {
            if (!val.empty()) {
                cfg.targetTitle = val;
            }
        } else if (key == "target_date" || key == "exam_date") {
            parseDate(val, cfg.targetDate);
        } else if (key == "target_time" || key == "exam_time") {
            parseTimeHM(val, cfg.targetDate);
        } else if (key == "theme_index") {
            int tmp = 0;
            if (parseIntSafe(val, tmp)) {
                cfg.themeIndex = tmp;
            }
        } else if (key == "font_index") {
            int tmp = 0;
            if (parseIntSafe(val, tmp)) {
                cfg.fontIndex = tmp;
            }
        } else if (key == "custom_font") {
            cfg.customFontFile = val;
        } else if (key == "use_24h") {
            parseBoolSafe(val, cfg.use24Hour);
        } else if (key == "show_seconds") {
            parseBoolSafe(val, cfg.showSeconds);
        } else if (key == "oled_pixel_shift") {
            parseBoolSafe(val, cfg.oledPixelShift);
        } else if (key == "minimal_hud") {
            parseBoolSafe(val, cfg.minimalHud);
        }
    }

    std::fclose(fp);
    clampConfig(cfg);
    return cfg;
}

bool saveConfig(const AppConfig& cfgIn, const char* path) {
    ensureConfigDir();

    AppConfig cfg = cfgIn;
    clampConfig(cfg);

    FILE* fp = std::fopen(path, "w");
    if (!fp) {
        return false;
    }

    std::fprintf(fp, "# SwitchFlipClock 翻页常亮时钟配置文件 (UTF-8)\n");
    std::fprintf(fp, "# 可将自定义 .ttf / .otf 字体放入 sdmc:/config/SwitchFlipClock/fonts/ 目录。\n\n");
    std::fprintf(fp, "countdown_enabled=%d\n", cfg.countdownEnabled ? 1 : 0);
    std::fprintf(fp, "target_title=%s\n", cfg.targetTitle.c_str());
    std::fprintf(fp, "target_date=%04d-%02d-%02d\n", cfg.targetDate.year, cfg.targetDate.month, cfg.targetDate.day);
    std::fprintf(fp, "target_time=%02d:%02d\n", cfg.targetDate.hour, cfg.targetDate.minute);
    std::fprintf(fp, "theme_index=%d\n", cfg.themeIndex);
    std::fprintf(fp, "font_index=%d\n", cfg.fontIndex);
    std::fprintf(fp, "custom_font=%s\n", cfg.customFontFile.c_str());
    std::fprintf(fp, "use_24h=%d\n", cfg.use24Hour ? 1 : 0);
    std::fprintf(fp, "show_seconds=%d\n", cfg.showSeconds ? 1 : 0);
    std::fprintf(fp, "oled_pixel_shift=%d\n", cfg.oledPixelShift ? 1 : 0);
    std::fprintf(fp, "minimal_hud=%d\n", cfg.minimalHud ? 1 : 0);

    std::fclose(fp);
    return true;
}

int getPresetTitleCount() {
    return kPresetTitleCount;
}

const char* getPresetTitle(int idx) {
    if (idx < 0 || idx >= kPresetTitleCount) {
        return kPresetTitles[0];
    }
    return kPresetTitles[idx];
}

const char* getBuiltInFontName(int idx) {
    if (idx < 0 || idx >= kBuiltInFontCount) {
        return kBuiltInFontNames[0];
    }
    return kBuiltInFontNames[idx];
}

std::vector<std::string> scanCustomFonts(const char* dirPath) {
    std::vector<std::string> result;
    DIR* dir = opendir(dirPath);
    if (!dir) {
        return result;
    }

    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name = ent->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        if (hasFontExtension(name)) {
            result.push_back(name);
        }
    }
    closedir(dir);

    std::sort(result.begin(), result.end());
    return result;
}

std::string getFontDisplayName(int fontIndex, const std::vector<std::string>& customFonts) {
    if (fontIndex >= 0 && fontIndex < kBuiltInFontCount) {
        return getBuiltInFontName(fontIndex);
    }
    const int customIdx = fontIndex - kBuiltInFontCount;
    if (customIdx >= 0 && customIdx < static_cast<int>(customFonts.size())) {
        const std::string& filename = customFonts[static_cast<size_t>(customIdx)];
        if (filename.size() > 4) {
            return filename.substr(0, filename.size() - 4);
        }
        return filename;
    }
    return getBuiltInFontName(0);
}
