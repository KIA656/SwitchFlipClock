#pragma once

#include "config.hpp"
#include "countdown.hpp"
#include "platform_switch.hpp"
#include "theme.hpp"

#include <SDL.h>
#include <SDL_ttf.h>
#include <string>
#include <unordered_map>
#include <vector>

inline constexpr int kSettingsRowCount = 11;

struct UiRenderState {
    DateTime now;
    uint32_t weekday = 0;
    CountdownResult countdown;
    PowerStatus power;
    bool isHandheld = true;
    float brightness = 0.5f;
    int offsetX = 0;
    int offsetY = 0;

    std::vector<std::string> customFonts;

    bool settingsOpen = false;
    int selectedSetting = 0;
    AppConfig draftConfig;

    std::string toastText;
    uint32_t toastExpireTick = 0;
};

class UiRenderer {
public:
    UiRenderer() = default;
    ~UiRenderer();

    UiRenderer(const UiRenderer&) = delete;
    UiRenderer& operator=(const UiRenderer&) = delete;

    bool init(SDL_Renderer* sdlRenderer, const void* sharedFontMem, int sharedFontSize,
              int initialFontIndex, const std::vector<std::string>& customFonts);
    void shutdown();

    bool loadClockFont(int fontIndex, const std::vector<std::string>& customFonts);
    bool isAnimating() const;

    void render(const AppConfig& cfg, const UiRenderState& state);

private:
    enum class UiFontSlot {
        CountdownDays = 0,
        CountdownDigits,
        DockTitle,
        Heading,
        Body,
        Small,
        Count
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
    int loadedFontIndex_ = -1;

    std::unordered_map<std::string, CachedTexture> textCache_;
    std::unordered_map<std::string, CachedTexture> cardCache_;
    FlipSlotState flipSlots_[3] = {};

    const CachedTexture* getOrCreateText(UiFontSlot slot, const std::string& text, SDL_Color color);
    SDL_Texture* getOrCreateCardTexture(const std::string& value, int w, int h, int fontIndex,
                                        const Theme& theme, const std::string& badge);
    void clearTextCache();
    void clearCardCache();

    void updateFlipSlot(int idx, const std::string& newVal, uint32_t nowMs);

    int getFontAscent(UiFontSlot slot) const;
    void drawText(UiFontSlot slot, const std::string& text, int x, int y, SDL_Color color, int align = 0);
    void drawFilledRoundedRect(int x, int y, int w, int h, int radius, SDL_Color color);
    void drawRoundedRectOutline(int x, int y, int w, int h, int radius, SDL_Color color);
    void drawFilledPolygon(const SDL_Point* pts, int count, SDL_Color color);
    void drawBatteryIcon(int x, int y, uint32_t pct, bool charging, const Theme& theme);
    void drawLightningBolt(int x, int y, int w, int h, SDL_Color color);

    void drawSevenSegPair(const std::string& value, int cardW, int cardH, const Theme& theme);
    void drawAnimatedFlipCard(int slotIdx, int x, int y, int w, int h, int fontIndex,
                              const Theme& theme, const std::string& badge, uint32_t nowMs);
    void drawColonDots(int centerX, int centerY, int dotRadius, SDL_Color color);

    void renderSettingsModal(const UiRenderState& state, const Theme& theme);
};
