#pragma once

#include <algorithm>

inline constexpr int kLanguageCount = 2;
inline constexpr int kDateFormatCount = 5;
inline constexpr int kBurnInModeCount = 3;
inline constexpr int kSettingsCategoryCount = 4;

struct UiStrings {
    const char* langName;
    const char* awake;
    const char* autoSleep;
    const char* strictGuard;
    const char* brightnessFmt;
    const char* docked;
    const char* themeNames[3];
    const char* clockFontNames[4];
    const char* burnInNames[3];
    const char* dateFormatNames[5];
    const char* weekdays[7];
    const char* targetTimeLabel;
    const char* unitDay;
    const char* unitHour;
    const char* unitMin;
    const char* unitSec;

    // Physical button hint labels
    const char* hintSettings;
    const char* hintTheme;
    const char* hintFont;
    const char* hintMinimal;
    const char* hintBright;
    const char* hintTimer;
    const char* hintSwitch;
    const char* hintStop;
    const char* hintExit;
    const char* hintUnit;
    const char* hintNav;
    const char* hintAdjust;
    const char* hintEnter;
    const char* hintBack;
    const char* hintSaveClose;
    const char* hintEditSave;
    const char* hintPreview;
    const char* hintReset;
    const char* hintClose;
    const char* hintStartPause;
    const char* hintSwipeTip;

    // 2-Level Settings
    const char* settingsTitle;
    const char* categoryNames[4];
    const char* swkbdHint;
    const char* appearanceLabels[5];
    const char* displayLabels[2];
    const char* countdownLabels[6];
    const char* generalLabels[1];

    // OLED warning & About
    const char* oledDangerTitle;
    const char* oledDangerBody;
    const char* oledBrightCaution;
    const char* modelOledInfo;
    const char* modelLcdInfo;
    const char* aboutVersion;
    const char* aboutConfigPath;

    // Quick Timer Modal & Dock
    const char* timerTitle;
    const char* timerSoundLabel;
    const char* timerSoundNames[4];
    const char* timerUnitLabels[3];
    const char* timerDockTitle;
    const char* timerRunningBadge;
    const char* timerPausedBadge;
    const char* timerDoneBadge;
    const char* timerFinishedToast;
    const char* toastTimerStopped;

    const char* onLabel;
    const char* offLabel;
    const char* h24Label;
    const char* h12Label;
    const char* swkbdHeader;
    const char* toastSaved;
    const char* toastThemePrefix;
    const char* toastFontPrefix;
    const char* toastMinimalOn;
    const char* toastMinimalOff;
    const char* toastBrightnessFmt;
};

inline const UiStrings& getStrings(int lang) {
    static const UiStrings kLangs[kLanguageCount] = {
        {
            "简体中文",
            "常亮",
            "自动休眠",
            "严格护屏",
            "亮度 %d%%",
            "底座模式",
            {"经典黑金", "深夜蓝调", "暖木护眼"},
            {"工业窄黑", "经典衬线", "现代等宽", "复古数码"},
            {"关闭", "标准漂移", "严格护屏"},
            {"YYYY年MM月DD日", "YYYY-MM-DD", "YY-MM-DD", "YYMMDD", "MM/DD/YY"},
            {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"},
            "目标时间",
            "天", "时", "分", "秒",
            "设置", "主题", "字体", "纯净", "亮度", "计时", "切换", "停止", "退出",
            "切位", "选择", "调节", "进入", "返回", "保存关闭", "编辑/保存", "试听", "重置", "关闭", "开始/暂停",
            "滑动或按 ZL 切换",
            "设置",
            {"外观显示", "屏幕保护", "倒计时", "通用"},
            "目标名称按    键盘输入",
            {"配色主题", "时钟字体", "日期格式", "时间制式", "显示秒数"},
            {"屏幕常亮", "防烧屏模式"},
            {"倒计时功能", "目标名称", "目标年份", "目标月份", "目标日期", "目标时间"},
            {"界面语言"},
            "OLED 烧屏警告",
            "常亮开启且防烧屏关闭极易导致烧屏，请开启护屏并调低亮度！",
            "OLED 提示：当前亮度较高，建议长按 L 调至 35% 以下。",
            "检测到主机型号：Switch OLED (Aula)",
            "检测到主机型号：Switch LCD（无永久烧屏风险）",
            "SwitchFlipClock v1.1.0 · MIT 开源协议",
            "配置目录：sdmc:/config/SwitchFlipClock/",
            "短期计时器",
            "提示音效",
            {"柔和风铃", "清脆双铃", "学院铃声", "静音"},
            {"小时", "分钟", "秒数"},
            "短期计时",
            "计时中",
            "已暂停",
            "已完成",
            "短期倒计时结束！",
            "短期计时已取消",
            "开启",
            "关闭",
            "24 小时制",
            "12 小时制",
            "输入倒计时目标名称",
            "设置已保存",
            "主题：",
            "字体：",
            "已开启纯净模式",
            "已显示操作提示",
            "亮度 %d%%"
        },
        {
            "English",
            "Awake",
            "Auto Sleep",
            "OLED Guard",
            "Bri %d%%",
            "Docked",
            {"Classic Gold", "Midnight Glass", "Warm Espresso"},
            {"Condensed", "Serif", "Mono Bold", "7-Segment"},
            {"Off", "Standard Shift", "Strict Guard"},
            {"YYYY/MM/DD", "YYYY-MM-DD", "YY-MM-DD", "YYMMDD", "MM/DD/YY"},
            {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"},
            "Target",
            "D", "H", "M", "S",
            "Settings", "Theme", "Font", "Clean", "Bri", "Timer", "Swap", "Stop", "Exit",
            "Unit", "Select", "Adjust", "Enter", "Back", "Save", "Edit/Save", "Test", "Reset", "Close", "Start/Pause",
            "Swipe or ZL",
            "Settings",
            {"Appearance", "Display", "Countdown", "General"},
            "Press    on Title for keyboard",
            {"Theme", "Clock Font", "Date Format", "Time Format", "Show Seconds"},
            {"Keep Awake", "Burn-In Guard"},
            {"Countdown", "Target Name", "Target Year", "Target Month", "Target Day", "Target Time"},
            {"Language"},
            "OLED Burn-In Warning",
            "Keep-Awake with Guard OFF risks burn-in. Enable Guard & dim screen!",
            "OLED Tip: Brightness is high. Hold L to keep under 35%.",
            "Detected Console: Switch OLED (Aula)",
            "Detected Console: Switch LCD (No permanent burn-in risk)",
            "SwitchFlipClock v1.1.0 · MIT License",
            "Config: sdmc:/config/SwitchFlipClock/",
            "Quick Timer",
            "Alert Sound",
            {"Soft Chime", "Double Bell", "Academy Bell", "Muted"},
            {"HR", "MIN", "SEC"},
            "Quick Timer",
            "Running",
            "Paused",
            "Finished",
            "Quick Timer Finished!",
            "Timer stopped",
            "On",
            "Off",
            "24-Hour",
            "12-Hour",
            "Enter countdown target name",
            "Settings Saved",
            "Theme: ",
            "Font: ",
            "Minimal HUD On",
            "HUD Hints Shown",
            "Brightness %d%%"
        }
    };
    return kLangs[std::clamp(lang, 0, kLanguageCount - 1)];
}
