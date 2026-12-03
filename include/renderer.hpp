#pragma once

#include "config.hpp"
#include "countdown.hpp"
#include "i18n.hpp"
#include "platform_switch.hpp"
#include "theme.hpp"

#include <SDL.h>
#include <SDL_ttf.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

inline int getCategoryItemCount(int cat) {
    switch (cat) {
        case 0: return 5; // Appearance: Theme, Clock Font, Date Format, Time Format, Show Seconds
        case 1: return 2; // Display: Keep Awake, Burn-In Guard
        case 2: return 6; // Countdown: Enabled, Title, Year, Month, Day, Time
        case 3: return 1; // General: Language
        default: return 1;
    }
}

inline constexpr int kTimerPresetCount = 6;
inline int getTimerPresetSeconds(int idx) {
    static const int kPresets[kTimerPresetCount] = {300, 600, 900, 1800, 3600, 7200};
    if (idx < 0 || idx >= kTimerPresetCount) return 900;
    return kPresets[idx];
}
inline const char* getTimerPresetLabel(int idx) {
    static const char* kLabels[kTimerPresetCount] = {"5m", "10m", "15m", "30m", "1h", "2h"};
    if (idx < 0 || idx >= kTimerPresetCount) return "15m";
    return kLabels[idx];
}

struct ShortTimerState {
    bool active = false;
    bool running = false;
    int64_t totalMs = 900000;
    int64_t remainingMs = 900000;
    uint32_t lastTickMs = 0;
    bool finished = false;

    int presetIdx = 2;
    int draftHours = 0;
    int draftMinutes = 15;
    int draftSeconds = 0;
    int dockFrontCard = 1; // 0 = Long-Term front, 1 = Short-Term front
    int timerUnit = 1;     // 0 = Hours, 1 = Minutes, 2 = Seconds
};

struct UiRenderState {
    DateTime now;
    uint32_t weekday = 0;
    CountdownResult countdown;
    PowerStatus power;
    bool isHandheld = true;
    bool isOled = false;
    float brightness = 0.5f;
    int offsetX = 0;
    int offsetY = 0;

    int strictLayoutPhase = 0; // 0 = Clock Top / Dock Bottom, 1 = Dock Top / Clock Bottom
    float strictIdleDim = 0.0f;
    bool strictIdleHideHud = false;

    std::vector<std::string> customFonts;

    bool settingsOpen = false;
    int settingsCategory = 0; // 0..3
    int settingsDepth = 0;    // 0 = category rail, 1 = items pane
    int settingsItem = 0;
    AppConfig draftConfig;

    bool timerOpen = false;
    int timerCursor = 0; // 0 = Hero Time (HH MM SS), 1 = 6 Presets Row, 2 = Full-Width Sound Bar
    ShortTimerState timer;

    std::string toastText;
    uint32_t toastStartTick = 0;
    uint32_t toastExpireTick = 0;
    uint32_t briHudExpireTick = 0;
};

struct DialLayout {
    SDL_Rect statusBar = {64, 34, 1152, 34};
    SDL_Rect clockArea = {64, 96, 1152, 334};
    SDL_Rect dockArea = {64, 472, 1152, 144};
    int cardW = 352;
    int cardH = 334;
    int gutter = 48;
    int hintsY = 654;
};

class UiRenderer {
public:
    UiRenderer() = default;
    ~UiRenderer();

    UiRenderer(const UiRenderer&) = delete;
    UiRenderer& operator=(const UiRenderer&) = delete;

    bool init(SDL_Renderer* sdlRenderer, const void* sharedFontMem, int sharedFontSize,
              int initialClockFont, const std::vector<std::string>& customFonts);
    void shutdown();

    bool loadClockFont(int fontIndex, const std::vector<std::string>& customFonts);
    bool isAnimating(const UiRenderState& state) const;
    SDL_Rect getCurrentDockRect() const { return curLayout_.dockArea; }

    void render(const AppConfig& cfg, const UiRenderState& state);

private:
    enum class UiFontSlot {
        TimerHero = 0,
        CountdownDays,
        CountdownDigits,
        DockTitle,
        Heading,
        Body,
        Small,
        Tiny,
        Count
    };

    enum class SwitchBtn {
        A = 0, B, X, Y, L, R, ZL, ZR, Plus, Minus, DpadUD, DpadLR
    };

    struct HintSpec {
        SwitchBtn btn = SwitchBtn::A;
        bool hasSecondBtn = false;
        SwitchBtn btn2 = SwitchBtn::R;
        const char* label = "";
    };

    struct CachedTexture {
        SDL_Texture* tex = nullptr;
        int w = 0;
        int h = 0;
    };

    struct FlipSlotState {
        std::string prev;
        std::string curr;
        uint32_t startMs = 0;
        bool animating = false;
    };

    SDL_Renderer* renderer_ = nullptr;
    const void* sharedFontMem_ = nullptr;
    int sharedFontSize_ = 0;

    TTF_Font* uiFonts_[static_cast<int>(UiFontSlot::Count)] = {};
    TTF_Font* clockDigitFont_ = nullptr;
    int loadedClockFont_ = -1;

    std::unordered_map<std::string, CachedTexture> textCache_;
    std::unordered_map<std::string, CachedTexture> cardCache_;
    std::unordered_map<std::string, CachedTexture> glassCache_;
    SDL_Texture* blurredBackTex_ = nullptr;
    std::string blurredBackKey_;

    FlipSlotState flipSlots_[3] = {};

    uint32_t lastRenderTick_ = 0;
    float modalAnim_ = 0.0f;
    float timerModalAnim_ = 0.0f;
    float catHighlightAnim_ = 0.0f;
    float itemHighlightAnim_ = 0.0f;
    float catSlideAnim_ = 1.0f;
    int lastCatForItemAnim_ = 0;

    float hudAnim_ = 1.0f;
    float briHudAnim_ = 0.0f;
    float briDisplayVal_ = 0.5f;
    float dockBlend_ = 1.0f;
    float shortDockAnim_ = 0.0f;
    ShortTimerState lastShortTimerSnapshot_;
    float timerCursorAnim_ = 0.0f;
    float timerPresetAnim_ = 2.0f;
    float timerUnitAnim_ = 1.0f;

    DialLayout prevLayout_;
    DialLayout targetLayout_;
    DialLayout curLayout_;
    uint32_t layoutAnimStartMs_ = 0;
    bool layoutAnimating_ = false;
    int lastLayoutKey_ = -1;

    float curOffsetX_ = 0.0f;
    float curOffsetY_ = 0.0f;

    bool initUiFonts();
    const CachedTexture* getOrCreateText(UiFontSlot slot, const std::string& text, SDL_Color color);
    SDL_Texture* getOrCreateGlassPanel(int w, int h, int radius, SDL_Color topCol, SDL_Color botCol,
                                       SDL_Color borderCol, uint8_t specAlpha);
    SDL_Texture* getOrCreateCardTexture(const std::string& value, int w, int h, int fontIndex,
                                        const Theme& theme, SDL_Color digitColor, const std::string& badge, bool softenDigits);
    SDL_Texture* getOrCreateBlurredBackCard(int w, int h, bool backIsShort, const AppConfig& cfg,
                                            const UiRenderState& state, const Theme& theme, const UiStrings& str, bool soften);
    void clearTextCache();
    void clearCardCache();
    void clearGlassCache();
    void clearBlurredBackCache();

    void updateFlipSlot(int idx, const std::string& newVal, uint32_t nowMs);

    int getFontAscent(UiFontSlot slot) const;
    int measureTextWidth(UiFontSlot slot, const std::string& text, SDL_Color color);
    void drawText(UiFontSlot slot, const std::string& text, int x, int y, SDL_Color color, int align = 0, uint8_t alphaMod = 255);
    void drawGlassPanel(int x, int y, int w, int h, int radius, SDL_Color topCol, SDL_Color botCol,
                        SDL_Color borderCol, uint8_t specAlpha, uint8_t alphaMod = 255);
    void drawFilledRoundedRect(int x, int y, int w, int h, int radius, SDL_Color color);
    void drawFilledPolygon(const SDL_Point* pts, int count, SDL_Color color);
    void drawBatteryIcon(int x, int y, uint32_t pct, bool charging, const Theme& theme, SDL_Color effectiveBg, uint8_t alphaMod);
    void drawLightningBolt(int x, int y, int w, int h, SDL_Color color);
    void drawWarningTriangle(int x, int y, int size, SDL_Color color, uint8_t alphaMod);
    int getSwitchButtonWidth(SwitchBtn btn) const;
    int drawSwitchButtonGlyph(SwitchBtn btn, int x, int y, SDL_Color fg, SDL_Color accent, uint8_t alphaMod = 255);
    void drawHintRow(int centerX, int y, const HintSpec* items, int count, SDL_Color fg, SDL_Color accent,
                     uint8_t alphaMod = 255, int gapItem = 18);

    void drawSevenSegPair(const std::string& value, int cardW, int cardH, const Theme& theme, SDL_Color digitCol);
    void drawAnimatedFlipCard(int slotIdx, int x, int y, int w, int h, int fontIndex,
                              const Theme& theme, SDL_Color digitColor, const std::string& badge, bool softenDigits, uint32_t nowMs);
    void drawColonDots(int centerX, int centerY, int dotRadius, SDL_Color color);

    void renderStatusArea(const SDL_Rect& area, const AppConfig& cfg, const UiRenderState& state,
                          const Theme& theme, const UiStrings& str, SDL_Color effectiveBg,
                          uint8_t hudAlpha, uint8_t batAlpha);
    void renderLongTermCardContent(const SDL_Rect& r, const AppConfig& cfg, const UiRenderState& state,
                                   const Theme& theme, const UiStrings& str, bool soften, uint8_t alphaMod,
                                   bool showStackHint, bool hasBothCards);
    void renderShortTimerCardContent(const SDL_Rect& r, const ShortTimerState& timerData,
                                     const Theme& theme, const UiStrings& str, bool soften, uint8_t alphaMod,
                                     bool showStackHint, bool hasBothCards);
    void renderStackedDock(const SDL_Rect& area, const AppConfig& cfg, const UiRenderState& state,
                           const Theme& theme, const UiStrings& str, bool soften);
    void renderBottomHints(int y, int ox, bool longTermActive, bool shortTimerActive,
                           const Theme& theme, const UiStrings& str, uint8_t alphaMod);
    void renderBrightnessHud(const UiRenderState& state, const Theme& theme, const UiStrings& str);
    void renderToast(const UiRenderState& state, const Theme& theme, uint32_t nowMs);
    void renderSettingsModal(const AppConfig& cfg, const UiRenderState& state, const Theme& theme);
    void renderTimerModal(const AppConfig& cfg, const UiRenderState& state, const Theme& theme);
};
