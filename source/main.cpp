#include "config.hpp"
#include "countdown.hpp"
#include "platform_switch.hpp"
#include "renderer.hpp"
#include "theme.hpp"

#include <SDL.h>
#include <SDL_ttf.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kPowerRefreshMs = 5000;
constexpr uint32_t kPixelShiftIntervalMs = 60000;
constexpr uint32_t kToastDurationMs = 2000;

int findPresetIndex(const std::string& title) {
    const int n = getPresetTitleCount();
    for (int i = 0; i < n; ++i) {
        if (title == getPresetTitle(i)) {
            return i;
        }
    }
    return -1;
}

int totalFontCount(const std::vector<std::string>& customFonts) {
    return kBuiltInFontCount + static_cast<int>(customFonts.size());
}

void syncCustomFontField(AppConfig& cfg, const std::vector<std::string>& customFonts) {
    if (cfg.fontIndex >= kBuiltInFontCount) {
        const int customIdx = cfg.fontIndex - kBuiltInFontCount;
        if (customIdx >= 0 && customIdx < static_cast<int>(customFonts.size())) {
            cfg.customFontFile = customFonts[static_cast<size_t>(customIdx)];
            return;
        }
        cfg.fontIndex = 0;
    }
    cfg.customFontFile.clear();
}

void adjustSettingItem(AppConfig& draft, int selected, int dir, const std::vector<std::string>& customFonts) {
    switch (selected) {
        case 0:
            draft.countdownEnabled = !draft.countdownEnabled;
            break;
        case 1: {
            const int n = getPresetTitleCount();
            const int cur = findPresetIndex(draft.targetTitle);
            const int next = (cur < 0) ? 0 : (cur + dir + n) % n;
            draft.targetTitle = getPresetTitle(next);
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
        case 6: {
            const int n = totalFontCount(customFonts);
            draft.fontIndex = (draft.fontIndex + dir + n) % n;
            syncCustomFontField(draft, customFonts);
            break;
        }
        case 7:
            draft.themeIndex = (draft.themeIndex + dir + kThemeCount) % kThemeCount;
            break;
        case 8:
            draft.use24Hour = !draft.use24Hour;
            break;
        case 9:
            draft.showSeconds = !draft.showSeconds;
            break;
        case 10:
            draft.oledPixelShift = !draft.oledPixelShift;
            break;
        default:
            break;
    }
}

void showToast(UiRenderState& state, const std::string& msg) {
    state.toastText = msg;
    state.toastExpireTick = SDL_GetTicks() + kToastDurationMs;
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    SDL_SetMainReady();

    SwitchPlatform platform;
    platform.init();

    AppConfig cfg = loadConfig();
    std::vector<std::string> customFonts = scanCustomFonts();
    if (!cfg.customFontFile.empty()) {
        auto it = std::find(customFonts.begin(), customFonts.end(), cfg.customFontFile);
        if (it != customFonts.end()) {
            cfg.fontIndex = kBuiltInFontCount + static_cast<int>(it - customFonts.begin());
        } else {
            cfg.fontIndex = std::clamp(cfg.fontIndex, 0, kBuiltInFontCount - 1);
            cfg.customFontFile.clear();
        }
    } else {
        cfg.fontIndex = std::clamp(cfg.fontIndex, 0, totalFontCount(customFonts) - 1);
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        platform.shutdown();
        return 1;
    }

    if (TTF_Init() != 0) {
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "SwitchFlipClock",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        1280,
        720,
        SDL_WINDOW_FULLSCREEN_DESKTOP
    );
    if (!window) {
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
        TTF_Quit();
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    UiRenderer ui;
    if (!ui.init(sdlRenderer, sharedFont.address, static_cast<int>(sharedFont.size), cfg.fontIndex, customFonts)) {
        SDL_DestroyRenderer(sdlRenderer);
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        platform.shutdown();
        return 1;
    }

    UiRenderState state;
    state.customFonts = std::move(customFonts);
    state.power = platform.getPowerStatus();
    state.isHandheld = platform.isHandheld();
    state.brightness = platform.getBrightness();

    uint32_t lastPowerTick = SDL_GetTicks();
    uint32_t lastShiftTick = SDL_GetTicks();
    int shiftPhase = 0;

    static const int kShiftX[8] = {0, 5, 8, 5, 0, -5, -8, -5};
    static const int kShiftY[8] = {-4, -3, 0, 3, 4, 3, 0, -3};

    bool running = true;
    while (appletMainLoop() && running) {
        SDL_Event evt;
        while (SDL_PollEvent(&evt)) {
            if (evt.type == SDL_QUIT) {
                running = false;
            }
        }

        const InputState input = platform.pollInput();
        if (input.down & HidNpadButton_Plus) {
            running = false;
            break;
        }

        if (!state.settingsOpen) {
            if (input.down & HidNpadButton_A) {
                state.settingsOpen = true;
                state.selectedSetting = 0;
                state.draftConfig = cfg;
            } else if (input.down & HidNpadButton_X) {
                cfg.themeIndex = (cfg.themeIndex + 1) % kThemeCount;
                saveConfig(cfg);
                showToast(state, std::string("主题：") + getTheme(cfg.themeIndex).name);
            } else if (input.down & HidNpadButton_B) {
                const int n = totalFontCount(state.customFonts);
                cfg.fontIndex = (cfg.fontIndex + 1) % n;
                syncCustomFontField(cfg, state.customFonts);
                ui.loadClockFont(cfg.fontIndex, state.customFonts);
                saveConfig(cfg);
                showToast(state, std::string("字体：") + getFontDisplayName(cfg.fontIndex, state.customFonts));
            } else if (input.down & HidNpadButton_Y) {
                cfg.minimalHud = !cfg.minimalHud;
                saveConfig(cfg);
                showToast(state, cfg.minimalHud ? "已开启纯净模式" : "已显示操作提示");
            } else if (input.down & (HidNpadButton_L | HidNpadButton_ZL)) {
                platform.adjustBrightness(-0.05f);
                state.brightness = platform.getBrightness();
                if (platform.isHandheld()) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "亮度 %d%%", static_cast<int>(state.brightness * 100.0f + 0.5f));
                    showToast(state, buf);
                }
            } else if (input.down & (HidNpadButton_R | HidNpadButton_ZR)) {
                platform.adjustBrightness(0.05f);
                state.brightness = platform.getBrightness();
                if (platform.isHandheld()) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "亮度 %d%%", static_cast<int>(state.brightness * 100.0f + 0.5f));
                    showToast(state, buf);
                }
            } else if (input.tapped) {
                if (input.tapY < 80 && input.tapX > 900) {
                    platform.adjustBrightness(0.10f);
                    state.brightness = platform.getBrightness();
                } else if (input.tapY >= 476 && input.tapY <= 620 && input.tapX >= 64 && input.tapX <= 1216) {
                    state.settingsOpen = true;
                    state.selectedSetting = 0;
                    state.draftConfig = cfg;
                } else {
                    cfg.minimalHud = !cfg.minimalHud;
                    saveConfig(cfg);
                }
            }
        } else {
            const uint64_t upBtn = HidNpadButton_Up | HidNpadButton_StickLUp;
            const uint64_t downBtn = HidNpadButton_Down | HidNpadButton_StickLDown;
            const uint64_t leftBtn = HidNpadButton_Left | HidNpadButton_StickLLeft;
            const uint64_t rightBtn = HidNpadButton_Right | HidNpadButton_StickLRight;

            if (input.down & upBtn) {
                state.selectedSetting = (state.selectedSetting + kSettingsRowCount - 1) % kSettingsRowCount;
            } else if (input.down & downBtn) {
                state.selectedSetting = (state.selectedSetting + 1) % kSettingsRowCount;
            } else if (input.down & leftBtn) {
                adjustSettingItem(state.draftConfig, state.selectedSetting, -1, state.customFonts);
            } else if (input.down & rightBtn) {
                adjustSettingItem(state.draftConfig, state.selectedSetting, 1, state.customFonts);
            } else if (input.down & HidNpadButton_A) {
                if (state.selectedSetting == 1) {
                    std::string entered;
                    if (platform.showTextInput("输入倒计时目标名称", state.draftConfig.targetTitle, entered)) {
                        state.draftConfig.targetTitle = entered;
                    }
                } else {
                    cfg = state.draftConfig;
                    saveConfig(cfg);
                    state.settingsOpen = false;
                    showToast(state, "设置已保存");
                }
            } else if (input.down & HidNpadButton_B) {
                ui.loadClockFont(cfg.fontIndex, state.customFonts);
                state.settingsOpen = false;
            } else if (input.tapped) {
                const int modalX = (1280 - 780) / 2;
                const int modalY = (720 - 604) / 2;
                const int listStartY = modalY + 70;
                const int rowH = 44;
                if (input.tapX < modalX || input.tapX > modalX + 780 || input.tapY < modalY || input.tapY > modalY + 604) {
                    cfg = state.draftConfig;
                    saveConfig(cfg);
                    state.settingsOpen = false;
                    showToast(state, "设置已保存");
                } else if (input.tapY >= listStartY && input.tapY < listStartY + kSettingsRowCount * rowH) {
                    const int row = (input.tapY - listStartY) / rowH;
                    if (row == state.selectedSetting) {
                        adjustSettingItem(state.draftConfig, row, (input.tapX < modalX + 390) ? -1 : 1, state.customFonts);
                    } else {
                        state.selectedSetting = row;
                    }
                }
            }
        }

        const uint32_t nowTick = SDL_GetTicks();
        if (nowTick - lastPowerTick >= kPowerRefreshMs) {
            state.power = platform.getPowerStatus();
            state.isHandheld = platform.isHandheld();
            state.brightness = platform.getBrightness();
            lastPowerTick = nowTick;
        }

        if (nowTick - lastShiftTick >= kPixelShiftIntervalMs) {
            shiftPhase = (shiftPhase + 1) % 8;
            state.offsetX = kShiftX[shiftPhase];
            state.offsetY = kShiftY[shiftPhase];
            lastShiftTick = nowTick;
        }

        platform.getLocalTime(state.now, state.weekday);
        const AppConfig& activeCfg = state.settingsOpen ? state.draftConfig : cfg;
        state.countdown = computeCountdown(state.now, activeCfg.targetDate);

        ui.render(activeCfg, state);

        SDL_Delay((state.settingsOpen || ui.isAnimating()) ? 16 : 50);
    }

    // Strict teardown order: destroy fonts & SDL before plExit()!
    ui.shutdown();
    SDL_DestroyRenderer(sdlRenderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    platform.shutdown();

    return 0;
}
