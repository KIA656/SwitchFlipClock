#include "audio.hpp"
#include "config.hpp"
#include "countdown.hpp"
#include "i18n.hpp"
#include "platform_switch.hpp"
#include "renderer.hpp"
#include "theme.hpp"

#include <SDL.h>
#include <SDL_ttf.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kPowerRefreshMs = 5000;
constexpr uint32_t kShiftStandardMs = 60000;
constexpr uint32_t kShiftStrictMs = 30000;
constexpr uint32_t kStrictDialCycleMs = 1200000;
constexpr uint32_t kStrictHideHudMs = 60000;
constexpr uint32_t kStrictDimDelayMs = 120000;
constexpr uint32_t kToastDurationMs = 2000;

constexpr uint32_t kHoldInitialDelayMs = 300;
constexpr uint32_t kBrightRepeatMs = 50;
constexpr uint32_t kNavRepeatMs = 95;

int findPresetIndex(const std::string& title, int lang) {
    const int n = getPresetTitleCount();
    for (int i = 0; i < n; ++i) {
        if (title == getPresetTitle(i, lang)) {
            return i;
        }
    }
    return -1;
}

int totalClockFontCount(const std::vector<std::string>& customFonts) {
    return kBuiltInClockFontCount + static_cast<int>(customFonts.size());
}

void syncCustomFonts(AppConfig& cfg, const std::vector<std::string>& customFonts) {
    if (cfg.clockFontIndex >= kBuiltInClockFontCount) {
        const int idx = cfg.clockFontIndex - kBuiltInClockFontCount;
        if (idx >= 0 && idx < static_cast<int>(customFonts.size())) {
            cfg.customClockFont = customFonts[static_cast<size_t>(idx)];
        } else {
            cfg.clockFontIndex = 0;
            cfg.customClockFont.clear();
        }
    } else {
        cfg.customClockFont.clear();
    }
}

void applyPresetToDraftTimer(ShortTimerState& timer, int presetIdx) {
    timer.presetIdx = ((presetIdx % kTimerPresetCount) + kTimerPresetCount) % kTimerPresetCount;
    const int sec = getTimerPresetSeconds(timer.presetIdx);
    timer.draftHours = sec / 3600;
    timer.draftMinutes = (sec % 3600) / 60;
    timer.draftSeconds = sec % 60;
}

void startOrToggleTimer(ShortTimerState& timer, AppConfig& cfg, uint32_t nowMs) {
    if (!timer.active || timer.finished) {
        const int totalSec = std::max(1, timer.draftHours * 3600 + timer.draftMinutes * 60 + timer.draftSeconds);
        timer.totalMs = static_cast<int64_t>(totalSec) * 1000LL;
        timer.remainingMs = timer.totalMs;
        timer.active = true;
        timer.running = true;
        timer.finished = false;
        timer.dockFrontCard = 1;
        timer.lastTickMs = nowMs;
        cfg.timerPresetSec = totalSec;
        saveConfig(cfg);
    } else {
        timer.running = !timer.running;
        timer.lastTickMs = nowMs;
    }
}

void adjustCategoryItem(AppConfig& draft, int cat, int item, int dir, const std::vector<std::string>& customFonts) {
    if (cat == 0) {
        switch (item) {
            case 0:
                draft.themeIndex = (draft.themeIndex + dir + kThemeCount) % kThemeCount;
                break;
            case 1: {
                const int n = totalClockFontCount(customFonts);
                draft.clockFontIndex = (draft.clockFontIndex + dir + n) % n;
                syncCustomFonts(draft, customFonts);
                break;
            }
            case 2:
                draft.dateFormat = (draft.dateFormat + dir + kDateFormatCount) % kDateFormatCount;
                break;
            case 3:
                draft.use24Hour = !draft.use24Hour;
                break;
            case 4:
                draft.showSeconds = !draft.showSeconds;
                break;
            default:
                break;
        }
    } else if (cat == 1) {
        if (item == 0) {
            draft.keepAwake = !draft.keepAwake;
        } else if (item == 1) {
            draft.burnInMode = (draft.burnInMode + dir + kBurnInModeCount) % kBurnInModeCount;
        }
    } else if (cat == 2) {
        switch (item) {
            case 0:
                draft.countdownEnabled = !draft.countdownEnabled;
                break;
            case 1: {
                const int n = getPresetTitleCount();
                const int cur = findPresetIndex(draft.targetTitle, draft.language);
                const int next = (cur < 0) ? 0 : (cur + dir + n) % n;
                draft.targetTitle = getPresetTitle(next, draft.language);
                break;
            }
            case 2:
                draft.targetDate.year = std::clamp(draft.targetDate.year + dir, 2024, 2099);
                draft.targetDate.day = std::min(draft.targetDate.day, daysInMonth(draft.targetDate.year, draft.targetDate.month));
                break;
            case 3:
                draft.targetDate.month = ((draft.targetDate.month - 1 + dir + 12) % 12) + 1;
                draft.targetDate.day = std::min(draft.targetDate.day, daysInMonth(draft.targetDate.year, draft.targetDate.month));
                break;
            case 4: {
                const int maxD = daysInMonth(draft.targetDate.year, draft.targetDate.month);
                draft.targetDate.day = ((draft.targetDate.day - 1 + dir + maxD) % maxD) + 1;
                break;
            }
            case 5: {
                int mins = draft.targetDate.hour * 60 + draft.targetDate.minute + dir * 30;
                mins = (mins % 1440 + 1440) % 1440;
                draft.targetDate.hour = mins / 60;
                draft.targetDate.minute = mins % 60;
                break;
            }
            default:
                break;
        }
    } else if (cat == 3 && item == 0) {
        const int oldLang = draft.language;
        draft.language = (draft.language + dir + kLanguageCount) % kLanguageCount;
        const int presetIdx = findPresetIndex(draft.targetTitle, oldLang);
        if (presetIdx >= 0) {
            draft.targetTitle = getPresetTitle(presetIdx, draft.language);
        }
    }
}

void showToast(UiRenderState& state, const std::string& msg) {
    const uint32_t now = SDL_GetTicks();
    if (state.toastText.empty() || now >= state.toastExpireTick) {
        state.toastStartTick = now;
    }
    state.toastText = msg;
    state.toastExpireTick = now + kToastDurationMs;
}

void cancelShortTimer(UiRenderState& state, const UiStrings& str) {
    state.timer.active = false;
    state.timer.running = false;
    state.timer.finished = false;
    state.timer.remainingMs = 0;
    showToast(state, str.toastTimerStopped);
}

void commitSettings(AppConfig& cfg, UiRenderState& state, SwitchPlatform& platform) {
    const bool prevKeepAwake = cfg.keepAwake;
    cfg = state.draftConfig;
    if (cfg.keepAwake != prevKeepAwake) {
        platform.setKeepAwake(cfg.keepAwake);
    }
    saveConfig(cfg);
    state.settingsOpen = false;
    showToast(state, getStrings(cfg.language).toastSaved);
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    SDL_SetMainReady();

    AppConfig cfg = loadConfig();

    SwitchPlatform platform;
    platform.init(cfg.keepAwake);

    std::vector<std::string> customFonts = scanCustomFonts();
    if (!cfg.customClockFont.empty()) {
        auto it = std::find(customFonts.begin(), customFonts.end(), cfg.customClockFont);
        if (it != customFonts.end()) {
            cfg.clockFontIndex = kBuiltInClockFontCount + static_cast<int>(it - customFonts.begin());
        } else {
            cfg.clockFontIndex = std::clamp(cfg.clockFontIndex, 0, kBuiltInClockFontCount - 1);
            cfg.customClockFont.clear();
        }
    } else {
        cfg.clockFontIndex = std::clamp(cfg.clockFontIndex, 0, totalClockFontCount(customFonts) - 1);
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            platform.shutdown();
            return 1;
        }
    }

    if (TTF_Init() != 0) {
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    SoundEngine audio;
    audio.init();

    SDL_Window* window = SDL_CreateWindow(
        "SwitchFlipClock",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        1280,
        720,
        SDL_WINDOW_FULLSCREEN_DESKTOP
    );
    if (!window) {
        audio.shutdown();
        TTF_Quit();
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    SDL_Renderer* sdlRenderer = SDL_CreateRenderer(
        window,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!sdlRenderer) {
        sdlRenderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!sdlRenderer) {
        SDL_DestroyWindow(window);
        audio.shutdown();
        TTF_Quit();
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    SDL_RenderSetLogicalSize(sdlRenderer, 1280, 720);

    PlFontData sharedFont = {};
    if (!platform.getSharedFontData(sharedFont)) {
        SDL_DestroyRenderer(sdlRenderer);
        SDL_DestroyWindow(window);
        audio.shutdown();
        TTF_Quit();
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    UiRenderer ui;
    if (!ui.init(sdlRenderer, sharedFont.address, static_cast<int>(sharedFont.size),
                 cfg.clockFontIndex, customFonts)) {
        SDL_DestroyRenderer(sdlRenderer);
        SDL_DestroyWindow(window);
        audio.shutdown();
        TTF_Quit();
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    UiRenderState state;
    state.customFonts = std::move(customFonts);
    state.power = platform.getPowerStatus();
    state.isHandheld = platform.isHandheld();
    state.isOled = platform.isOledModel();
    state.brightness = platform.getBrightness();

    state.timer.draftHours = cfg.timerPresetSec / 3600;
    state.timer.draftMinutes = (cfg.timerPresetSec % 3600) / 60;
    state.timer.draftSeconds = cfg.timerPresetSec % 60;
    for (int p = 0; p < kTimerPresetCount; ++p) {
        if (getTimerPresetSeconds(p) == cfg.timerPresetSec) {
            state.timer.presetIdx = p;
            break;
        }
    }

    uint32_t lastPowerTick = SDL_GetTicks();
    uint32_t lastShiftTick = SDL_GetTicks();
    uint32_t lastDialCycleTick = SDL_GetTicks();
    uint32_t lastActivityTick = SDL_GetTicks();
    int shiftPhase = 0;

    static const int kStdShiftX[8] = {0, 5, 8, 5, 0, -5, -8, -5};
    static const int kStdShiftY[8] = {-4, -3, 0, 3, 4, 3, 0, -3};

    static const int kStrictShiftX[12] = {0, 10, 16, 18, 14, 6, -6, -14, -18, -16, -10, -4};
    static const int kStrictShiftY[12] = {-10, -14, -8, 2, 10, 14, 12, 6, 0, -8, -14, -6};

    int brightHoldDir = 0;
    uint32_t brightHoldStartMs = 0;
    uint32_t lastBrightRepeatMs = 0;

    uint64_t navHoldBtn = 0;
    uint32_t navHoldStartMs = 0;
    uint32_t lastNavRepeatMs = 0;

    bool running = true;
    while (appletMainLoop() && running) {
        SDL_Event evt;
        while (SDL_PollEvent(&evt)) {
            if (evt.type == SDL_QUIT) {
                running = false;
            }
        }

        const uint32_t nowTick = SDL_GetTicks();
        const InputState input = platform.pollInput();

        if (input.down != 0 || input.tapped || input.swiped) {
            lastActivityTick = nowTick;
        }

        if (input.down & HidNpadButton_Plus) {
            running = false;
            break;
        }

        const UiStrings& str = getStrings(cfg.language);

        // Update active Short-Term Timer countdown
        if (state.timer.active && state.timer.running && !state.timer.finished) {
            const uint32_t elapsed = nowTick - state.timer.lastTickMs;
            state.timer.lastTickMs = nowTick;
            state.timer.remainingMs -= static_cast<int64_t>(elapsed);
            if (state.timer.remainingMs <= 0) {
                state.timer.remainingMs = 0;
                state.timer.running = false;
                state.timer.finished = true;
                state.timer.dockFrontCard = 1;
                lastActivityTick = nowTick;
                audio.playAlert(cfg.timerSound);
                showToast(state, str.timerFinishedToast);
            }
        }

        if (state.settingsOpen) {
            const uint64_t upBtn = HidNpadButton_Up | HidNpadButton_StickLUp;
            const uint64_t downBtn = HidNpadButton_Down | HidNpadButton_StickLDown;
            const uint64_t leftBtn = HidNpadButton_Left | HidNpadButton_StickLLeft;
            const uint64_t rightBtn = HidNpadButton_Right | HidNpadButton_StickLRight;

            auto handleNavAction = [&](uint64_t btn) {
                if (state.settingsDepth == 0) {
                    if (btn == upBtn) {
                        state.settingsCategory = (state.settingsCategory + kSettingsCategoryCount - 1) % kSettingsCategoryCount;
                        state.settingsItem = 0;
                    } else if (btn == downBtn) {
                        state.settingsCategory = (state.settingsCategory + 1) % kSettingsCategoryCount;
                        state.settingsItem = 0;
                    } else if (btn == rightBtn) {
                        state.settingsDepth = 1;
                        state.settingsItem = 0;
                    }
                } else {
                    const int cnt = getCategoryItemCount(state.settingsCategory);
                    if (btn == upBtn) {
                        state.settingsItem = (state.settingsItem + cnt - 1) % cnt;
                    } else if (btn == downBtn) {
                        state.settingsItem = (state.settingsItem + 1) % cnt;
                    } else if (btn == leftBtn) {
                        adjustCategoryItem(state.draftConfig, state.settingsCategory, state.settingsItem, -1, state.customFonts);
                    } else if (btn == rightBtn) {
                        adjustCategoryItem(state.draftConfig, state.settingsCategory, state.settingsItem, 1, state.customFonts);
                    }
                }
            };

            uint64_t activeNav = 0;
            if (input.held & upBtn) activeNav = upBtn;
            else if (input.held & downBtn) activeNav = downBtn;
            else if (input.held & leftBtn) activeNav = leftBtn;
            else if (input.held & rightBtn) activeNav = rightBtn;

            if (activeNav != 0) {
                if (navHoldBtn != activeNav) {
                    navHoldBtn = activeNav;
                    navHoldStartMs = nowTick;
                    lastNavRepeatMs = nowTick;
                    handleNavAction(activeNav);
                } else if (nowTick - navHoldStartMs >= 350 && nowTick - lastNavRepeatMs >= kNavRepeatMs) {
                    lastNavRepeatMs = nowTick;
                    handleNavAction(activeNav);
                }
            } else {
                navHoldBtn = 0;
            }

            if (input.down & HidNpadButton_A) {
                if (state.settingsDepth == 0) {
                    state.settingsDepth = 1;
                    state.settingsItem = 0;
                } else if (state.settingsCategory == 2 && state.settingsItem == 1) {
                    std::string entered;
                    const UiStrings& draftStr = getStrings(state.draftConfig.language);
                    if (platform.showTextInput(draftStr.swkbdHeader, state.draftConfig.targetTitle, entered)) {
                        state.draftConfig.targetTitle = entered;
                    }
                } else {
                    commitSettings(cfg, state, platform);
                }
            } else if (input.down & HidNpadButton_B) {
                if (state.settingsDepth == 1) {
                    state.settingsDepth = 0;
                } else {
                    commitSettings(cfg, state, platform);
                }
            } else if (input.tapped) {
                const int modalW = 860, modalH = 540;
                const int modalX = (1280 - modalW) / 2;
                const int modalY = (720 - modalH) / 2;
                const int sidebarW = 220;

                if (input.tapX < modalX || input.tapX > modalX + modalW || input.tapY < modalY || input.tapY > modalY + modalH) {
                    commitSettings(cfg, state, platform);
                } else if (input.tapX < modalX + sidebarW) {
                    const int catStartY = modalY + 84;
                    const int catRowH = 54;
                    if (input.tapY >= catStartY && input.tapY < catStartY + kSettingsCategoryCount * catRowH) {
                        state.settingsCategory = (input.tapY - catStartY) / catRowH;
                        state.settingsItem = 0;
                        state.settingsDepth = 0;
                    }
                } else {
                    const int rightX = modalX + sidebarW + 28;
                    const int rightW = modalW - sidebarW - 56;
                    const int itemStartY = (state.settingsCategory == 1) ? (modalY + 194) : (modalY + 84);
                    const int itemRowH = 48;
                    const int cnt = getCategoryItemCount(state.settingsCategory);

                    if (input.tapY >= itemStartY && input.tapY < itemStartY + cnt * itemRowH) {
                        const int row = (input.tapY - itemStartY) / itemRowH;
                        if (state.settingsDepth == 1 && row == state.settingsItem) {
                            adjustCategoryItem(state.draftConfig, state.settingsCategory, row,
                                               (input.tapX < rightX + rightW / 2) ? -1 : 1, state.customFonts);
                        } else {
                            state.settingsDepth = 1;
                            state.settingsItem = row;
                        }
                    }
                }
            }
        } else if (state.timerOpen) {
            const uint64_t upBtn = HidNpadButton_Up | HidNpadButton_StickLUp;
            const uint64_t downBtn = HidNpadButton_Down | HidNpadButton_StickLDown;
            const uint64_t leftBtn = HidNpadButton_Left | HidNpadButton_StickLLeft;
            const uint64_t rightBtn = HidNpadButton_Right | HidNpadButton_StickLRight;

            auto handleTimerNav = [&](uint64_t btn) {
                if (btn == upBtn) {
                    state.timerCursor = (state.timerCursor + 2) % 3;
                } else if (btn == downBtn) {
                    state.timerCursor = (state.timerCursor + 1) % 3;
                } else if (btn == leftBtn || btn == rightBtn) {
                    const int dir = (btn == rightBtn) ? 1 : -1;
                    switch (state.timerCursor) {
                        case 0:
                            if (state.timer.timerUnit == 0) {
                                state.timer.draftHours = (state.timer.draftHours + dir + 24) % 24;
                            } else if (state.timer.timerUnit == 1) {
                                state.timer.draftMinutes = (state.timer.draftMinutes + dir + 60) % 60;
                            } else {
                                state.timer.draftSeconds = (state.timer.draftSeconds + dir + 60) % 60;
                            }
                            break;
                        case 1:
                            applyPresetToDraftTimer(state.timer, state.timer.presetIdx + dir);
                            break;
                        case 2:
                            cfg.timerSound = (cfg.timerSound + dir + kTimerSoundCount) % kTimerSoundCount;
                            saveConfig(cfg);
                            audio.playAlert(cfg.timerSound);
                            break;
                        default:
                            break;
                    }
                }
            };

            uint64_t activeNav = 0;
            if (input.held & upBtn) activeNav = upBtn;
            else if (input.held & downBtn) activeNav = downBtn;
            else if (input.held & leftBtn) activeNav = leftBtn;
            else if (input.held & rightBtn) activeNav = rightBtn;

            if (activeNav != 0) {
                if (navHoldBtn != activeNav) {
                    navHoldBtn = activeNav;
                    navHoldStartMs = nowTick;
                    lastNavRepeatMs = nowTick;
                    handleTimerNav(activeNav);
                } else if (nowTick - navHoldStartMs >= 320 && nowTick - lastNavRepeatMs >= kNavRepeatMs) {
                    lastNavRepeatMs = nowTick;
                    handleTimerNav(activeNav);
                }
            } else {
                navHoldBtn = 0;
            }

            if (input.down & HidNpadButton_L) {
                state.timerCursor = 0;
                state.timer.timerUnit = (state.timer.timerUnit + 2) % 3;
            } else if (input.down & HidNpadButton_R) {
                state.timerCursor = 0;
                state.timer.timerUnit = (state.timer.timerUnit + 1) % 3;
            } else if (input.down & HidNpadButton_A) {
                startOrToggleTimer(state.timer, cfg, nowTick);
                state.timerOpen = false;
            } else if (input.down & HidNpadButton_X) {
                audio.playAlert(cfg.timerSound);
            } else if (input.down & HidNpadButton_Y) {
                state.timer.running = false;
                state.timer.finished = false;
                applyPresetToDraftTimer(state.timer, state.timer.presetIdx);
            } else if (input.down & HidNpadButton_Minus) {
                if (state.timer.active) {
                    cancelShortTimer(state, str);
                }
                state.timerOpen = false;
            } else if (input.down & (HidNpadButton_B | HidNpadButton_ZR)) {
                state.timerOpen = false;
            } else if (input.tapped) {
                const int modalW = 760, modalH = 468;
                const int modalX = (1280 - modalW) / 2;
                const int modalY = (720 - modalH) / 2;
                const int innerX = modalX + 36, innerW = modalW - 72;
                const int heroY = modalY + 76, heroH = 136;
                const int presetY = modalY + 234, presetH = 56;
                const int soundY = modalY + 312, soundH = 54;

                if (input.tapX < modalX || input.tapX > modalX + modalW || input.tapY < modalY || input.tapY > modalY + modalH) {
                    state.timerOpen = false;
                } else if (input.tapY >= heroY && input.tapY <= heroY + heroH && input.tapX >= innerX && input.tapX <= innerX + innerW) {
                    state.timerCursor = 0;
                    const int centerX = modalX + modalW / 2;
                    const int segCenters[3] = {centerX - 208, centerX - 10, centerX + 188};
                    for (int s = 0; s < 3; ++s) {
                        if (std::abs(input.tapX - segCenters[s]) <= 80) {
                            if (state.timer.timerUnit == s) {
                                handleTimerNav(rightBtn);
                            } else {
                                state.timer.timerUnit = s;
                            }
                            break;
                        }
                    }
                } else if (input.tapY >= presetY && input.tapY <= presetY + presetH && input.tapX >= innerX && input.tapX <= innerX + innerW) {
                    state.timerCursor = 1;
                    const int gap = 10;
                    const int pillW = (innerW - gap * (kTimerPresetCount - 1)) / kTimerPresetCount;
                    for (int p = 0; p < kTimerPresetCount; ++p) {
                        const int px = innerX + p * (pillW + gap);
                        if (input.tapX >= px && input.tapX <= px + pillW) {
                            applyPresetToDraftTimer(state.timer, p);
                            break;
                        }
                    }
                } else if (input.tapY >= soundY && input.tapY <= soundY + soundH && input.tapX >= innerX && input.tapX <= innerX + innerW) {
                    state.timerCursor = 2;
                    if (input.tapX >= innerX + innerW - 140) {
                        audio.playAlert(cfg.timerSound);
                    } else {
                        const int dir = (input.tapX < innerX + innerW / 2) ? -1 : 1;
                        handleTimerNav(dir > 0 ? rightBtn : leftBtn);
                    }
                }
            }
        } else {
            // Main Screen Controls
            const bool longTermActive = cfg.countdownEnabled && !state.countdown.expired;

            if (input.down & HidNpadButton_A) {
                state.settingsOpen = true;
                state.settingsCategory = 0;
                state.settingsDepth = 0;
                state.settingsItem = 0;
                state.draftConfig = cfg;
                brightHoldDir = 0;
            } else if (input.down & HidNpadButton_ZR) {
                state.timerOpen = true;
                state.timerCursor = 0;
                brightHoldDir = 0;
            } else if (input.down & HidNpadButton_ZL) {
                if (state.timer.active && longTermActive) {
                    state.timer.dockFrontCard = 1 - state.timer.dockFrontCard;
                }
            } else if (input.down & HidNpadButton_Minus) {
                if (state.timer.active) {
                    cancelShortTimer(state, str);
                }
            } else if (input.down & HidNpadButton_X) {
                cfg.themeIndex = (cfg.themeIndex + 1) % kThemeCount;
                saveConfig(cfg);
                showToast(state, std::string(str.toastThemePrefix) + str.themeNames[cfg.themeIndex]);
            } else if (input.down & HidNpadButton_B) {
                const int n = totalClockFontCount(state.customFonts);
                cfg.clockFontIndex = (cfg.clockFontIndex + 1) % n;
                syncCustomFonts(cfg, state.customFonts);
                ui.loadClockFont(cfg.clockFontIndex, state.customFonts);
                saveConfig(cfg);
                showToast(state, std::string(str.toastFontPrefix) + getClockFontDisplayName(cfg.clockFontIndex, cfg.language, state.customFonts));
            } else if (input.down & HidNpadButton_Y) {
                cfg.minimalHud = !cfg.minimalHud;
                saveConfig(cfg);
            } else if (input.swiped) {
                if (state.timer.active && longTermActive) {
                    state.timer.dockFrontCard = 1 - state.timer.dockFrontCard;
                }
            } else if (input.tapped) {
                const SDL_Rect dockR = ui.getCurrentDockRect();
                const bool inPeekStrip = (dockR.h > 0 && state.timer.active && longTermActive &&
                                          input.tapX >= dockR.x && input.tapX <= dockR.x + dockR.w &&
                                          input.tapY >= dockR.y - 26 && input.tapY < dockR.y);
                const bool inFrontDock = (dockR.h > 0 && (state.timer.active || longTermActive) &&
                                          input.tapX >= dockR.x && input.tapX <= dockR.x + dockR.w &&
                                          input.tapY >= dockR.y && input.tapY <= dockR.y + dockR.h);

                if (cfg.burnInMode != 2 && input.tapY < 80 && input.tapX > 900) {
                    platform.adjustBrightness(0.10f);
                    state.brightness = platform.getBrightness();
                    if (platform.isHandheld()) {
                        state.briHudExpireTick = nowTick + 1800;
                    }
                } else if (inPeekStrip) {
                    state.timer.dockFrontCard = 1 - state.timer.dockFrontCard;
                } else if (inFrontDock) {
                    const bool shortFront = state.timer.active && (!longTermActive || state.timer.dockFrontCard != 0);
                    if (shortFront) {
                        state.timerOpen = true;
                        state.timerCursor = 0;
                    } else {
                        state.settingsOpen = true;
                        state.settingsCategory = 2;
                        state.settingsDepth = 1;
                        state.settingsItem = 0;
                        state.draftConfig = cfg;
                    }
                } else {
                    cfg.minimalHud = !cfg.minimalHud;
                    saveConfig(cfg);
                }
            }

            // L / R single-step + continuous hold-to-repeat brightness
            const bool dimHeld = (input.held & HidNpadButton_L) != 0;
            const bool brightHeld = (input.held & HidNpadButton_R) != 0;
            const int desiredDir = (brightHeld && !dimHeld) ? 1 : ((dimHeld && !brightHeld) ? -1 : 0);

            if (desiredDir != 0) {
                lastActivityTick = nowTick;
                if (brightHoldDir != desiredDir) {
                    brightHoldDir = desiredDir;
                    brightHoldStartMs = nowTick;
                    lastBrightRepeatMs = nowTick;
                    platform.adjustBrightness(0.05f * static_cast<float>(desiredDir));
                    state.brightness = platform.getBrightness();
                    if (platform.isHandheld()) {
                        state.briHudExpireTick = nowTick + 1800;
                    }
                } else if (nowTick - brightHoldStartMs >= kHoldInitialDelayMs &&
                           nowTick - lastBrightRepeatMs >= kBrightRepeatMs) {
                    lastBrightRepeatMs = nowTick;
                    platform.adjustBrightness(0.02f * static_cast<float>(desiredDir));
                    state.brightness = platform.getBrightness();
                    if (platform.isHandheld()) {
                        state.briHudExpireTick = nowTick + 1800;
                    }
                }
            } else {
                brightHoldDir = 0;
            }
        }

        if (nowTick - lastPowerTick >= kPowerRefreshMs) {
            state.power = platform.getPowerStatus();
            state.isHandheld = platform.isHandheld();
            state.brightness = platform.getBrightness();
            lastPowerTick = nowTick;
        }

        const int activeBurnInMode = state.settingsOpen ? state.draftConfig.burnInMode : cfg.burnInMode;
        const uint32_t shiftPeriod = (activeBurnInMode == 2) ? kShiftStrictMs : kShiftStandardMs;
        if (activeBurnInMode == 0) {
            state.offsetX = 0;
            state.offsetY = 0;
            state.strictLayoutPhase = 0;
        } else {
            if (nowTick - lastShiftTick >= shiftPeriod) {
                lastShiftTick = nowTick;
                if (activeBurnInMode == 2) {
                    shiftPhase = (shiftPhase + 1) % 12;
                    state.offsetX = kStrictShiftX[shiftPhase];
                    state.offsetY = kStrictShiftY[shiftPhase];
                } else {
                    shiftPhase = (shiftPhase + 1) % 8;
                    state.offsetX = kStdShiftX[shiftPhase];
                    state.offsetY = kStdShiftY[shiftPhase];
                }
            }
            if (activeBurnInMode == 2 && (nowTick - lastDialCycleTick >= kStrictDialCycleMs)) {
                lastDialCycleTick = nowTick;
                state.strictLayoutPhase = (state.strictLayoutPhase + 1) % 2;
            } else if (activeBurnInMode != 2) {
                state.strictLayoutPhase = 0;
            }
        }

        if (activeBurnInMode == 2 && !state.settingsOpen && !state.timerOpen) {
            const uint32_t idleMs = nowTick - lastActivityTick;
            state.strictIdleHideHud = (idleMs >= kStrictHideHudMs);

            float targetDim = 0.0f;
            if (idleMs > kStrictDimDelayMs) {
                const float ramp = std::min(1.0f, static_cast<float>(idleMs - kStrictDimDelayMs) / 8000.0f);
                targetDim = 0.45f * ramp;
            }
            const uint32_t breathCycle = idleMs % 900000U;
            if (idleMs >= 900000U && breathCycle < 1600U) {
                const float wave = std::sin((static_cast<float>(breathCycle) / 1600.0f) * 3.14159265f);
                targetDim = std::max(targetDim, 0.72f * wave);
            }
            state.strictIdleDim += (targetDim - state.strictIdleDim) * 0.12f;
        } else {
            state.strictIdleHideHud = false;
            state.strictIdleDim += (0.0f - state.strictIdleDim) * 0.25f;
        }

        platform.getLocalTime(state.now, state.weekday);
        const AppConfig& activeCfg = state.settingsOpen ? state.draftConfig : cfg;
        state.countdown = computeCountdown(state.now, activeCfg.targetDate);

        ui.render(activeCfg, state);

        const bool fastFrame = (brightHoldDir != 0) || (navHoldBtn != 0) || ui.isAnimating(state) || state.timer.running;
        SDL_Delay(fastFrame ? 16 : 33);
    }

    // Strict teardown order: close UI & audio before TTF_Quit/SDL_Quit & plExit()!
    ui.shutdown();
    audio.shutdown();
    SDL_DestroyRenderer(sdlRenderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    platform.shutdown();

    return 0;
}
