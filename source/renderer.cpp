#include "renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kSafeX = 64;
constexpr int kSafeW = 1152;
constexpr int kSafeY = 34;

constexpr uint32_t kFlipDurationMs = 165;
constexpr uint32_t kDialAnimDurationMs = 780;
constexpr size_t kMaxTextCacheEntries = 180;
constexpr size_t kMaxCardCacheEntries = 80;
constexpr size_t kMaxGlassCacheEntries = 72;
constexpr double kPi = 3.14159265358979323846;

uint32_t colorToKey(SDL_Color c) {
    return (static_cast<uint32_t>(c.r) << 24)
         | (static_cast<uint32_t>(c.g) << 16)
         | (static_cast<uint32_t>(c.b) << 8)
         | static_cast<uint32_t>(c.a);
}

SDL_Color scaleAlpha(SDL_Color c, float factor) {
    c.a = static_cast<uint8_t>(std::clamp(std::round(static_cast<float>(c.a) * factor), 0.0f, 255.0f));
    return c;
}

SDL_Color mulAlpha(SDL_Color c, uint8_t alphaMod) {
    c.a = static_cast<uint8_t>((static_cast<uint32_t>(c.a) * alphaMod) / 255U);
    return c;
}

SDL_Color softenColor(SDL_Color c, float factor) {
    c.r = static_cast<uint8_t>(std::clamp(std::round(static_cast<float>(c.r) * factor), 0.0f, 255.0f));
    c.g = static_cast<uint8_t>(std::clamp(std::round(static_cast<float>(c.g) * factor), 0.0f, 255.0f));
    c.b = static_cast<uint8_t>(std::clamp(std::round(static_cast<float>(c.b) * factor), 0.0f, 255.0f));
    return c;
}

float getFontScaleX(int fontIndex) {
    if (fontIndex == 0) return 0.96f;
    if (fontIndex == 1) return 0.96f;
    if (fontIndex == 2) return 0.94f;
    if (fontIndex == 3) return 1.00f;
    return 0.94f;
}

float easeOutCubic(float t) {
    const float inv = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - inv * inv * inv;
}

float easeInOutCubic(float t) {
    const float x = std::clamp(t, 0.0f, 1.0f);
    if (x < 0.5f) {
        return 4.0f * x * x * x;
    }
    const float f = -2.0f * x + 2.0f;
    return 1.0f - (f * f * f) * 0.5f;
}

float smoothStepApproach(float current, float target, float dtSec, float speed) {
    const float alpha = 1.0f - std::exp(-dtSec * speed);
    const float next = current + (target - current) * alpha;
    if (std::fabs(target - next) < 0.002f) {
        return target;
    }
    return next;
}

int lerpInt(int a, int b, float t) {
    return static_cast<int>(std::round(static_cast<float>(a) + static_cast<float>(b - a) * t));
}

SDL_Rect lerpRect(const SDL_Rect& a, const SDL_Rect& b, float t) {
    return {
        lerpInt(a.x, b.x, t),
        lerpInt(a.y, b.y, t),
        lerpInt(a.w, b.w, t),
        lerpInt(a.h, b.h, t)
    };
}

float sdRoundedBox(float px, float py, float bx, float by, float r) {
    const float qx = std::fabs(px) - bx + r;
    const float qy = std::fabs(py) - by + r;
    const float mx = std::max(qx, 0.0f);
    const float my = std::max(qy, 0.0f);
    return std::sqrt(mx * mx + my * my) + std::min(std::max(qx, qy), 0.0f) - r;
}

SDL_Rect computeInkBounds(SDL_Surface* surf) {
    if (!surf || surf->w <= 0 || surf->h <= 0) {
        return {0, 0, 0, 0};
    }

    SDL_Surface* rgba = (surf->format->format == SDL_PIXELFORMAT_ARGB8888)
        ? surf
        : SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_ARGB8888, 0);

    if (!rgba) {
        return {0, 0, surf->w, surf->h};
    }

    if (SDL_MUSTLOCK(rgba)) {
        SDL_LockSurface(rgba);
    }

    int minX = rgba->w;
    int minY = rgba->h;
    int maxX = -1;
    int maxY = -1;

    const uint8_t* pixels = static_cast<const uint8_t*>(rgba->pixels);
    for (int y = 0; y < rgba->h; ++y) {
        const uint32_t* row = reinterpret_cast<const uint32_t*>(pixels + y * rgba->pitch);
        for (int x = 0; x < rgba->w; ++x) {
            const uint8_t alpha = static_cast<uint8_t>((row[x] >> 24) & 0xFF);
            if (alpha > 16) {
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                if (y < minY) minY = y;
                if (y > maxY) maxY = y;
            }
        }
    }

    if (SDL_MUSTLOCK(rgba)) {
        SDL_UnlockSurface(rgba);
    }
    if (rgba != surf) {
        SDL_FreeSurface(rgba);
    }

    if (maxX < minX || maxY < minY) {
        return {0, 0, surf->w, surf->h};
    }
    return {minX, minY, maxX - minX + 1, maxY - minY + 1};
}

void blurSurfaceRGBA(SDL_Surface* surf, int radius) {
    if (!surf || radius < 1 || surf->w <= 2 || surf->h <= 2) {
        return;
    }

    const int w = surf->w;
    const int h = surf->h;
    if (SDL_MUSTLOCK(surf)) {
        SDL_LockSurface(surf);
    }

    std::vector<uint32_t> tmp(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    uint8_t* raw = static_cast<uint8_t*>(surf->pixels);
    const int pitchPixels = surf->pitch / 4;
    const int win = radius * 2 + 1;

    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < h; ++y) {
            const uint32_t* row = reinterpret_cast<const uint32_t*>(raw) + y * pitchPixels;
            uint32_t* dstRow = &tmp[static_cast<size_t>(y) * static_cast<size_t>(w)];

            uint32_t sa = 0, sr = 0, sg = 0, sb = 0;
            for (int k = -radius; k <= radius; ++k) {
                const int sx = std::clamp(k, 0, w - 1);
                const uint32_t p = row[sx];
                sa += (p >> 24) & 0xFFU;
                sr += (p >> 16) & 0xFFU;
                sg += (p >> 8) & 0xFFU;
                sb += p & 0xFFU;
            }

            for (int x = 0; x < w; ++x) {
                const uint32_t a = sa / static_cast<uint32_t>(win);
                const uint32_t r = sr / static_cast<uint32_t>(win);
                const uint32_t g = sg / static_cast<uint32_t>(win);
                const uint32_t b = sb / static_cast<uint32_t>(win);
                dstRow[x] = (a << 24) | (r << 16) | (g << 8) | b;

                const int outX = std::clamp(x - radius, 0, w - 1);
                const int inX = std::clamp(x + radius + 1, 0, w - 1);
                const uint32_t pOut = row[outX];
                const uint32_t pIn = row[inX];
                sa += ((pIn >> 24) & 0xFFU) - ((pOut >> 24) & 0xFFU);
                sr += ((pIn >> 16) & 0xFFU) - ((pOut >> 16) & 0xFFU);
                sg += ((pIn >> 8) & 0xFFU) - ((pOut >> 8) & 0xFFU);
                sb += (pIn & 0xFFU) - (pOut & 0xFFU);
            }
        }

        for (int x = 0; x < w; ++x) {
            uint32_t sa = 0, sr = 0, sg = 0, sb = 0;
            for (int k = -radius; k <= radius; ++k) {
                const int sy = std::clamp(k, 0, h - 1);
                const uint32_t p = tmp[static_cast<size_t>(sy) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                sa += (p >> 24) & 0xFFU;
                sr += (p >> 16) & 0xFFU;
                sg += (p >> 8) & 0xFFU;
                sb += p & 0xFFU;
            }

            for (int y = 0; y < h; ++y) {
                uint32_t* dstRow = reinterpret_cast<uint32_t*>(raw) + y * pitchPixels;
                const uint32_t a = sa / static_cast<uint32_t>(win);
                const uint32_t r = sr / static_cast<uint32_t>(win);
                const uint32_t g = sg / static_cast<uint32_t>(win);
                const uint32_t b = sb / static_cast<uint32_t>(win);
                dstRow[x] = (a << 24) | (r << 16) | (g << 8) | b;

                const int outY = std::clamp(y - radius, 0, h - 1);
                const int inY = std::clamp(y + radius + 1, 0, h - 1);
                const uint32_t pOut = tmp[static_cast<size_t>(outY) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                const uint32_t pIn = tmp[static_cast<size_t>(inY) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                sa += ((pIn >> 24) & 0xFFU) - ((pOut >> 24) & 0xFFU);
                sr += ((pIn >> 16) & 0xFFU) - ((pOut >> 16) & 0xFFU);
                sg += ((pIn >> 8) & 0xFFU) - ((pOut >> 8) & 0xFFU);
                sb += (pIn & 0xFFU) - (pOut & 0xFFU);
            }
        }
    }

    if (SDL_MUSTLOCK(surf)) {
        SDL_UnlockSurface(surf);
    }
}

void blitSurfaceRegionARGB(SDL_Surface* src, const SDL_Rect* srcRect, SDL_Surface* dst, int dstX, int dstY) {
    if (!src || !dst) {
        return;
    }
    SDL_Surface* sRgba = (src->format->format == SDL_PIXELFORMAT_ARGB8888)
        ? src
        : SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ARGB8888, 0);
    if (!sRgba) {
        return;
    }
    const int rw = srcRect ? srcRect->w : sRgba->w;
    const int rh = srcRect ? srcRect->h : sRgba->h;
    SDL_Rect dstRect{dstX, dstY, rw, rh};
    SDL_SetSurfaceBlendMode(sRgba, SDL_BLENDMODE_BLEND);
    SDL_BlitSurface(sRgba, srcRect, dst, &dstRect);
    if (sRgba != src) {
        SDL_FreeSurface(sRgba);
    }
}

void fillRectARGB(SDL_Surface* surf, int rx, int ry, int rw, int rh, SDL_Color col) {
    if (!surf || rw <= 0 || rh <= 0) {
        return;
    }
    const uint32_t px = (static_cast<uint32_t>(col.a) << 24)
                      | (static_cast<uint32_t>(col.r) << 16)
                      | (static_cast<uint32_t>(col.g) << 8)
                      | static_cast<uint32_t>(col.b);
    SDL_Rect r{rx, ry, rw, rh};
    SDL_FillRect(surf, &r, px);
}

DialLayout computeDialLayout(int layoutPhase, bool showSeconds, bool anyDock) {
    DialLayout L;
    L.hintsY = 654;
    L.gutter = showSeconds ? 48 : 64;
    L.cardW = showSeconds ? 352 : 480;
    const int cw = showSeconds ? (L.cardW * 3 + L.gutter * 2) : (L.cardW * 2 + L.gutter);

    if ((layoutPhase % 2) == 1) {
        // Phase 1: Inverted Horizon (Dock on top, Clock below, Status bar at bottom)
        L.cardH = anyDock ? 336 : 382;
        L.dockArea = {kSafeX, 66, kSafeW, anyDock ? 134 : 0};
        L.clockArea = {kSafeX + (kSafeW - cw) / 2, anyDock ? 222 : 166, cw, L.cardH};
        L.statusBar = {kSafeX, 592, kSafeW, 34};
        return L;
    }

    // Phase 0: Classic Top/Bottom (Status top, Clock hero, Dock bottom)
    L.statusBar = {kSafeX, kSafeY, kSafeW, 34};
    L.cardH = anyDock ? (showSeconds ? 334 : 344) : (showSeconds ? 378 : 396);
    L.clockArea = {kSafeX + (kSafeW - cw) / 2, anyDock ? 96 : 152, cw, L.cardH};
    L.dockArea = {kSafeX, 472, kSafeW, anyDock ? 144 : 0};
    return L;
}

} // namespace

UiRenderer::~UiRenderer() {
    shutdown();
}

bool UiRenderer::initUiFonts() {
    if (!sharedFontMem_ || sharedFontSize_ <= 0) {
        return false;
    }
    constexpr int kSlotCount = static_cast<int>(UiFontSlot::Count);
    const int uiSizes[kSlotCount] = {76, 48, 42, 30, 25, 20, 16, 13};
    for (int i = 0; i < kSlotCount; ++i) {
        SDL_RWops* rw = SDL_RWFromConstMem(sharedFontMem_, sharedFontSize_);
        if (!rw) {
            return false;
        }
        uiFonts_[i] = TTF_OpenFontRW(rw, 1, uiSizes[i]);
        if (!uiFonts_[i]) {
            return false;
        }
    }
    return true;
}

bool UiRenderer::init(SDL_Renderer* sdlRenderer, const void* sharedFontMem, int sharedFontSize,
                      int initialClockFont, const std::vector<std::string>& customFonts) {
    renderer_ = sdlRenderer;
    sharedFontMem_ = sharedFontMem;
    sharedFontSize_ = sharedFontSize;

    if (!renderer_ || !sharedFontMem_ || sharedFontSize_ <= 0) {
        return false;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    if (!initUiFonts()) {
        shutdown();
        return false;
    }

    if (!loadClockFont(initialClockFont, customFonts)) {
        shutdown();
        return false;
    }

    lastRenderTick_ = SDL_GetTicks();
    return true;
}

void UiRenderer::shutdown() {
    clearBlurredBackCache();
    clearGlassCache();
    clearCardCache();
    clearTextCache();

    if (clockDigitFont_) {
        TTF_CloseFont(clockDigitFont_);
        clockDigitFont_ = nullptr;
    }
    for (int i = 0; i < static_cast<int>(UiFontSlot::Count); ++i) {
        if (uiFonts_[i]) {
            TTF_CloseFont(uiFonts_[i]);
            uiFonts_[i] = nullptr;
        }
    }

    loadedClockFont_ = -1;
    renderer_ = nullptr;
}

bool UiRenderer::loadClockFont(int fontIndex, const std::vector<std::string>& customFonts) {
    if (!sharedFontMem_ || sharedFontSize_ <= 0) {
        return false;
    }
    if (loadedClockFont_ == fontIndex && clockDigitFont_) {
        return true;
    }

    if (clockDigitFont_) {
        TTF_CloseFont(clockDigitFont_);
        clockDigitFont_ = nullptr;
    }
    clearCardCache();

    if (fontIndex == 0) {
        std::string sd = std::string(kCustomFontsDir) + "/clock_oswald.ttf";
        clockDigitFont_ = TTF_OpenFont(sd.c_str(), 230);
        if (!clockDigitFont_) {
            clockDigitFont_ = TTF_OpenFont("romfs:/fonts/clock_oswald.ttf", 230);
        }
    } else if (fontIndex == 1) {
        std::string sd = std::string(kCustomFontsDir) + "/clock_serif.ttf";
        clockDigitFont_ = TTF_OpenFont(sd.c_str(), 220);
        if (!clockDigitFont_) {
            clockDigitFont_ = TTF_OpenFont("romfs:/fonts/clock_serif.ttf", 220);
        }
    } else if (fontIndex == 2) {
        std::string sd = std::string(kCustomFontsDir) + "/clock_mono.ttf";
        clockDigitFont_ = TTF_OpenFont(sd.c_str(), 220);
        if (!clockDigitFont_) {
            clockDigitFont_ = TTF_OpenFont("romfs:/fonts/clock_mono.ttf", 220);
        }
    } else if (fontIndex >= kBuiltInClockFontCount) {
        const int customIdx = fontIndex - kBuiltInClockFontCount;
        if (customIdx >= 0 && customIdx < static_cast<int>(customFonts.size())) {
            const std::string fullPath = std::string(kCustomFontsDir) + "/" + customFonts[static_cast<size_t>(customIdx)];
            clockDigitFont_ = TTF_OpenFont(fullPath.c_str(), 220);
        }
    }

    if (!clockDigitFont_) {
        SDL_RWops* rwMain = SDL_RWFromConstMem(sharedFontMem_, sharedFontSize_);
        if (!rwMain) {
            return false;
        }
        clockDigitFont_ = TTF_OpenFontRW(rwMain, 1, 224);
        if (!clockDigitFont_) {
            return false;
        }
    }

    loadedClockFont_ = fontIndex;
    return true;
}

bool UiRenderer::isAnimating(const UiRenderState& state) const {
    if (flipSlots_[0].animating || flipSlots_[1].animating || flipSlots_[2].animating) {
        return true;
    }
    if (layoutAnimating_) {
        return true;
    }
    if (state.settingsOpen || modalAnim_ > 0.01f) {
        return true;
    }
    if (state.timerOpen || timerModalAnim_ > 0.01f) {
        return true;
    }
    const float targetShort = state.timer.active ? 1.0f : 0.0f;
    if (std::fabs(shortDockAnim_ - targetShort) > 0.01f) {
        return true;
    }
    const float targetDock = (state.timer.dockFrontCard != 0) ? 1.0f : 0.0f;
    if (std::fabs(dockBlend_ - targetDock) > 0.01f) {
        return true;
    }
    const float targetHud = state.strictIdleHideHud ? 0.0f : 1.0f;
    if (std::fabs(hudAnim_ - targetHud) > 0.01f) {
        return true;
    }
    const float targetBri = (SDL_GetTicks() < state.briHudExpireTick) ? 1.0f : 0.0f;
    if (briHudAnim_ > 0.01f || targetBri > 0.5f || std::fabs(briDisplayVal_ - state.brightness) > 0.004f) {
        return true;
    }
    if (!state.toastText.empty() && SDL_GetTicks() < state.toastExpireTick) {
        return true;
    }
    if (std::fabs(curOffsetX_ - static_cast<float>(state.offsetX)) > 0.1f ||
        std::fabs(curOffsetY_ - static_cast<float>(state.offsetY)) > 0.1f) {
        return true;
    }
    return false;
}

void UiRenderer::clearTextCache() {
    for (auto& kv : textCache_) {
        if (kv.second.tex) {
            SDL_DestroyTexture(kv.second.tex);
        }
    }
    textCache_.clear();
}

void UiRenderer::clearCardCache() {
    for (auto& kv : cardCache_) {
        if (kv.second.tex) {
            SDL_DestroyTexture(kv.second.tex);
        }
    }
    cardCache_.clear();
}

void UiRenderer::clearGlassCache() {
    for (auto& kv : glassCache_) {
        if (kv.second.tex) {
            SDL_DestroyTexture(kv.second.tex);
        }
    }
    glassCache_.clear();
}

void UiRenderer::clearBlurredBackCache() {
    if (blurredBackTex_) {
        SDL_DestroyTexture(blurredBackTex_);
        blurredBackTex_ = nullptr;
    }
    blurredBackKey_.clear();
}

const UiRenderer::CachedTexture* UiRenderer::getOrCreateText(UiFontSlot slot, const std::string& text, SDL_Color color) {
    if (text.empty() || !renderer_) {
        return nullptr;
    }

    char keyBuf[64];
    std::snprintf(keyBuf, sizeof(keyBuf), "%d_%08X_", static_cast<int>(slot), colorToKey(color));
    std::string key = std::string(keyBuf) + text;

    auto it = textCache_.find(key);
    if (it != textCache_.end()) {
        return &it->second;
    }

    if (textCache_.size() >= kMaxTextCacheEntries) {
        clearTextCache();
    }

    TTF_Font* font = uiFonts_[static_cast<int>(slot)];
    if (!font) {
        return nullptr;
    }

    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!surf) {
        return nullptr;
    }

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    const int w = surf->w;
    const int h = surf->h;
    SDL_FreeSurface(surf);

    if (!tex) {
        return nullptr;
    }

    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    auto inserted = textCache_.emplace(std::move(key), CachedTexture{tex, w, h});
    return &inserted.first->second;
}

SDL_Texture* UiRenderer::getOrCreateGlassPanel(int w, int h, int radius, SDL_Color topCol, SDL_Color botCol,
                                               SDL_Color borderCol, uint8_t specAlpha) {
    if (w <= 0 || h <= 0 || !renderer_) {
        return nullptr;
    }

    char keyBuf[96];
    std::snprintf(keyBuf, sizeof(keyBuf), "%dx%d_r%d_%08X_%08X_%08X_%u",
                  w, h, radius, colorToKey(topCol), colorToKey(botCol), colorToKey(borderCol), specAlpha);
    std::string key(keyBuf);

    auto it = glassCache_.find(key);
    if (it != glassCache_.end()) {
        return it->second.tex;
    }

    if (glassCache_.size() >= kMaxGlassCacheEntries) {
        clearGlassCache();
    }

    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) {
        return nullptr;
    }

    if (SDL_MUSTLOCK(surf)) {
        SDL_LockSurface(surf);
    }

    const float halfW = static_cast<float>(w) * 0.5f;
    const float halfH = static_cast<float>(h) * 0.5f;
    const float rad = std::min(static_cast<float>(radius), std::min(halfW, halfH) - 1.0f);
    const float specLimit = std::max(1.0f, static_cast<float>(h) * 0.20f);

    uint8_t* pixels = static_cast<uint8_t*>(surf->pixels);
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y) + 0.5f;
        const float vRatio = fy / static_cast<float>(h);

        float rBase = static_cast<float>(topCol.r) + (static_cast<float>(botCol.r) - static_cast<float>(topCol.r)) * vRatio;
        float gBase = static_cast<float>(topCol.g) + (static_cast<float>(botCol.g) - static_cast<float>(topCol.g)) * vRatio;
        float bBase = static_cast<float>(topCol.b) + (static_cast<float>(botCol.b) - static_cast<float>(topCol.b)) * vRatio;
        const float aBase = static_cast<float>(topCol.a) + (static_cast<float>(botCol.a) - static_cast<float>(topCol.a)) * vRatio;

        if (fy < specLimit && specAlpha > 0) {
            const float sheen = (1.0f - fy / specLimit) * (static_cast<float>(specAlpha) / 255.0f) * 0.08f;
            rBase = rBase + (255.0f - rBase) * sheen;
            gBase = gBase + (255.0f - gBase) * sheen;
            bBase = bBase + (255.0f - bBase) * sheen;
        }

        uint32_t* row = reinterpret_cast<uint32_t*>(pixels + y * surf->pitch);
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x) + 0.5f;
            const float px = fx - halfW;
            const float py = fy - halfH;
            const float dist = sdRoundedBox(px, py, halfW - 0.5f, halfH - 0.5f, rad);

            const float coverage = std::clamp(0.5f - dist, 0.0f, 1.0f);
            if (coverage <= 0.001f) {
                row[x] = 0;
                continue;
            }

            // Smooth frosted edge refraction (no micro-noise or stripe texture)
            float innerFrost = 0.0f;
            if (specAlpha > 0 && dist < 0.0f && dist > -4.0f) {
                innerFrost = (1.0f + dist / 4.0f) * 12.0f * (static_cast<float>(specAlpha) / 255.0f);
            }

            float borderMix = 0.0f;
            float rimCatch = 0.0f;
            if (borderCol.a > 0) {
                const float innerCov = std::clamp(0.5f - (dist + 1.35f), 0.0f, 1.0f);
                borderMix = std::clamp(1.0f - innerCov, 0.0f, 1.0f) * (static_cast<float>(borderCol.a) / 255.0f);
                const float nx = px / std::max(1.0f, halfW);
                const float ny = py / std::max(1.0f, halfH);
                const float topLeft = std::max(0.0f, (-nx - ny) * 0.5f);
                const float botRight = std::max(0.0f, (nx + ny) * 0.35f);
                rimCatch = (topLeft * 0.40f + botRight * 0.15f) * (static_cast<float>(specAlpha) / 255.0f);
            }

            const float bodyR = std::clamp(rBase + innerFrost, 0.0f, 255.0f);
            const float bodyG = std::clamp(gBase + innerFrost, 0.0f, 255.0f);
            const float bodyB = std::clamp(bBase + innerFrost, 0.0f, 255.0f);

            const float outR = std::min(255.0f, bodyR + (static_cast<float>(borderCol.r) - bodyR) * borderMix + 255.0f * rimCatch * borderMix);
            const float outG = std::min(255.0f, bodyG + (static_cast<float>(borderCol.g) - bodyG) * borderMix + 255.0f * rimCatch * borderMix);
            const float outB = std::min(255.0f, bodyB + (static_cast<float>(borderCol.b) - bodyB) * borderMix + 255.0f * rimCatch * borderMix);
            const float outA = std::max(aBase, static_cast<float>(borderCol.a) * borderMix) * coverage;

            const uint32_t ur = static_cast<uint32_t>(std::clamp(outR, 0.0f, 255.0f));
            const uint32_t ug = static_cast<uint32_t>(std::clamp(outG, 0.0f, 255.0f));
            const uint32_t ub = static_cast<uint32_t>(std::clamp(outB, 0.0f, 255.0f));
            const uint32_t ua = static_cast<uint32_t>(std::clamp(outA, 0.0f, 255.0f));
            row[x] = (ua << 24) | (ur << 16) | (ug << 8) | ub;
        }
    }

    if (SDL_MUSTLOCK(surf)) {
        SDL_UnlockSurface(surf);
    }

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    SDL_FreeSurface(surf);

    if (!tex) {
        return nullptr;
    }

    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    glassCache_.emplace(std::move(key), CachedTexture{tex, w, h});
    return tex;
}

void UiRenderer::drawGlassPanel(int x, int y, int w, int h, int radius, SDL_Color topCol, SDL_Color botCol,
                                SDL_Color borderCol, uint8_t specAlpha, uint8_t alphaMod) {
    if (alphaMod == 0 || w <= 0 || h <= 0) {
        return;
    }
    SDL_Texture* tex = getOrCreateGlassPanel(w, h, radius, topCol, botCol, borderCol, specAlpha);
    if (!tex) {
        return;
    }
    SDL_SetTextureAlphaMod(tex, alphaMod);
    SDL_Rect dst{x, y, w, h};
    SDL_RenderCopy(renderer_, tex, nullptr, &dst);
    if (alphaMod != 255) {
        SDL_SetTextureAlphaMod(tex, 255);
    }
}

int UiRenderer::getFontAscent(UiFontSlot slot) const {
    TTF_Font* font = uiFonts_[static_cast<int>(slot)];
    return font ? TTF_FontAscent(font) : 0;
}

int UiRenderer::measureTextWidth(UiFontSlot slot, const std::string& text, SDL_Color color) {
    const CachedTexture* c = getOrCreateText(slot, text, color);
    return c ? c->w : 0;
}

void UiRenderer::drawText(UiFontSlot slot, const std::string& text, int x, int y, SDL_Color color, int align, uint8_t alphaMod) {
    if (alphaMod == 0) {
        return;
    }
    const CachedTexture* cached = getOrCreateText(slot, text, color);
    if (!cached || !cached->tex) {
        return;
    }

    int drawX = x;
    if (align == 1) {
        drawX = x - cached->w / 2;
    } else if (align == 2) {
        drawX = x - cached->w;
    }

    SDL_SetTextureAlphaMod(cached->tex, alphaMod);
    SDL_Rect dst{drawX, y, cached->w, cached->h};
    SDL_RenderCopy(renderer_, cached->tex, nullptr, &dst);
    if (alphaMod != 255) {
        SDL_SetTextureAlphaMod(cached->tex, 255);
    }
}

void UiRenderer::drawFilledRoundedRect(int x, int y, int w, int h, int radius, SDL_Color color) {
    if (w <= 0 || h <= 0 || color.a == 0) {
        return;
    }
    const int r = std::min(radius, std::min(w / 2, h / 2));
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);

    if (r <= 0) {
        SDL_Rect rect{x, y, w, h};
        SDL_RenderFillRect(renderer_, &rect);
        return;
    }

    SDL_Rect center{x, y + r, w, h - 2 * r};
    SDL_RenderFillRect(renderer_, &center);

    for (int dy = 0; dy < r; ++dy) {
        const double dyCenter = static_cast<double>(r - dy) - 0.5;
        const int dx = static_cast<int>(std::floor(std::sqrt(std::max(0.0, static_cast<double>(r * r) - dyCenter * dyCenter))));
        const int spanX = x + r - dx;
        const int spanW = w - 2 * (r - dx);
        SDL_RenderDrawLine(renderer_, spanX, y + dy, spanX + spanW - 1, y + dy);
        SDL_RenderDrawLine(renderer_, spanX, y + h - 1 - dy, spanX + spanW - 1, y + h - 1 - dy);
    }
}

void UiRenderer::drawFilledPolygon(const SDL_Point* pts, int count, SDL_Color color) {
    if (!pts || count < 3 || color.a == 0) {
        return;
    }

    int minY = pts[0].y;
    int maxY = pts[0].y;
    for (int i = 1; i < count; ++i) {
        if (pts[i].y < minY) minY = pts[i].y;
        if (pts[i].y > maxY) maxY = pts[i].y;
    }

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);

    int nodeX[16];
    for (int y = minY; y <= maxY; ++y) {
        int nodes = 0;
        int j = count - 1;
        for (int i = 0; i < count; ++i) {
            if (((pts[i].y <= y && pts[j].y > y) || (pts[j].y <= y && pts[i].y > y)) && nodes < 16) {
                const double xVal = static_cast<double>(pts[i].x)
                    + (static_cast<double>(y - pts[i].y) / static_cast<double>(pts[j].y - pts[i].y))
                    * static_cast<double>(pts[j].x - pts[i].x);
                nodeX[nodes++] = static_cast<int>(std::round(xVal));
            }
            j = i;
        }
        std::sort(nodeX, nodeX + nodes);
        for (int i = 0; i + 1 < nodes; i += 2) {
            SDL_RenderDrawLine(renderer_, nodeX[i], y, nodeX[i + 1], y);
        }
    }
}

void UiRenderer::drawBatteryIcon(int x, int y, uint32_t pct, bool charging, const Theme& theme, SDL_Color effectiveBg, uint8_t alphaMod) {
    if (alphaMod == 0) {
        return;
    }
    const int bodyW = 38;
    const int bodyH = 20;

    drawGlassPanel(x, y, bodyW, bodyH, 6, effectiveBg, effectiveBg, theme.textMuted, 0, alphaMod);
    drawFilledRoundedRect(x + bodyW + 1, y + 6, 3, 8, 1, mulAlpha(theme.textMuted, alphaMod));

    SDL_Color fillCol = theme.textPrimary;
    if (charging) {
        fillCol = theme.success;
    } else if (pct <= 20) {
        fillCol = theme.warning;
    }

    const int innerMaxW = bodyW - 8;
    const int fillW = std::max(4, static_cast<int>((innerMaxW * std::min<uint32_t>(pct, 100U)) / 100U));
    drawGlassPanel(x + 4, y + 4, fillW, bodyH - 8, 3, fillCol, fillCol, SDL_Color{0, 0, 0, 0}, 60, alphaMod);
}

void UiRenderer::drawLightningBolt(int x, int y, int w, int h, SDL_Color color) {
    const SDL_Point pts[6] = {
        {x + static_cast<int>(std::round(w * 0.62)), y},
        {x,                                          y + static_cast<int>(std::round(h * 0.56))},
        {x + static_cast<int>(std::round(w * 0.45)), y + static_cast<int>(std::round(h * 0.56))},
        {x + static_cast<int>(std::round(w * 0.34)), y + h},
        {x + w,                                      y + static_cast<int>(std::round(h * 0.44))},
        {x + static_cast<int>(std::round(w * 0.54)), y + static_cast<int>(std::round(h * 0.44))}
    };
    drawFilledPolygon(pts, 6, color);
}

void UiRenderer::drawWarningTriangle(int x, int y, int size, SDL_Color color, uint8_t alphaMod) {
    if (alphaMod == 0) {
        return;
    }
    const SDL_Point tri[3] = {
        {x + size / 2, y},
        {x,            y + size - 2},
        {x + size,     y + size - 2}
    };
    drawFilledPolygon(tri, 3, mulAlpha(color, alphaMod));
    drawText(UiFontSlot::Tiny, "!", x + size / 2, y + 3, SDL_Color{18, 18, 20, 255}, 1, alphaMod);
}

int UiRenderer::getSwitchButtonWidth(SwitchBtn btn) const {
    switch (btn) {
        case SwitchBtn::A:
        case SwitchBtn::B:
        case SwitchBtn::X:
        case SwitchBtn::Y:
        case SwitchBtn::DpadUD:
        case SwitchBtn::DpadLR:
            return 22;
        case SwitchBtn::L:
        case SwitchBtn::R:
            return 28;
        case SwitchBtn::ZL:
        case SwitchBtn::ZR:
            return 34;
        case SwitchBtn::Plus:
        case SwitchBtn::Minus:
            return 20;
        default:
            return 20;
    }
}

int UiRenderer::drawSwitchButtonGlyph(SwitchBtn btn, int x, int y, SDL_Color fg, SDL_Color accent, uint8_t alphaMod) {
    if (alphaMod == 0) {
        return getSwitchButtonWidth(btn);
    }
    SDL_Color stroke = mulAlpha(fg, alphaMod);
    SDL_Color accentA = mulAlpha(accent, alphaMod);
    SDL_Color fillDark{22, 24, 30, static_cast<uint8_t>((210 * alphaMod) / 255)};

    switch (btn) {
        case SwitchBtn::A:
        case SwitchBtn::B:
        case SwitchBtn::X:
        case SwitchBtn::Y: {
            const int sz = 22;
            const char* ch = (btn == SwitchBtn::A) ? "A" : ((btn == SwitchBtn::B) ? "B" : ((btn == SwitchBtn::X) ? "X" : "Y"));
            const SDL_Color ring = (btn == SwitchBtn::A) ? accentA : stroke;
            drawGlassPanel(x, y, sz, sz, sz / 2, fillDark, fillDark, ring, 0, alphaMod);
            drawText(UiFontSlot::Tiny, ch, x + sz / 2, y + 3, (btn == SwitchBtn::A) ? accent : fg, 1, alphaMod);
            return sz;
        }
        case SwitchBtn::L:
        case SwitchBtn::R: {
            const int w = 28, h = 20;
            const char* ch = (btn == SwitchBtn::L) ? "L" : "R";
            drawGlassPanel(x, y + 1, w, h, 7, fillDark, fillDark, stroke, 0, alphaMod);
            drawText(UiFontSlot::Tiny, ch, x + w / 2, y + 3, fg, 1, alphaMod);
            return w;
        }
        case SwitchBtn::ZL:
        case SwitchBtn::ZR: {
            const int w = 34, h = 22;
            const char* ch = (btn == SwitchBtn::ZL) ? "ZL" : "ZR";
            drawGlassPanel(x, y, w, h, 8, fillDark, fillDark, accentA, 40, alphaMod);
            drawText(UiFontSlot::Tiny, ch, x + w / 2, y + 4, accent, 1, alphaMod);
            return w;
        }
        case SwitchBtn::Plus: {
            const int sz = 20;
            const int cx = x + sz / 2;
            const int cy = y + 11;
            drawGlassPanel(x, y + 1, sz, sz, 6, fillDark, fillDark, stroke, 0, alphaMod);
            SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer_, stroke.r, stroke.g, stroke.b, stroke.a);
            SDL_Rect hBar{cx - 5, cy - 1, 10, 2};
            SDL_Rect vBar{cx - 1, cy - 5, 2, 10};
            SDL_RenderFillRect(renderer_, &hBar);
            SDL_RenderFillRect(renderer_, &vBar);
            return sz;
        }
        case SwitchBtn::Minus: {
            const int sz = 20;
            const int cx = x + sz / 2;
            const int cy = y + 11;
            drawGlassPanel(x, y + 1, sz, sz, 6, fillDark, fillDark, stroke, 0, alphaMod);
            SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer_, stroke.r, stroke.g, stroke.b, stroke.a);
            SDL_Rect hBar{cx - 5, cy - 1, 10, 2};
            SDL_RenderFillRect(renderer_, &hBar);
            return sz;
        }
        case SwitchBtn::DpadUD:
        case SwitchBtn::DpadLR: {
            const int sz = 22;
            const int cx = x + sz / 2;
            const int cy = y + 11;
            drawGlassPanel(x, y, sz, sz, sz / 2, fillDark, fillDark, stroke, 0, alphaMod);
            if (btn == SwitchBtn::DpadUD) {
                const SDL_Point upT[3] = {{cx, cy - 7}, {cx - 4, cy - 2}, {cx + 4, cy - 2}};
                const SDL_Point dnT[3] = {{cx, cy + 7}, {cx - 4, cy + 2}, {cx + 4, cy + 2}};
                drawFilledPolygon(upT, 3, stroke);
                drawFilledPolygon(dnT, 3, stroke);
            } else {
                const SDL_Point lfT[3] = {{cx - 7, cy}, {cx - 2, cy - 4}, {cx - 2, cy + 4}};
                const SDL_Point rtT[3] = {{cx + 7, cy}, {cx + 2, cy - 4}, {cx + 2, cy + 4}};
                drawFilledPolygon(lfT, 3, stroke);
                drawFilledPolygon(rtT, 3, stroke);
            }
            return sz;
        }
        default:
            return 0;
    }
}

void UiRenderer::drawHintRow(int centerX, int y, const HintSpec* items, int count, SDL_Color fg, SDL_Color accent,
                             uint8_t alphaMod, int gapItem) {
    if (!items || count <= 0 || alphaMod == 0) {
        return;
    }
    const int gapInner = 6;
    int textWidths[12] = {};
    int totalW = 0;

    for (int i = 0; i < count; ++i) {
        int bw = getSwitchButtonWidth(items[i].btn);
        if (items[i].hasSecondBtn) {
            bw += 3 + getSwitchButtonWidth(items[i].btn2);
        }
        textWidths[i] = measureTextWidth(UiFontSlot::Small, items[i].label, fg);
        totalW += bw + gapInner + textWidths[i];
        if (i < count - 1) {
            totalW += gapItem;
        }
    }

    int curX = centerX - totalW / 2;
    for (int i = 0; i < count; ++i) {
        const int w1 = drawSwitchButtonGlyph(items[i].btn, curX, y, fg, accent, alphaMod);
        curX += w1;
        if (items[i].hasSecondBtn) {
            curX += 3;
            curX += drawSwitchButtonGlyph(items[i].btn2, curX, y, fg, accent, alphaMod);
        }
        curX += gapInner;
        drawText(UiFontSlot::Small, items[i].label, curX, y + 1, fg, 0, alphaMod);
        curX += textWidths[i] + gapItem;
    }
}

void UiRenderer::drawSevenSegPair(const std::string& value, int cardW, int cardH, const Theme& theme, SDL_Color digitCol) {
    static const uint8_t kSegMask[10] = {
        0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
        0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111
    };

    const int dW = static_cast<int>(cardW * 0.30) & ~1;
    const int dH = static_cast<int>(cardH * 0.68) & ~1;
    const int gap = static_cast<int>(cardW * 0.09) & ~1;
    const int totalW = dW * 2 + gap;
    const int startX = (cardW - totalW) / 2;
    const int startY = (cardH - dH) / 2;
    const int t = std::max(10, (dW / 6) & ~1);
    const int halfH = dH / 2;

    auto drawDigit = [&](int ox, char ch) {
        uint8_t mask = 0;
        if (ch >= '0' && ch <= '9') {
            mask = kSegMask[ch - '0'];
        } else if (ch == '-') {
            mask = 0b1000000;
        }

        const SDL_Rect segs[7] = {
            {ox + t,      startY,               dW - 2 * t, t},
            {ox + dW - t, startY + t,           t,          halfH - t - t / 2},
            {ox + dW - t, startY + halfH + t/2, t,          halfH - t - t / 2},
            {ox + t,      startY + dH - t,      dW - 2 * t, t},
            {ox,          startY + halfH + t/2, t,          halfH - t - t / 2},
            {ox,          startY + t,           t,          halfH - t - t / 2},
            {ox + t,      startY + halfH - t/2, dW - 2 * t, t}
        };

        for (int s = 0; s < 7; ++s) {
            const bool lit = ((mask >> s) & 1) != 0;
            if (lit) {
                const SDL_Color glowCol{digitCol.r, digitCol.g, digitCol.b, 26};
                drawFilledRoundedRect(segs[s].x - 3, segs[s].y - 3, segs[s].w + 6, segs[s].h + 6, t / 2, glowCol);
            }
            SDL_Color c = lit
                ? digitCol
                : SDL_Color{theme.textMuted.r, theme.textMuted.g, theme.textMuted.b, 22};
            drawFilledRoundedRect(segs[s].x, segs[s].y, segs[s].w, segs[s].h, t / 3, c);
        }
    };

    const char c0 = value.size() >= 1 ? value[0] : '0';
    const char c1 = value.size() >= 2 ? value[1] : '0';
    drawDigit(startX, c0);
    if (value.size() >= 2) {
        drawDigit(startX + dW + gap, c1);
    }
}

SDL_Texture* UiRenderer::getOrCreateCardTexture(const std::string& value, int w, int h, int fontIndex,
                                                const Theme& theme, SDL_Color digitColor, const std::string& badge, bool softenDigits) {
    char keyBuf[112];
    std::snprintf(keyBuf, sizeof(keyBuf), "%s_%dx%d_f%d_%08X_%08X_s%d_%s",
                  value.c_str(), w, h, fontIndex, colorToKey(theme.cardTop), colorToKey(digitColor), softenDigits ? 1 : 0, badge.c_str());
    std::string key(keyBuf);

    auto it = cardCache_.find(key);
    if (it != cardCache_.end()) {
        return it->second.tex;
    }

    if (cardCache_.size() >= kMaxCardCacheEntries) {
        clearCardCache();
    }

    SDL_Texture* tex = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!tex) {
        return nullptr;
    }
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);

    SDL_Texture* prevTarget = SDL_GetRenderTarget(renderer_);
    SDL_SetRenderTarget(renderer_, tex);

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 0);
    SDL_RenderClear(renderer_);

    const int radius = 24;
    const int midY = h / 2;

    drawGlassPanel(0, 0, w, h, radius, theme.cardTop, theme.cardBot,
                   softenDigits ? softenColor(theme.cardRim, 0.78f) : theme.cardRim,
                   softenDigits ? 80 : 140);

    SDL_Rect botClip{2, midY, w - 4, h - midY - 2};
    SDL_RenderSetClipRect(renderer_, &botClip);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 26);
    SDL_RenderFillRect(renderer_, &botClip);
    SDL_RenderSetClipRect(renderer_, nullptr);

    const SDL_Color effDigitCol = softenDigits ? softenColor(digitColor, 0.80f) : digitColor;

    if (fontIndex == 3) {
        drawSevenSegPair(value, w, h, theme, effDigitCol);
    } else if (clockDigitFont_) {
        SDL_Surface* surf = TTF_RenderUTF8_Blended(clockDigitFont_, value.c_str(), effDigitCol);
        if (surf) {
            const SDL_Rect ink = computeInkBounds(surf);
            if (ink.w > 0 && ink.h > 0) {
                const float scaleX = getFontScaleX(fontIndex);
                const float maxAllowedW = static_cast<float>(w) * 0.84f;
                const float maxAllowedH = static_cast<float>(h) * 0.82f;

                const float targetScale = maxAllowedH / static_cast<float>(ink.h);
                int drawH = static_cast<int>(std::round(static_cast<float>(ink.h) * targetScale));
                int drawW = static_cast<int>(std::round(static_cast<float>(ink.w) * targetScale * scaleX));
                if (drawW > maxAllowedW) {
                    const float ratio = maxAllowedW / static_cast<float>(drawW);
                    drawW = static_cast<int>(std::round(maxAllowedW));
                    drawH = static_cast<int>(std::round(static_cast<float>(drawH) * ratio));
                }
                const SDL_Rect dst{(w - drawW) / 2, (h - drawH) / 2, drawW, drawH};

                // Subtle baked digit ambient glow (0ms per-frame cost, lower intensity under Strict Guard)
                SDL_Surface* glowSurf = SDL_CreateRGBSurfaceWithFormat(0, ink.w + 28, ink.h + 28, 32, SDL_PIXELFORMAT_ARGB8888);
                if (glowSurf) {
                    SDL_FillRect(glowSurf, nullptr, 0);
                    blitSurfaceRegionARGB(surf, &ink, glowSurf, 14, 14);
                    blurSurfaceRGBA(glowSurf, 6);
                    SDL_Texture* gTex = SDL_CreateTextureFromSurface(renderer_, glowSurf);
                    if (gTex) {
                        SDL_SetTextureBlendMode(gTex, SDL_BLENDMODE_BLEND);
                        SDL_SetTextureAlphaMod(gTex, softenDigits ? 26 : 62);
                        SDL_Rect gDst{dst.x - 14, dst.y - 14, dst.w + 28, dst.h + 28};
                        SDL_RenderCopy(renderer_, gTex, nullptr, &gDst);
                        SDL_DestroyTexture(gTex);
                    }
                    SDL_FreeSurface(glowSurf);
                }

                SDL_Texture* dTex = SDL_CreateTextureFromSurface(renderer_, surf);
                if (dTex) {
                    SDL_RenderCopy(renderer_, dTex, &ink, &dst);
                    SDL_DestroyTexture(dTex);
                }
            }
            SDL_FreeSurface(surf);
        }
    }

    if (!badge.empty()) {
        drawText(UiFontSlot::Small, badge, 18, 14, softenDigits ? softenColor(theme.accent, 0.80f) : theme.accent, 0);
    }

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, theme.seam.r, theme.seam.g, theme.seam.b, 255);
    SDL_Rect seamRect{0, midY - 2, w, 4};
    SDL_RenderFillRect(renderer_, &seamRect);

    SDL_SetRenderDrawColor(renderer_, theme.cardHighlight.r, theme.cardHighlight.g, theme.cardHighlight.b, 64);
    SDL_RenderDrawLine(renderer_, 10, midY + 2, w - 11, midY + 2);

    SDL_SetRenderTarget(renderer_, prevTarget);

    cardCache_.emplace(std::move(key), CachedTexture{tex, w, h});
    return tex;
}

void UiRenderer::updateFlipSlot(int idx, const std::string& newVal, uint32_t nowMs) {
    FlipSlotState& slot = flipSlots_[idx];
    if (slot.curr.empty()) {
        slot.prev = newVal;
        slot.curr = newVal;
        slot.animating = false;
        return;
    }

    if (slot.curr != newVal) {
        slot.prev = slot.curr;
        slot.curr = newVal;
        slot.startMs = nowMs;
        slot.animating = true;
    }

    if (slot.animating && (nowMs - slot.startMs >= kFlipDurationMs)) {
        slot.animating = false;
        slot.prev = slot.curr;
    }
}

void UiRenderer::drawAnimatedFlipCard(int slotIdx, int x, int y, int w, int h, int fontIndex,
                                      const Theme& theme, SDL_Color digitColor, const std::string& badge, bool softenDigits, uint32_t nowMs) {
    const FlipSlotState& slot = flipSlots_[slotIdx];
    const int midY = h / 2;

    for (int s = 3; s >= 1; --s) {
        drawFilledRoundedRect(x + s * 2, y + s * 4, w, h, 24, SDL_Color{0, 0, 0, static_cast<uint8_t>(22 * (4 - s))});
    }

    const int texW = std::max(80, targetLayout_.cardW);
    const int texH = std::max(80, targetLayout_.cardH);
    SDL_Texture* currTex = getOrCreateCardTexture(slot.curr, texW, texH, fontIndex, theme, digitColor, badge, softenDigits);
    SDL_Texture* prevTex = slot.animating
        ? getOrCreateCardTexture(slot.prev, texW, texH, fontIndex, theme, digitColor, badge, softenDigits)
        : currTex;

    if (!currTex || !prevTex) {
        return;
    }

    int qW = texW, qH = texH;
    SDL_QueryTexture(currTex, nullptr, nullptr, &qW, &qH);
    const int srcMidY = qH / 2;

    if (!slot.animating) {
        SDL_Rect dst{x, y, w, h};
        SDL_RenderCopy(renderer_, currTex, nullptr, &dst);
    } else {
        const double rawT = std::clamp(static_cast<double>(nowMs - slot.startMs) / static_cast<double>(kFlipDurationMs), 0.0, 1.0);
        const double blurStrength = std::sin(rawT * kPi);

        SDL_Rect topSrc{0, 0, qW, srcMidY};
        SDL_Rect topDst{x, y, w, midY};
        SDL_RenderCopy(renderer_, currTex, &topSrc, &topDst);

        SDL_Rect botSrc{0, srcMidY, qW, qH - srcMidY};
        SDL_Rect botDst{x, y + midY, w, h - midY};
        SDL_RenderCopy(renderer_, (rawT < 0.46) ? prevTex : currTex, &botSrc, &botDst);

        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        if (rawT < 0.46) {
            const double u = rawT / 0.46;
            const double fold = std::max(0.0, std::cos((u * u) * (kPi * 0.5)));
            const int flapH = std::max(1, static_cast<int>(std::round(static_cast<double>(midY) * fold)));
            SDL_Rect flapDst{x, y + midY - flapH, w, flapH};

            if (blurStrength > 0.25) {
                static const uint8_t kTrailA[3] = {58, 30, 14};
                static const int kTrailOff[3] = {-4, -9, -15};
                for (int b = 2; b >= 0; --b) {
                    const int dy = static_cast<int>(std::round(static_cast<double>(kTrailOff[b]) * blurStrength));
                    const int stretchH = std::max(1, flapH + static_cast<int>(std::round(8.0 * blurStrength)));
                    SDL_Rect trDst{x, flapDst.y + dy, w, stretchH};
                    SDL_SetTextureAlphaMod(prevTex, kTrailA[b]);
                    SDL_RenderCopy(renderer_, prevTex, &topSrc, &trDst);
                }
                SDL_SetTextureAlphaMod(prevTex, 255);
            }

            SDL_RenderCopy(renderer_, prevTex, &topSrc, &flapDst);

            if (blurStrength > 0.25) {
                const uint8_t glintA = static_cast<uint8_t>(std::round(45.0 * blurStrength));
                SDL_SetRenderDrawColor(renderer_, 255, 255, 255, glintA);
                SDL_RenderDrawLine(renderer_, x + 8, flapDst.y, x + w - 9, flapDst.y);
            }

            const uint8_t shadeA = static_cast<uint8_t>(std::round(u * 135.0));
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, shadeA);
            SDL_RenderFillRect(renderer_, &flapDst);
        } else if (rawT < 0.92) {
            const double u = (rawT - 0.46) / 0.46;
            const double inv = 1.0 - u;
            const double eased = 1.0 - inv * inv * inv;
            const double fold = std::max(0.0, std::sin(eased * (kPi * 0.5)));
            const int flapH = std::max(1, static_cast<int>(std::round(static_cast<double>(h - midY) * fold)));
            SDL_Rect flapDst{x, y + midY, w, flapH};

            if (blurStrength > 0.25) {
                static const uint8_t kTrailA[3] = {58, 30, 14};
                static const int kTrailOff[3] = {-4, -9, -15};
                for (int b = 2; b >= 0; --b) {
                    const int dy = static_cast<int>(std::round(static_cast<double>(kTrailOff[b]) * blurStrength));
                    const int stretchH = std::max(1, flapH + static_cast<int>(std::round(8.0 * blurStrength)));
                    SDL_Rect trDst{x, y + midY + dy, w, stretchH};
                    SDL_SetTextureAlphaMod(currTex, kTrailA[b]);
                    SDL_RenderCopy(renderer_, currTex, &botSrc, &trDst);
                }
                SDL_SetTextureAlphaMod(currTex, 255);
            }

            SDL_RenderCopy(renderer_, currTex, &botSrc, &flapDst);

            if (blurStrength > 0.25) {
                const uint8_t glintA = static_cast<uint8_t>(std::round(45.0 * blurStrength));
                SDL_SetRenderDrawColor(renderer_, 255, 255, 255, glintA);
                SDL_RenderDrawLine(renderer_, x + 8, y + midY + flapH - 1, x + w - 9, y + midY + flapH - 1);
            }

            const uint8_t shadeA = static_cast<uint8_t>(std::round((1.0 - u) * 125.0));
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, shadeA);
            SDL_RenderFillRect(renderer_, &flapDst);
        } else {
            const double u = (rawT - 0.92) / 0.08;
            const int settlePx = static_cast<int>(std::round(std::sin(u * kPi) * 1.5));
            SDL_Rect flapDst{x, y + midY, w, std::max(1, h - midY - settlePx)};
            SDL_RenderCopy(renderer_, currTex, &botSrc, &flapDst);
        }

        SDL_SetRenderDrawColor(renderer_, theme.seam.r, theme.seam.g, theme.seam.b, 255);
        SDL_Rect seamRect{x, y + midY - 2, w, 4};
        SDL_RenderFillRect(renderer_, &seamRect);
    }

    drawFilledRoundedRect(x - 3, y + midY - 12, 8, 24, 3, theme.cardHinge);
    drawFilledRoundedRect(x + w - 5, y + midY - 12, 8, 24, 3, theme.cardHinge);
}

void UiRenderer::drawColonDots(int centerX, int centerY, int dotRadius, SDL_Color color) {
    const int gapY = dotRadius * 4;
    drawFilledRoundedRect(centerX - dotRadius, centerY - gapY - dotRadius, dotRadius * 2, dotRadius * 2, dotRadius, color);
    drawFilledRoundedRect(centerX - dotRadius, centerY + gapY - dotRadius, dotRadius * 2, dotRadius * 2, dotRadius, color);
}

SDL_Texture* UiRenderer::getOrCreateBlurredBackCard(int w, int h, bool backIsShort, const AppConfig& cfg,
                                                    const UiRenderState& state, const Theme& theme, const UiStrings& str, bool soften) {
    if (w <= 8 || h <= 8 || !renderer_) {
        return nullptr;
    }

    char valBuf[64];
    const char* titleTxt = backIsShort ? str.timerDockTitle : cfg.targetTitle.c_str();
    if (backIsShort) {
        const int64_t remSec = std::max<int64_t>(0, (state.timer.remainingMs + 999LL) / 1000LL);
        std::snprintf(valBuf, sizeof(valBuf), "%02lld:%02lld:%02lld",
                      static_cast<long long>(remSec / 3600),
                      static_cast<long long>((remSec % 3600) / 60),
                      static_cast<long long>(remSec % 60));
    } else {
        std::snprintf(valBuf, sizeof(valBuf), "%d%s %02d%s %02d%s",
                      state.countdown.days, str.unitDay,
                      state.countdown.hours, str.unitHour,
                      state.countdown.minutes, str.unitMin);
    }

    char keyBuf[192];
    std::snprintf(keyBuf, sizeof(keyBuf), "%dx%d_b%d_%s_%s_%08X",
                  w, h, backIsShort ? 1 : 0, titleTxt, valBuf, colorToKey(theme.accent));
    std::string key(keyBuf);

    if (blurredBackTex_ && blurredBackKey_ == key) {
        return blurredBackTex_;
    }

    clearBlurredBackCache();

    const int sw = std::max(32, w / 2);
    const int sh = std::max(24, h / 2);
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, sw, sh, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) {
        return nullptr;
    }
    SDL_FillRect(surf, nullptr, 0);

    fillRectARGB(surf, 2, 2, sw - 4, sh - 4, SDL_Color{theme.dockTop.r, theme.dockTop.g, theme.dockTop.b, 200});
    fillRectARGB(surf, 10, 8, 4, sh - 16, soften ? softenColor(theme.accent, 0.8f) : theme.accent);

    TTF_Font* titleFont = uiFonts_[static_cast<int>(UiFontSlot::Small)];
    TTF_Font* valFont = uiFonts_[static_cast<int>(UiFontSlot::Heading)];
    if (titleFont) {
        SDL_Surface* ts = TTF_RenderUTF8_Blended(titleFont, titleTxt, theme.textPrimary);
        if (ts) {
            blitSurfaceRegionARGB(ts, nullptr, surf, 22, (sh - ts->h) / 2);
            SDL_FreeSurface(ts);
        }
    }
    if (valFont) {
        SDL_Surface* vs = TTF_RenderUTF8_Blended(valFont, valBuf, theme.accent);
        if (vs) {
            const int vx = std::max(22, sw - vs->w - 16);
            blitSurfaceRegionARGB(vs, nullptr, surf, vx, (sh - vs->h) / 2);
            SDL_FreeSurface(vs);
        }
    }

    blurSurfaceRGBA(surf, 5);

    blurredBackTex_ = SDL_CreateTextureFromSurface(renderer_, surf);
    SDL_FreeSurface(surf);
    if (!blurredBackTex_) {
        return nullptr;
    }
    SDL_SetTextureBlendMode(blurredBackTex_, SDL_BLENDMODE_BLEND);
    blurredBackKey_ = std::move(key);
    return blurredBackTex_;
}

void UiRenderer::renderStatusArea(const SDL_Rect& area, const AppConfig& cfg, const UiRenderState& state,
                                  const Theme& theme, const UiStrings& str, SDL_Color effectiveBg,
                                  uint8_t hudAlpha, uint8_t batAlpha) {
    const bool strictGuard = (cfg.burnInMode == 2);
    const int barY = area.y;

    if (hudAlpha > 4) {
        const char* awakeLabel = cfg.keepAwake ? str.awake : str.autoSleep;
        const int awakeW = std::max(68, measureTextWidth(UiFontSlot::Small, awakeLabel, theme.accent) + 24);

        int leftCursor = area.x;
        drawGlassPanel(leftCursor, barY, awakeW, 30, 15, theme.pillTop, theme.pillBot, theme.dockBorder, 100, hudAlpha);
        drawText(UiFontSlot::Small, awakeLabel, leftCursor + awakeW / 2, barY + 5,
                 cfg.keepAwake ? theme.accent : theme.textMuted, 1, hudAlpha);
        leftCursor += awakeW + 10;

        const std::string tagText = std::string(str.themeNames[cfg.themeIndex]) + " · " +
                                    getClockFontDisplayName(cfg.clockFontIndex, cfg.language, state.customFonts);
        const int pillW = std::max(120, measureTextWidth(UiFontSlot::Small, tagText, theme.textMuted) + 26);
        drawGlassPanel(leftCursor, barY, pillW, 30, 15, theme.pillTop, theme.pillBot, theme.dockBorder, 100, hudAlpha);
        drawText(UiFontSlot::Small, tagText, leftCursor + pillW / 2, barY + 5, theme.textMuted, 1, hudAlpha);
        leftCursor += pillW + 10;

        if (strictGuard) {
            const int gW = std::max(88, measureTextWidth(UiFontSlot::Small, str.strictGuard, theme.success) + 22);
            drawGlassPanel(leftCursor, barY, gW, 30, 15, theme.pillTop, theme.pillBot, theme.dockBorder, 100, hudAlpha);
            drawText(UiFontSlot::Small, str.strictGuard, leftCursor + gW / 2, barY + 5, theme.success, 1, hudAlpha);
        }

        const std::string dateStr = formatDateString(state.now, cfg.dateFormat, cfg.language)
                                  + " · " + str.weekdays[state.weekday % 7];
        drawText(UiFontSlot::Body, dateStr, area.x + area.w / 2, barY + 3, theme.textMuted, 1, hudAlpha);
    }

    if (batAlpha > 4) {
        char batBuf[16];
        if (state.power.valid) {
            std::snprintf(batBuf, sizeof(batBuf), "%u%%", state.power.batteryPercent);
        } else {
            std::snprintf(batBuf, sizeof(batBuf), "--%%");
        }
        const SDL_Color batColor = state.power.isCharging ? theme.success : theme.textPrimary;
        const int batTextW = measureTextWidth(UiFontSlot::Small, batBuf, batColor);

        int cursorRight = area.x + area.w;
        if (state.power.valid && state.power.isCharging) {
            const int boltW = 14, boltH = 19;
            drawLightningBolt(cursorRight - boltW, barY + 5, boltW, boltH, mulAlpha(theme.success, batAlpha));
            cursorRight -= (boltW + 8);
        }

        drawText(UiFontSlot::Small, batBuf, cursorRight, barY + 5, batColor, 2, batAlpha);

        const int iconX = cursorRight - batTextW - 50;
        drawBatteryIcon(iconX, barY + 5, state.power.batteryPercent, state.power.isCharging, theme, effectiveBg, batAlpha);

        if (hudAlpha > 4) {
            char modeBuf[48];
            if (state.isHandheld) {
                const int bPct = static_cast<int>(std::round(state.brightness * 100.0f));
                std::snprintf(modeBuf, sizeof(modeBuf), str.brightnessFmt, bPct);
            } else {
                std::snprintf(modeBuf, sizeof(modeBuf), "%s", str.docked);
            }
            drawText(UiFontSlot::Small, modeBuf, iconX - 16, barY + 5, theme.textMuted, 2, hudAlpha);
        }
    }
}

void UiRenderer::renderLongTermCardContent(const SDL_Rect& r, const AppConfig& cfg, const UiRenderState& state,
                                           const Theme& theme, const UiStrings& str, bool soften, uint8_t alphaMod,
                                           bool showStackHint, bool hasBothCards) {
    drawGlassPanel(r.x, r.y, r.w, r.h, 18, theme.dockTop, theme.dockBot, theme.dockBorder, soften ? 70 : 135, alphaMod);
    const SDL_Color barCol = soften ? softenColor(theme.accent, 0.85f) : theme.accent;
    const int centerY = r.y + r.h / 2;
    drawFilledRoundedRect(r.x + 22, centerY - 38, 5, 76, 3, mulAlpha(barCol, alphaMod));

    drawText(UiFontSlot::DockTitle, cfg.targetTitle, r.x + 44, centerY - 30,
             soften ? softenColor(theme.textPrimary, 0.85f) : theme.textPrimary, 0, alphaMod);

    const std::string targetStr = std::string(str.targetTimeLabel) + "  "
                                + formatTargetDateTime(cfg.targetDate, cfg.dateFormat, cfg.language);
    drawText(UiFontSlot::Body, targetStr, r.x + 44, centerY + 8, theme.textMuted, 0, alphaMod);

    char dBuf[16], hBuf[8], mBuf[8], sBuf[8];
    std::snprintf(dBuf, sizeof(dBuf), "%d", state.countdown.days);
    std::snprintf(hBuf, sizeof(hBuf), "%02d", state.countdown.hours);
    std::snprintf(mBuf, sizeof(mBuf), "%02d", state.countdown.minutes);
    std::snprintf(sBuf, sizeof(sBuf), "%02d", state.countdown.seconds);

    const SDL_Color numCol = soften ? softenColor(theme.textPrimary, 0.85f) : theme.textPrimary;
    struct Segment {
        UiFontSlot slot;
        const char* text;
        SDL_Color color;
        int gapBefore;
    };
    const Segment segs[8] = {
        {UiFontSlot::CountdownDays,   dBuf,         barCol,          0},
        {UiFontSlot::Body,            str.unitDay,  theme.textMuted, 6},
        {UiFontSlot::CountdownDigits, hBuf,         numCol,          20},
        {UiFontSlot::Body,            str.unitHour, theme.textMuted, 4},
        {UiFontSlot::CountdownDigits, mBuf,         numCol,          16},
        {UiFontSlot::Body,            str.unitMin,  theme.textMuted, 4},
        {UiFontSlot::CountdownDigits, sBuf,         numCol,          16},
        {UiFontSlot::Body,            str.unitSec,  theme.textMuted, 4}
    };

    int totalSegW = 0;
    const CachedTexture* segTex[8] = {};
    for (int i = 0; i < 8; ++i) {
        segTex[i] = getOrCreateText(segs[i].slot, segs[i].text, segs[i].color);
        totalSegW += segs[i].gapBefore + (segTex[i] ? segTex[i]->w : 0);
    }

    int rightEdge = r.x + r.w - 30;
    if (showStackHint && hasBothCards) {
        const int bw = drawSwitchButtonGlyph(SwitchBtn::ZL, rightEdge - 78, centerY - 11, theme.textMuted, theme.accent, alphaMod);
        drawText(UiFontSlot::Small, str.hintSwitch, rightEdge - 78 + bw + 6, centerY - 9, theme.textMuted, 0, alphaMod);
        rightEdge -= 94;
    }

    // Center the countdown readout baseline cleanly around centerY
    const int baselineY = centerY + 14;
    int curX = rightEdge - totalSegW;
    for (int i = 0; i < 8; ++i) {
        curX += segs[i].gapBefore;
        const int ascent = getFontAscent(segs[i].slot);
        drawText(segs[i].slot, segs[i].text, curX, baselineY - ascent, segs[i].color, 0, alphaMod);
        curX += segTex[i] ? segTex[i]->w : 0;
    }
}

void UiRenderer::renderShortTimerCardContent(const SDL_Rect& r, const ShortTimerState& timerData,
                                             const Theme& theme, const UiStrings& str, bool soften, uint8_t alphaMod,
                                             bool showStackHint, bool hasBothCards) {
    const SDL_Color borderCol = timerData.finished ? theme.success : theme.dockBorder;
    drawGlassPanel(r.x, r.y, r.w, r.h, 18, theme.dockTop, theme.dockBot, borderCol, soften ? 75 : 140, alphaMod);

    // Compute exact vertical midline above the bottom progress bar
    const int bodyH = r.h - 12;
    const int centerY = r.y + bodyH / 2;

    const SDL_Color barCol = timerData.finished ? theme.success : theme.accent;
    drawFilledRoundedRect(r.x + 22, centerY - 38, 5, 76, 3, mulAlpha(barCol, alphaMod));

    const char* badgeTxt = timerData.finished
        ? str.timerDoneBadge
        : (timerData.running ? str.timerRunningBadge : str.timerPausedBadge);
    const SDL_Color badgeCol = timerData.finished
        ? theme.success
        : (timerData.running ? theme.accent : theme.textMuted);

    const int64_t totSec = std::max<int64_t>(0, timerData.totalMs / 1000LL);
    const int64_t remSec = std::max<int64_t>(0, (timerData.remainingMs + 999LL) / 1000LL);

    char remBuf[32];
    if (remSec >= 3600 || totSec >= 3600) {
        std::snprintf(remBuf, sizeof(remBuf), "%02lld:%02lld:%02lld",
                      static_cast<long long>(remSec / 3600),
                      static_cast<long long>((remSec % 3600) / 60),
                      static_cast<long long>(remSec % 60));
    } else {
        std::snprintf(remBuf, sizeof(remBuf), "%02lld:%02lld",
                      static_cast<long long>(remSec / 60),
                      static_cast<long long>(remSec % 60));
    }

    drawText(UiFontSlot::DockTitle, str.timerDockTitle, r.x + 44, centerY - 30,
             soften ? softenColor(theme.textPrimary, 0.85f) : theme.textPrimary, 0, alphaMod);
    const int titleW = measureTextWidth(UiFontSlot::DockTitle, str.timerDockTitle, theme.textPrimary);
    const int badgeW = std::max(72, measureTextWidth(UiFontSlot::Small, badgeTxt, badgeCol) + 22);
    drawGlassPanel(r.x + 56 + titleW, centerY - 26, badgeW, 28, 14, theme.pillTop, theme.pillBot, badgeCol, 80, alphaMod);
    drawText(UiFontSlot::Small, badgeTxt, r.x + 56 + titleW + badgeW / 2, centerY - 23, badgeCol, 1, alphaMod);

    char totBuf[32];
    if (totSec >= 3600) {
        std::snprintf(totBuf, sizeof(totBuf), "%02lld:%02lld:%02lld",
                      static_cast<long long>(totSec / 3600),
                      static_cast<long long>((totSec % 3600) / 60),
                      static_cast<long long>(totSec % 60));
    } else {
        std::snprintf(totBuf, sizeof(totBuf), "%02lld:%02lld",
                      static_cast<long long>(totSec / 60),
                      static_cast<long long>(totSec % 60));
    }
    drawText(UiFontSlot::Body, std::string(str.targetTimeLabel) + "  " + totBuf, r.x + 44, centerY + 10, theme.textMuted, 0, alphaMod);

    // Dead-center large countdown readout horizontally and vertically inside the dock
    const int capOffset = static_cast<int>(std::round(static_cast<float>(getFontAscent(UiFontSlot::CountdownDays)) * 0.58f));
    drawText(UiFontSlot::CountdownDays, remBuf, r.x + r.w / 2, centerY - capOffset, barCol, 1, alphaMod);

    if (showStackHint) {
        int rightEdge = r.x + r.w - 30;
        const int bwM = drawSwitchButtonGlyph(SwitchBtn::Minus, rightEdge - 66, centerY - 11, theme.textMuted, theme.accent, alphaMod);
        drawText(UiFontSlot::Small, str.hintStop, rightEdge - 66 + bwM + 6, centerY - 9, theme.textMuted, 0, alphaMod);
        rightEdge -= 78;
        if (hasBothCards) {
            const int bwZ = drawSwitchButtonGlyph(SwitchBtn::ZL, rightEdge - 78, centerY - 11, theme.textMuted, theme.accent, alphaMod);
            drawText(UiFontSlot::Small, str.hintSwitch, rightEdge - 78 + bwZ + 6, centerY - 9, theme.textMuted, 0, alphaMod);
        }
    }

    const int pbX = r.x + 22;
    const int pbY = r.y + r.h - 14;
    const int pbW = r.w - 44;
    const float ratio = (timerData.totalMs > 0)
        ? std::clamp(static_cast<float>(timerData.remainingMs) / static_cast<float>(timerData.totalMs), 0.0f, 1.0f)
        : 0.0f;
    drawFilledRoundedRect(pbX, pbY, pbW, 5, 2, SDL_Color{theme.dockBorder.r, theme.dockBorder.g, theme.dockBorder.b, static_cast<uint8_t>((160 * alphaMod) / 255)});
    const int fillW = static_cast<int>(std::round(static_cast<float>(pbW) * ratio));
    if (fillW > 0) {
        drawFilledRoundedRect(pbX, pbY, std::max(5, fillW), 5, 2, mulAlpha(barCol, alphaMod));
    }
}

void UiRenderer::renderStackedDock(const SDL_Rect& area, const AppConfig& cfg, const UiRenderState& state,
                                   const Theme& theme, const UiStrings& str, bool soften) {
    const bool longActive = cfg.countdownEnabled && !state.countdown.expired;
    const bool shortActive = state.timer.active;
    const bool shortTransitioning = (shortActive && shortDockAnim_ < 0.99f) || (!shortActive && shortDockAnim_ > 0.01f);

    if (!longActive && !shortActive && !shortTransitioning) {
        return;
    }

    // Smooth Entrance AND Dismiss Slide/Fade Transition for Short Timer Dock
    if (shortTransitioning) {
        const float vis = easeOutCubic(shortDockAnim_);
        const uint8_t fadeA = static_cast<uint8_t>(std::clamp(std::round(255.0f * vis), 0.0f, 255.0f));
        const int insetX = static_cast<int>(std::round(static_cast<float>(area.w) * 0.032f * vis));

        if (longActive) {
            const SDL_Rect ltRect{
                area.x + insetX,
                area.y - static_cast<int>(std::round(18.0f * vis)),
                area.w - insetX * 2,
                area.h
            };
            renderLongTermCardContent(ltRect, cfg, state, theme, str, soften, 255, false, false);
        }

        const SDL_Rect movingShort{
            area.x,
            area.y + static_cast<int>(std::round((1.0f - vis) * 34.0f)),
            area.w,
            area.h
        };
        const ShortTimerState& snap = shortActive ? state.timer : lastShortTimerSnapshot_;
        renderShortTimerCardContent(movingShort, snap, theme, str, soften, fadeA, shortActive, longActive);
        return;
    }

    if (longActive && !shortActive) {
        renderLongTermCardContent(area, cfg, state, theme, str, soften, 255, false, false);
        return;
    }
    if (shortActive && !longActive) {
        renderShortTimerCardContent(area, state.timer, theme, str, soften, 255, true, false);
        return;
    }

    // Both active: Front/Back Frosted Stack with blurred back card peeking behind
    const bool shortFront = (dockBlend_ >= 0.5f);
    const float animDist = std::fabs(dockBlend_ - 0.5f) * 2.0f;
    const float lift = 1.0f - animDist;

    const int peekH = 18;
    const int backInsetX = static_cast<int>(std::round(static_cast<float>(area.w) * 0.032f));
    const SDL_Rect backRect{
        area.x + backInsetX,
        area.y - peekH + static_cast<int>(std::round(lift * 16.0f)),
        area.w - backInsetX * 2,
        area.h
    };
    const SDL_Rect frontRect{
        area.x,
        area.y + static_cast<int>(std::round(lift * 10.0f)),
        area.w,
        area.h
    };

    const bool backIsShort = !shortFront;
    SDL_Texture* blurredTex = getOrCreateBlurredBackCard(backRect.w, backRect.h, backIsShort, cfg, state, theme, str, soften);
    if (blurredTex) {
        SDL_SetTextureAlphaMod(blurredTex, 210);
        SDL_RenderCopy(renderer_, blurredTex, nullptr, &backRect);
        SDL_SetTextureAlphaMod(blurredTex, 255);
    }
    drawGlassPanel(backRect.x, backRect.y, backRect.w, backRect.h, 18,
                   theme.dockTop, theme.dockBot, theme.dockBorder, 90, 175);

    drawFilledRoundedRect(frontRect.x + 4, frontRect.y - 4, frontRect.w - 8, frontRect.h + 8, 20, SDL_Color{0, 0, 0, 72});

    if (shortFront) {
        renderShortTimerCardContent(frontRect, state.timer, theme, str, soften, 255, true, true);
    } else {
        renderLongTermCardContent(frontRect, cfg, state, theme, str, soften, 255, true, true);
    }

    const int dotBaseX = frontRect.x + frontRect.w - 22;
    const int dotY = frontRect.y + 12;
    drawFilledRoundedRect(dotBaseX, dotY, 6, 6, 3, shortFront ? theme.accent : theme.textMuted);
    drawFilledRoundedRect(dotBaseX - 10, dotY, 6, 6, 3, shortFront ? theme.textMuted : theme.accent);
}

void UiRenderer::renderBottomHints(int y, int ox, bool longTermActive, bool shortTimerActive,
                                   const Theme& theme, const UiStrings& str, uint8_t alphaMod) {
    if (alphaMod <= 4) {
        return;
    }

    HintSpec items[9];
    int n = 0;
    items[n++] = {SwitchBtn::A, false, SwitchBtn::A, str.hintSettings};
    items[n++] = {SwitchBtn::X, false, SwitchBtn::X, str.hintTheme};
    items[n++] = {SwitchBtn::B, false, SwitchBtn::B, str.hintFont};
    items[n++] = {SwitchBtn::Y, false, SwitchBtn::Y, str.hintMinimal};
    items[n++] = {SwitchBtn::L, true,  SwitchBtn::R, str.hintBright};
    items[n++] = {SwitchBtn::ZR, false, SwitchBtn::ZR, str.hintTimer};
    if (shortTimerActive && longTermActive) {
        items[n++] = {SwitchBtn::ZL, false, SwitchBtn::ZL, str.hintSwitch};
    }
    if (shortTimerActive) {
        items[n++] = {SwitchBtn::Minus, false, SwitchBtn::Minus, str.hintStop};
    }
    items[n++] = {SwitchBtn::Plus, false, SwitchBtn::Plus, str.hintExit};

    drawHintRow(kScreenW / 2 + ox, y, items, n, theme.textMuted, theme.accent, alphaMod, (n >= 8) ? 14 : 20);
}

void UiRenderer::renderBrightnessHud(const UiRenderState& state, const Theme& theme, const UiStrings& str) {
    if (briHudAnim_ <= 0.01f) {
        return;
    }
    const float vis = easeOutCubic(briHudAnim_);
    const uint8_t alphaMod = static_cast<uint8_t>(std::clamp(std::round(255.0f * vis), 0.0f, 255.0f));
    const int bw = 264;
    const int bh = 50;
    const int bx = (kScreenW - bw) / 2;
    const int by = 76 - static_cast<int>(std::round(14.0f * (1.0f - vis)));

    drawGlassPanel(bx, by, bw, bh, 15, theme.pillTop, theme.pillBot, theme.accent, 130, alphaMod);

    char bBuf[48];
    const int bPct = static_cast<int>(std::round(briDisplayVal_ * 100.0f));
    std::snprintf(bBuf, sizeof(bBuf), str.brightnessFmt, bPct);
    drawText(UiFontSlot::Small, bBuf, bx + 18, by + 9, theme.textPrimary, 0, alphaMod);

    const int pbX = bx + 18;
    const int pbY = by + 34;
    const int pbW = bw - 36;
    drawFilledRoundedRect(pbX, pbY, pbW, 5, 2, SDL_Color{theme.dockBorder.r, theme.dockBorder.g, theme.dockBorder.b, static_cast<uint8_t>((160 * alphaMod) / 255)});
    const int fillW = static_cast<int>(std::round(static_cast<float>(pbW) * std::clamp(briDisplayVal_, 0.0f, 1.0f)));
    if (fillW > 0) {
        drawFilledRoundedRect(pbX, pbY, std::max(5, fillW), 5, 2, mulAlpha(theme.accent, alphaMod));
    }
}

void UiRenderer::renderToast(const UiRenderState& state, const Theme& theme, uint32_t nowMs) {
    if (state.toastText.empty() || nowMs >= state.toastExpireTick) {
        return;
    }

    const float inRaw = static_cast<float>(nowMs - state.toastStartTick) / 180.0f;
    const float outRaw = static_cast<float>(state.toastExpireTick - nowMs) / 220.0f;
    const float vis = std::min(easeOutCubic(inRaw), easeOutCubic(outRaw));
    if (vis <= 0.01f) {
        return;
    }

    const CachedTexture* t = getOrCreateText(UiFontSlot::Small, state.toastText, theme.textPrimary);
    const int tw = (t ? t->w : 180) + 44;
    const int tx = (kScreenW - tw) / 2;
    const int ty = 636 - static_cast<int>(std::round(12.0f * vis));
    const uint8_t alphaMod = static_cast<uint8_t>(std::clamp(std::round(255.0f * vis), 0.0f, 255.0f));

    drawGlassPanel(tx, ty, tw, 34, 17, theme.pillTop, theme.pillBot, theme.accent, 130, alphaMod);
    drawText(UiFontSlot::Small, state.toastText, kScreenW / 2, ty + 6, theme.textPrimary, 1, alphaMod);
}

void UiRenderer::render(const AppConfig& cfg, const UiRenderState& state) {
    const Theme& theme = getTheme(cfg.themeIndex);
    const UiStrings& str = getStrings(cfg.language);

    if (loadedClockFont_ != cfg.clockFontIndex) {
        loadClockFont(cfg.clockFontIndex, state.customFonts);
    }

    const uint32_t nowMs = SDL_GetTicks();
    const float dtSec = std::clamp(static_cast<float>(nowMs - lastRenderTick_) / 1000.0f, 0.001f, 0.1f);
    lastRenderTick_ = nowMs;

    const bool strictGuard = (cfg.burnInMode == 2);

    if (lastCatForItemAnim_ != state.settingsCategory) {
        lastCatForItemAnim_ = state.settingsCategory;
        itemHighlightAnim_ = static_cast<float>(state.settingsItem);
        catSlideAnim_ = 0.0f;
    } else {
        itemHighlightAnim_ = smoothStepApproach(itemHighlightAnim_, static_cast<float>(state.settingsItem), dtSec, 18.0f);
        catSlideAnim_ = smoothStepApproach(catSlideAnim_, 1.0f, dtSec, 14.0f);
    }

    if (state.timer.active) {
        lastShortTimerSnapshot_ = state.timer;
    }
    shortDockAnim_ = smoothStepApproach(shortDockAnim_, state.timer.active ? 1.0f : 0.0f, dtSec, 10.5f);

    modalAnim_ = smoothStepApproach(modalAnim_, state.settingsOpen ? 1.0f : 0.0f, dtSec, 13.0f);
    timerModalAnim_ = smoothStepApproach(timerModalAnim_, state.timerOpen ? 1.0f : 0.0f, dtSec, 13.0f);
    catHighlightAnim_ = smoothStepApproach(catHighlightAnim_, static_cast<float>(state.settingsCategory), dtSec, 18.0f);
    dockBlend_ = smoothStepApproach(dockBlend_, (state.timer.dockFrontCard != 0) ? 1.0f : 0.0f, dtSec, 11.0f);
    timerCursorAnim_ = smoothStepApproach(timerCursorAnim_, static_cast<float>(state.timerCursor), dtSec, 18.0f);
    timerPresetAnim_ = smoothStepApproach(timerPresetAnim_, static_cast<float>(state.timer.presetIdx), dtSec, 18.0f);
    timerUnitAnim_ = smoothStepApproach(timerUnitAnim_, static_cast<float>(state.timer.timerUnit), dtSec, 18.0f);

    const bool hideStaticHud = cfg.minimalHud || (strictGuard && state.strictIdleHideHud);
    hudAnim_ = smoothStepApproach(hudAnim_, hideStaticHud ? 0.0f : 1.0f, dtSec, 10.0f);
    const bool wantBriHud = (nowMs < state.briHudExpireTick);
    briHudAnim_ = smoothStepApproach(briHudAnim_, wantBriHud ? 1.0f : 0.0f, dtSec, wantBriHud ? 14.0f : 8.5f);
    briDisplayVal_ = smoothStepApproach(briDisplayVal_, state.brightness, dtSec, 18.0f);

    const float targetOx = (cfg.burnInMode > 0) ? static_cast<float>(state.offsetX) : 0.0f;
    const float targetOy = (cfg.burnInMode > 0) ? static_cast<float>(state.offsetY) : 0.0f;
    curOffsetX_ = smoothStepApproach(curOffsetX_, targetOx, dtSec, 4.0f);
    curOffsetY_ = smoothStepApproach(curOffsetY_, targetOy, dtSec, 4.0f);

    const int ox = static_cast<int>(std::round(curOffsetX_));
    const int oy = static_cast<int>(std::round(curOffsetY_));

    const bool longTermActive = cfg.countdownEnabled && !state.countdown.expired;
    const bool shortTimerActive = state.timer.active;
    const bool anyDock = longTermActive || shortTimerActive || (shortDockAnim_ > 0.01f);
    const int layoutPhase = strictGuard ? (state.strictLayoutPhase % 2) : 0;

    // 20-minute Up/Down Dynamic Dial transition (780ms easeInOutCubic)
    const int layoutKey = (layoutPhase * 4) + (cfg.showSeconds ? 2 : 0) + (anyDock ? 1 : 0);
    if (lastLayoutKey_ == -1) {
        targetLayout_ = computeDialLayout(layoutPhase, cfg.showSeconds, anyDock);
        prevLayout_ = targetLayout_;
        curLayout_ = targetLayout_;
        lastLayoutKey_ = layoutKey;
        layoutAnimating_ = false;
    } else if (layoutKey != lastLayoutKey_) {
        prevLayout_ = curLayout_;
        targetLayout_ = computeDialLayout(layoutPhase, cfg.showSeconds, anyDock);
        layoutAnimStartMs_ = nowMs;
        layoutAnimating_ = true;
        lastLayoutKey_ = layoutKey;
    }

    if (layoutAnimating_) {
        const float raw = static_cast<float>(nowMs - layoutAnimStartMs_) / static_cast<float>(kDialAnimDurationMs);
        if (raw >= 1.0f) {
            curLayout_ = targetLayout_;
            layoutAnimating_ = false;
        } else {
            const float eClock = easeInOutCubic(std::clamp(raw / 0.88f, 0.0f, 1.0f));
            const float eDock = easeInOutCubic(std::clamp((raw - 0.08f) / 0.86f, 0.0f, 1.0f));
            const float eStatus = easeInOutCubic(std::clamp((raw - 0.12f) / 0.86f, 0.0f, 1.0f));

            curLayout_.clockArea = lerpRect(prevLayout_.clockArea, targetLayout_.clockArea, eClock);
            curLayout_.cardW = lerpInt(prevLayout_.cardW, targetLayout_.cardW, eClock);
            curLayout_.cardH = lerpInt(prevLayout_.cardH, targetLayout_.cardH, eClock);
            curLayout_.gutter = lerpInt(prevLayout_.gutter, targetLayout_.gutter, eClock);
            curLayout_.dockArea = lerpRect(prevLayout_.dockArea, targetLayout_.dockArea, eDock);
            curLayout_.statusBar = lerpRect(prevLayout_.statusBar, targetLayout_.statusBar, eStatus);
            curLayout_.hintsY = lerpInt(prevLayout_.hintsY, targetLayout_.hintsY, eStatus);
        }
    } else {
        curLayout_ = targetLayout_;
    }

    const SDL_Color effectiveBg = strictGuard ? SDL_Color{0, 0, 0, 255} : theme.bg;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_, effectiveBg.r, effectiveBg.g, effectiveBg.b, 255);
    SDL_RenderClear(renderer_);

    const uint8_t hudAlpha = static_cast<uint8_t>(std::clamp(std::round(255.0f * hudAnim_), 0.0f, 255.0f));
    const uint8_t batAlpha = (strictGuard && state.strictIdleHideHud) ? 0 : 255;

    // 1. Status Area
    SDL_Rect statusR = curLayout_.statusBar;
    statusR.x += ox;
    statusR.y += oy;
    renderStatusArea(statusR, cfg, state, theme, str, effectiveBg, hudAlpha, batAlpha);

    // 2. Flip Clock Area
    int dispHour = state.now.hour;
    std::string ampm;
    if (!cfg.use24Hour) {
        ampm = (dispHour >= 12) ? "PM" : "AM";
        dispHour %= 12;
        if (dispHour == 0) {
            dispHour = 12;
        }
    }

    char hhBuf[8], mmBuf[8], ssBuf[8];
    std::snprintf(hhBuf, sizeof(hhBuf), "%02d", dispHour);
    std::snprintf(mmBuf, sizeof(mmBuf), "%02d", state.now.minute);
    std::snprintf(ssBuf, sizeof(ssBuf), "%02d", state.now.second);

    updateFlipSlot(0, hhBuf, nowMs);
    updateFlipSlot(1, mmBuf, nowMs);
    if (cfg.showSeconds) {
        updateFlipSlot(2, ssBuf, nowMs);
    }

    const bool colonLit = ((nowMs % 2000U) < 1000U);
    const uint8_t colonAlpha = colonLit ? 255 : 28;
    const SDL_Color mutedColon = {theme.textMuted.r, theme.textMuted.g, theme.textMuted.b, colonAlpha};
    const SDL_Color accentColon = {theme.accent.r, theme.accent.g, theme.accent.b, colonAlpha};

    const int clockX = std::clamp(curLayout_.clockArea.x + ox, 12, kScreenW - 12 - curLayout_.clockArea.w);
    const int clockY = curLayout_.clockArea.y + oy;
    const int cw = curLayout_.cardW;
    const int ch = curLayout_.cardH;
    const int cg = curLayout_.gutter;

    if (cfg.showSeconds) {
        const int x0 = clockX;
        const int x1 = x0 + cw + cg;
        const int x2 = x1 + cw + cg;
        drawAnimatedFlipCard(0, x0, clockY, cw, ch, cfg.clockFontIndex, theme, theme.digitHour, ampm, strictGuard, nowMs);
        drawColonDots(x0 + cw + cg / 2, clockY + ch / 2, 7, mutedColon);
        drawAnimatedFlipCard(1, x1, clockY, cw, ch, cfg.clockFontIndex, theme, theme.digitMin, "", strictGuard, nowMs);
        drawColonDots(x1 + cw + cg / 2, clockY + ch / 2, 7, accentColon);
        drawAnimatedFlipCard(2, x2, clockY, cw, ch, cfg.clockFontIndex, theme, theme.digitSec, "", strictGuard, nowMs);
    } else {
        const int x0 = clockX;
        const int x1 = x0 + cw + cg;
        drawAnimatedFlipCard(0, x0, clockY, cw, ch, cfg.clockFontIndex, theme, theme.digitHour, ampm, strictGuard, nowMs);
        drawColonDots(x0 + cw + cg / 2, clockY + ch / 2, 8, accentColon);
        drawAnimatedFlipCard(1, x1, clockY, cw, ch, cfg.clockFontIndex, theme, theme.digitMin, "", strictGuard, nowMs);
    }

    // 3. Stacked Frosted Dock
    if (anyDock && curLayout_.dockArea.h > 10) {
        SDL_Rect dockR = curLayout_.dockArea;
        dockR.x = std::clamp(dockR.x + ox, 16, kScreenW - 16 - dockR.w);
        dockR.y += oy;
        renderStackedDock(dockR, cfg, state, theme, str, strictGuard);
    }

    // 4. Bottom Physical Button Hints
    if (!state.settingsOpen && !state.timerOpen && hudAlpha > 4) {
        renderBottomHints(curLayout_.hintsY + oy, ox, longTermActive, shortTimerActive, theme, str, hudAlpha);
    }

    // 5. Floating Brightness HUD + Animated Toast
    renderBrightnessHud(state, theme, str);
    renderToast(state, theme, nowMs);

    // 6. Strict OLED Idle Dimming
    if (strictGuard && state.strictIdleDim > 0.005f && !state.settingsOpen && !state.timerOpen) {
        const uint8_t dimA = static_cast<uint8_t>(std::clamp(std::round(state.strictIdleDim * 255.0f), 0.0f, 190.0f));
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, dimA);
        SDL_Rect full{0, 0, kScreenW, kScreenH};
        SDL_RenderFillRect(renderer_, &full);
    }

    // 7. Modals
    if (modalAnim_ > 0.01f) {
        renderSettingsModal(cfg, state, theme);
    }
    if (timerModalAnim_ > 0.01f) {
        renderTimerModal(cfg, state, theme);
    }

    SDL_RenderPresent(renderer_);
}

void UiRenderer::renderSettingsModal(const AppConfig& cfg, const UiRenderState& state, const Theme& theme) {
    const float vis = easeOutCubic(modalAnim_);
    const uint8_t alphaMod = static_cast<uint8_t>(std::clamp(std::round(255.0f * vis), 0.0f, 255.0f));
    const AppConfig& d = state.settingsOpen ? state.draftConfig : cfg;
    const UiStrings& str = getStrings(d.language);

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, static_cast<uint8_t>(std::round(182.0f * vis)));
    SDL_Rect dim{0, 0, kScreenW, kScreenH};
    SDL_RenderFillRect(renderer_, &dim);

    // Shared modal geometry language with Quick Timer modal
    const int modalW = 860;
    const int modalH = 540;
    const int modalX = (kScreenW - modalW) / 2;
    const int modalY = (kScreenH - modalH) / 2 + static_cast<int>(std::round(24.0f * (1.0f - vis)));

    drawGlassPanel(modalX, modalY, modalW, modalH, 22, theme.dockTop, theme.dockBot, theme.dockBorder, 140, alphaMod);
    drawFilledRoundedRect(modalX + 36, modalY, modalW - 72, 3, 2, scaleAlpha(theme.accent, vis));

    const int sidebarW = 224;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, theme.dockBorder.r, theme.dockBorder.g, theme.dockBorder.b, alphaMod);
    SDL_RenderDrawLine(renderer_, modalX + sidebarW, modalY + 24, modalX + sidebarW, modalY + modalH - 56);

    drawText(UiFontSlot::Heading, str.settingsTitle, modalX + 36, modalY + 24, theme.textPrimary, 0, alphaMod);

    const int catStartY = modalY + 84;
    const int catRowH = 54;
    const int catHighlightY = catStartY + static_cast<int>(std::round(catHighlightAnim_ * static_cast<float>(catRowH)));
    const bool focusCat = (state.settingsDepth == 0);

    drawGlassPanel(modalX + 20, catHighlightY, sidebarW - 40, catRowH - 6, 14,
                   theme.cardTop, theme.cardBot, focusCat ? theme.accent : theme.dockBorder,
                   110, static_cast<uint8_t>(std::round((focusCat ? 255.0f : 185.0f) * vis)));
    drawFilledRoundedRect(modalX + 22, catHighlightY + 12, 4, catRowH - 30, 2,
                          scaleAlpha(theme.accent, focusCat ? vis : vis * 0.45f));

    for (int c = 0; c < kSettingsCategoryCount; ++c) {
        const int cy = catStartY + c * catRowH;
        const bool active = (c == state.settingsCategory);
        const SDL_Color col = active ? (focusCat ? theme.accent : theme.textPrimary) : theme.textMuted;
        drawText(UiFontSlot::Body, str.categoryNames[c], modalX + 38, cy + 12, col, 0, alphaMod);
    }

    const int slideOff = static_cast<int>(std::round((1.0f - easeOutCubic(catSlideAnim_)) * 14.0f));
    const int rightX = modalX + sidebarW + 28 + slideOff;
    const int rightW = modalW - sidebarW - 64;
    const int cat = state.settingsCategory;

    drawText(UiFontSlot::Heading, str.categoryNames[cat], rightX, modalY + 24, theme.textPrimary, 0, alphaMod);
    if (cat == 2) {
        const int hw = measureTextWidth(UiFontSlot::Small, str.swkbdHint, theme.textMuted);
        drawText(UiFontSlot::Small, str.swkbdHint, rightX + rightW, modalY + 29, theme.textMuted, 2, alphaMod);
        drawSwitchButtonGlyph(SwitchBtn::A, rightX + rightW - hw / 2 - 4, modalY + 27, theme.textMuted, theme.accent, alphaMod);
    }

    int itemStartY = modalY + 84;
    const int itemRowH = 48;

    if (cat == 1) {
        const int bannerY = modalY + 84;
        const int bannerH = 92;

        if (state.isOled && d.keepAwake && d.burnInMode == 0) {
            drawGlassPanel(rightX, bannerY, rightW, bannerH, 14,
                           SDL_Color{120, 24, 24, 180}, SDL_Color{85, 16, 16, 180}, theme.warning, 90, alphaMod);
            drawWarningTriangle(rightX + 18, bannerY + 16, 20, theme.warning, alphaMod);
            drawText(UiFontSlot::Body, str.oledDangerTitle, rightX + 48, bannerY + 13, theme.warning, 0, alphaMod);
            drawText(UiFontSlot::Small, str.oledDangerBody, rightX + 18, bannerY + 50,
                     SDL_Color{254, 215, 215, 255}, 0, alphaMod);
        } else if (state.isOled && d.keepAwake && state.isHandheld && state.brightness > 0.60f) {
            drawGlassPanel(rightX, bannerY, rightW, bannerH, 14,
                           theme.accentSoft, theme.dockBot, theme.accent, 90, alphaMod);
            drawWarningTriangle(rightX + 18, bannerY + 34, 20, theme.accent, alphaMod);
            drawText(UiFontSlot::Small, str.oledBrightCaution, rightX + 48, bannerY + 35, theme.accent, 0, alphaMod);
        } else {
            drawGlassPanel(rightX, bannerY, rightW, bannerH, 14,
                           theme.cardTop, theme.cardBot, theme.dockBorder, 90, alphaMod);
            drawText(UiFontSlot::Small,
                     state.isOled ? str.modelOledInfo : str.modelLcdInfo,
                     rightX + 20, bannerY + 35,
                     state.isOled ? theme.accent : theme.success, 0, alphaMod);
        }

        itemStartY = modalY + 194;
    }

    const int itemCount = getCategoryItemCount(cat);
    if (state.settingsDepth == 1) {
        const int hlY = itemStartY + static_cast<int>(std::round(itemHighlightAnim_ * static_cast<float>(itemRowH)));
        drawGlassPanel(rightX, hlY, rightW, itemRowH - 6, 12, theme.cardTop, theme.cardBot, theme.accent, 110, alphaMod);
    }

    char valBuf[128];
    for (int i = 0; i < itemCount; ++i) {
        const int ry = itemStartY + i * itemRowH;
        const bool selected = (state.settingsDepth == 1 && i == state.settingsItem);
        const char* label = "";

        if (cat == 0) {
            label = str.appearanceLabels[i];
            switch (i) {
                case 0: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", str.themeNames[d.themeIndex]); break;
                case 1: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", getClockFontDisplayName(d.clockFontIndex, d.language, state.customFonts).c_str()); break;
                case 2: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", str.dateFormatNames[d.dateFormat]); break;
                case 3: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.use24Hour ? str.h24Label : str.h12Label); break;
                case 4: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.showSeconds ? str.onLabel : str.offLabel); break;
            }
        } else if (cat == 1) {
            label = str.displayLabels[i];
            switch (i) {
                case 0: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.keepAwake ? str.onLabel : str.offLabel); break;
                case 1: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", str.burnInNames[d.burnInMode]); break;
            }
        } else if (cat == 2) {
            label = str.countdownLabels[i];
            switch (i) {
                case 0: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.countdownEnabled ? str.onLabel : str.offLabel); break;
                case 1: std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.targetTitle.c_str()); break;
                case 2: std::snprintf(valBuf, sizeof(valBuf), "<  %04d  >", d.targetDate.year); break;
                case 3: std::snprintf(valBuf, sizeof(valBuf), "<  %02d  >", d.targetDate.month); break;
                case 4: std::snprintf(valBuf, sizeof(valBuf), "<  %02d  >", d.targetDate.day); break;
                case 5: std::snprintf(valBuf, sizeof(valBuf), "<  %02d:%02d  >", d.targetDate.hour, d.targetDate.minute); break;
            }
        } else {
            label = str.generalLabels[i];
            std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", str.langName);
        }

        const SDL_Color labelColor = selected ? theme.textPrimary : theme.textMuted;
        const SDL_Color valColor = selected ? theme.accent : theme.textPrimary;
        drawText(UiFontSlot::Body, label, rightX + 18, ry + 10, labelColor, 0, alphaMod);
        drawText(UiFontSlot::Body, valBuf, rightX + rightW - 18, ry + 10, valColor, 2, alphaMod);
    }

    if (cat == 3) {
        const int cardY = modalY + 158;
        const int cardH = 160;
        drawGlassPanel(rightX, cardY, rightW, cardH, 14, theme.cardTop, theme.cardBot, theme.dockBorder, 100, alphaMod);
        drawText(UiFontSlot::Body, str.aboutVersion, rightX + 20, cardY + 24, theme.textPrimary, 0, alphaMod);
        drawText(UiFontSlot::Small, state.isOled ? str.modelOledInfo : str.modelLcdInfo,
                 rightX + 20, cardY + 68, state.isOled ? theme.accent : theme.success, 0, alphaMod);
        drawText(UiFontSlot::Small, str.aboutConfigPath, rightX + 20, cardY + 108, theme.textMuted, 0, alphaMod);
    }

    if (focusCat) {
        const HintSpec catHints[3] = {
            {SwitchBtn::DpadUD, false, SwitchBtn::DpadUD, str.hintNav},
            {SwitchBtn::A,      false, SwitchBtn::A,      str.hintEnter},
            {SwitchBtn::B,      false, SwitchBtn::B,      str.hintSaveClose}
        };
        drawHintRow(modalX + modalW / 2, modalY + modalH - 40, catHints, 3, theme.textMuted, theme.accent, alphaMod, 26);
    } else {
        const HintSpec itemHints[4] = {
            {SwitchBtn::DpadUD, false, SwitchBtn::DpadUD, str.hintNav},
            {SwitchBtn::DpadLR, false, SwitchBtn::DpadLR, str.hintAdjust},
            {SwitchBtn::A,      false, SwitchBtn::A,      str.hintEditSave},
            {SwitchBtn::B,      false, SwitchBtn::B,      str.hintBack}
        };
        drawHintRow(modalX + modalW / 2, modalY + modalH - 40, itemHints, 4, theme.textMuted, theme.accent, alphaMod, 24);
    }
}

void UiRenderer::renderTimerModal(const AppConfig& cfg, const UiRenderState& state, const Theme& theme) {
    const float vis = easeOutCubic(timerModalAnim_);
    const uint8_t alphaMod = static_cast<uint8_t>(std::clamp(std::round(255.0f * vis), 0.0f, 255.0f));
    const UiStrings& str = getStrings(cfg.language);

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, static_cast<uint8_t>(std::round(182.0f * vis)));
    SDL_Rect dim{0, 0, kScreenW, kScreenH};
    SDL_RenderFillRect(renderer_, &dim);

    // Unified visual geometry matching Settings Modal
    const int modalW = 760;
    const int modalH = 468;
    const int modalX = (kScreenW - modalW) / 2;
    const int modalY = (kScreenH - modalH) / 2 + static_cast<int>(std::round(24.0f * (1.0f - vis)));
    const int innerX = modalX + 36;
    const int innerW = modalW - 72; // 688

    drawGlassPanel(modalX, modalY, modalW, modalH, 22, theme.dockTop, theme.dockBot, theme.dockBorder, 140, alphaMod);
    drawFilledRoundedRect(modalX + 36, modalY, modalW - 72, 3, 2, scaleAlpha(theme.accent, vis));

    drawText(UiFontSlot::Heading, str.timerTitle, innerX, modalY + 24, theme.textPrimary, 0, alphaMod);

    const char* statusTxt = state.timer.active
        ? (state.timer.finished ? str.timerDoneBadge : (state.timer.running ? str.timerRunningBadge : str.timerPausedBadge))
        : nullptr;
    if (statusTxt) {
        drawText(UiFontSlot::Small, statusTxt, innerX + innerW, modalY + 29, theme.accent, 2, alphaMod);
    } else {
        const HintSpec unitHint[1] = {{SwitchBtn::L, true, SwitchBtn::R, str.hintUnit}};
        drawHintRow(innerX + innerW - 58, modalY + 26, unitHint, 1, theme.textMuted, theme.accent, alphaMod, 10);
    }

    // Row 0: Generous Hero Well with `00 时   15 分   00 秒` (no bottom labels, no colons)
    const int heroY = modalY + 76;
    const int heroH = 136;
    const bool row0Active = (state.timerCursor == 0);
    drawGlassPanel(innerX, heroY, innerW, heroH, 16, theme.cardTop, theme.cardBot,
                   row0Active ? theme.accent : theme.dockBorder, 120, alphaMod);

    char segText[3][8];
    std::snprintf(segText[0], sizeof(segText[0]), "%02d", state.timer.draftHours);
    std::snprintf(segText[1], sizeof(segText[1]), "%02d", state.timer.draftMinutes);
    std::snprintf(segText[2], sizeof(segText[2]), "%02d", state.timer.draftSeconds);
    const char* units[3] = {str.unitHour, str.unitMin, str.unitSec};

    const int centerX = modalX + modalW / 2;
    const int segCenters[3] = {centerX - 208, centerX - 10, centerX + 188};
    const int segW = 114;
    if (row0Active) {
        const int hlX = segCenters[0] + static_cast<int>(std::round(timerUnitAnim_ * 198.0f)) - segW / 2;
        drawGlassPanel(hlX, heroY + 20, segW, heroH - 40, 14, theme.pillTop, theme.pillBot, theme.accent, 90, alphaMod);
        drawFilledRoundedRect(hlX + 24, heroY + heroH - 25, segW - 48, 3, 2, mulAlpha(theme.accent, alphaMod));
    }

    for (int s = 0; s < 3; ++s) {
        const bool selUnit = row0Active && (state.timer.timerUnit == s);
        const SDL_Color col = selUnit ? theme.accent : theme.textPrimary;
        const CachedTexture* numTex = getOrCreateText(UiFontSlot::TimerHero, segText[s], col);
        const int numY = heroY + (heroH - (numTex ? numTex->h : 76)) / 2;
        drawText(UiFontSlot::TimerHero, segText[s], segCenters[s], numY, col, 1, alphaMod);
        drawText(UiFontSlot::Body, units[s], segCenters[s] + 66, heroY + heroH / 2 + 6,
                 selUnit ? theme.accent : theme.textMuted, 0, alphaMod);
    }

    // Row 1: 6 equal preset boxes across full inner width
    const int presetY = modalY + 234;
    const int presetH = 56;
    const int gap = 10;
    const int pillW = (innerW - gap * (kTimerPresetCount - 1)) / kTimerPresetCount;
    const bool row1Active = (state.timerCursor == 1);

    for (int p = 0; p < kTimerPresetCount; ++p) {
        const int px = innerX + p * (pillW + gap);
        const bool pSel = (p == state.timer.presetIdx);
        drawGlassPanel(px, presetY, pillW, presetH, 14, theme.pillTop, theme.pillBot,
                       (pSel && row1Active) ? theme.accent : (pSel ? theme.textPrimary : theme.dockBorder), 100, alphaMod);
        drawText(UiFontSlot::Heading, getTimerPresetLabel(p), px + pillW / 2, presetY + 13,
                 pSel ? theme.accent : theme.textPrimary, 1, alphaMod);
    }
    if (row1Active) {
        const int glX = innerX + static_cast<int>(std::round(timerPresetAnim_ * static_cast<float>(pillW + gap)));
        drawFilledRoundedRect(glX + 18, presetY + presetH - 7, pillW - 36, 3, 2, mulAlpha(theme.accent, alphaMod));
    }

    // Row 2: Full-width Sound Bar
    const int soundY = modalY + 312;
    const int soundH = 54;
    const bool row2Active = (state.timerCursor == 2);
    drawGlassPanel(innerX, soundY, innerW, soundH, 14, theme.pillTop, theme.pillBot,
                   row2Active ? theme.accent : theme.dockBorder, 100, alphaMod);
    drawText(UiFontSlot::Body, str.timerSoundLabel, innerX + 24, soundY + 15,
             row2Active ? theme.textPrimary : theme.textMuted, 0, alphaMod);

    char soundBuf[64];
    std::snprintf(soundBuf, sizeof(soundBuf), "<  %s  >", str.timerSoundNames[cfg.timerSound]);
    drawText(UiFontSlot::Body, soundBuf, innerX + innerW / 2, soundY + 15,
             row2Active ? theme.accent : theme.textPrimary, 1, alphaMod);

    const HintSpec testHint[1] = {{SwitchBtn::X, false, SwitchBtn::X, str.hintPreview}};
    drawHintRow(innerX + innerW - 64, soundY + 16, testHint, 1, theme.textMuted, theme.accent, alphaMod, 10);

    if (state.timer.active && state.timer.totalMs > 0) {
        const float ratio = std::clamp(static_cast<float>(state.timer.remainingMs) / static_cast<float>(state.timer.totalMs), 0.0f, 1.0f);
        const int pbW = static_cast<int>(std::round(static_cast<float>(innerW - 16) * ratio));
        drawFilledRoundedRect(innerX + 8, soundY + soundH + 10, innerW - 16, 4, 2, SDL_Color{theme.dockBorder.r, theme.dockBorder.g, theme.dockBorder.b, static_cast<uint8_t>((150 * alphaMod) / 255)});
        if (pbW > 0) {
            drawFilledRoundedRect(innerX + 8, soundY + soundH + 10, std::max(4, pbW), 4, 2, mulAlpha(theme.accent, alphaMod));
        }
    }

    // Unified Footer baseline
    const HintSpec timerHints[6] = {
        {SwitchBtn::DpadUD, false, SwitchBtn::DpadUD, str.hintNav},
        {SwitchBtn::DpadLR, false, SwitchBtn::DpadLR, str.hintAdjust},
        {SwitchBtn::L,      true,  SwitchBtn::R,      str.hintUnit},
        {SwitchBtn::A,      false, SwitchBtn::A,      str.hintStartPause},
        {SwitchBtn::Minus,  false, SwitchBtn::Minus,  str.hintStop},
        {SwitchBtn::B,      true,  SwitchBtn::ZR,     str.hintClose}
    };
    drawHintRow(modalX + modalW / 2, modalY + modalH - 40, timerHints, 6, theme.textMuted, theme.accent, alphaMod, 16);
}
