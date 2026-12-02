#include "renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kSafeX = 64;
constexpr int kSafeW = 1152;
constexpr int kSafeY = 36;
constexpr int kSafeBottom = 684;

constexpr uint32_t kFlipDurationMs = 420;
constexpr size_t kMaxTextCacheEntries = 128;
constexpr size_t kMaxCardCacheEntries = 72;
constexpr double kPi = 3.14159265358979323846;

uint32_t colorToKey(SDL_Color c) {
    return (static_cast<uint32_t>(c.r) << 24)
         | (static_cast<uint32_t>(c.g) << 16)
         | (static_cast<uint32_t>(c.b) << 8)
         | static_cast<uint32_t>(c.a);
}

float getFontScaleX(int fontIndex) {
    if (fontIndex == 0) return 0.90f;
    if (fontIndex == 1) return 0.94f;
    if (fontIndex == 2) return 1.00f;
    return 0.94f;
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

} // namespace

UiRenderer::~UiRenderer() {
    shutdown();
}

bool UiRenderer::init(SDL_Renderer* sdlRenderer, const void* sharedFontMem, int sharedFontSize,
                      int initialFontIndex, const std::vector<std::string>& customFonts) {
    renderer_ = sdlRenderer;
    sharedFontMem_ = sharedFontMem;
    sharedFontSize_ = sharedFontSize;

    if (!renderer_ || !sharedFontMem_ || sharedFontSize_ <= 0) {
        return false;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    constexpr int kSlotCount = static_cast<int>(UiFontSlot::Count);
    const int uiSizes[kSlotCount] = {62, 50, 36, 28, 24, 18};
    const int uiStyles[kSlotCount] = {
        TTF_STYLE_BOLD,
        TTF_STYLE_BOLD,
        TTF_STYLE_BOLD,
        TTF_STYLE_NORMAL,
        TTF_STYLE_NORMAL,
        TTF_STYLE_NORMAL
    };

    for (int i = 0; i < kSlotCount; ++i) {
        SDL_RWops* rw = SDL_RWFromConstMem(sharedFontMem_, sharedFontSize_);
        if (!rw) {
            shutdown();
            return false;
        }
        uiFonts_[i] = TTF_OpenFontRW(rw, 1, uiSizes[i]);
        if (!uiFonts_[i]) {
            shutdown();
            return false;
        }
        TTF_SetFontStyle(uiFonts_[i], uiStyles[i]);
    }

    if (!loadClockFont(initialFontIndex, customFonts)) {
        shutdown();
        return false;
    }

    return true;
}

void UiRenderer::shutdown() {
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

    loadedFontIndex_ = -1;
    renderer_ = nullptr;
}

bool UiRenderer::loadClockFont(int fontIndex, const std::vector<std::string>& customFonts) {
    if (!sharedFontMem_ || sharedFontSize_ <= 0) {
        return false;
    }
    if (loadedFontIndex_ == fontIndex && clockDigitFont_) {
        return true;
    }

    if (clockDigitFont_) {
        TTF_CloseFont(clockDigitFont_);
        clockDigitFont_ = nullptr;
    }
    clearCardCache();

    if (fontIndex == 1) {
        // Serif font: prefer SD card override, then bundled RomFS serif.ttf.
        std::string sdSerif = std::string(kCustomFontsDir) + "/serif.ttf";
        clockDigitFont_ = TTF_OpenFont(sdSerif.c_str(), 204);
        if (!clockDigitFont_) {
            clockDigitFont_ = TTF_OpenFont("romfs:/fonts/serif.ttf", 204);
        }
    } else if (fontIndex >= kBuiltInFontCount) {
        const int customIdx = fontIndex - kBuiltInFontCount;
        if (customIdx >= 0 && customIdx < static_cast<int>(customFonts.size())) {
            const std::string fullPath = std::string(kCustomFontsDir) + "/" + customFonts[static_cast<size_t>(customIdx)];
            clockDigitFont_ = TTF_OpenFont(fullPath.c_str(), 204);
        }
    }

    if (!clockDigitFont_) {
        SDL_RWops* rwMain = SDL_RWFromConstMem(sharedFontMem_, sharedFontSize_);
        if (!rwMain) {
            return false;
        }
        clockDigitFont_ = TTF_OpenFontRW(rwMain, 1, 212);
        if (!clockDigitFont_) {
            return false;
        }
        TTF_SetFontStyle(clockDigitFont_, (fontIndex == 0) ? TTF_STYLE_BOLD : TTF_STYLE_NORMAL);
    }

    loadedFontIndex_ = fontIndex;
    return true;
}

bool UiRenderer::isAnimating() const {
    return flipSlots_[0].animating || flipSlots_[1].animating || flipSlots_[2].animating;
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

    auto inserted = textCache_.emplace(std::move(key), CachedTexture{tex, w, h});
    return &inserted.first->second;
}

int UiRenderer::getFontAscent(UiFontSlot slot) const {
    TTF_Font* font = uiFonts_[static_cast<int>(slot)];
    return font ? TTF_FontAscent(font) : 0;
}

void UiRenderer::drawText(UiFontSlot slot, const std::string& text, int x, int y, SDL_Color color, int align) {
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

    SDL_Rect dst{drawX, y, cached->w, cached->h};
    SDL_RenderCopy(renderer_, cached->tex, nullptr, &dst);
}

void UiRenderer::drawFilledRoundedRect(int x, int y, int w, int h, int radius, SDL_Color color) {
    if (w <= 0 || h <= 0) {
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

void UiRenderer::drawRoundedRectOutline(int x, int y, int w, int h, int radius, SDL_Color color) {
    if (w <= 2 || h <= 2) {
        return;
    }
    const int r = std::min(radius, std::min(w / 2, h / 2));
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);

    SDL_RenderDrawLine(renderer_, x + r, y, x + w - 1 - r, y);
    SDL_RenderDrawLine(renderer_, x + r, y + h - 1, x + w - 1 - r, y + h - 1);
    SDL_RenderDrawLine(renderer_, x, y + r, x, y + h - 1 - r);
    SDL_RenderDrawLine(renderer_, x + w - 1, y + r, x + w - 1, y + h - 1 - r);

    for (int dy = 0; dy < r; ++dy) {
        const double dyCenter = static_cast<double>(r - dy) - 0.5;
        const int dx = static_cast<int>(std::floor(std::sqrt(std::max(0.0, static_cast<double>(r * r) - dyCenter * dyCenter))));
        const int leftX = x + r - dx;
        const int rightX = x + w - 1 - (r - dx);
        SDL_RenderDrawPoint(renderer_, leftX, y + dy);
        SDL_RenderDrawPoint(renderer_, rightX, y + dy);
        SDL_RenderDrawPoint(renderer_, leftX, y + h - 1 - dy);
        SDL_RenderDrawPoint(renderer_, rightX, y + h - 1 - dy);
    }
}

void UiRenderer::drawFilledPolygon(const SDL_Point* pts, int count, SDL_Color color) {
    if (!pts || count < 3) {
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

void UiRenderer::drawBatteryIcon(int x, int y, uint32_t pct, bool charging, const Theme& theme) {
    const int bodyW = 38;
    const int bodyH = 20;

    // Smooth rounded 2px outer shell
    drawFilledRoundedRect(x, y, bodyW, bodyH, 5, theme.textMuted);
    drawFilledRoundedRect(x + 2, y + 2, bodyW - 4, bodyH - 4, 3, theme.bg);

    // Rounded positive terminal nub
    drawFilledRoundedRect(x + bodyW + 1, y + 6, 3, 8, 1, theme.textMuted);

    SDL_Color fillCol = theme.textPrimary;
    if (charging) {
        fillCol = theme.success;
    } else if (pct <= 20) {
        fillCol = theme.warning;
    }

    const int innerMaxW = bodyW - 8;
    const int fillW = std::max(4, static_cast<int>((innerMaxW * std::min<uint32_t>(pct, 100U)) / 100U));
    drawFilledRoundedRect(x + 4, y + 4, fillW, bodyH - 8, 2, fillCol);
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

void UiRenderer::drawSevenSegPair(const std::string& value, int cardW, int cardH, const Theme& theme) {
    static const uint8_t kSegMask[10] = {
        0b0111111, // 0
        0b0000110, // 1
        0b1011011, // 2
        0b1001111, // 3
        0b1100110, // 4
        0b1101101, // 5
        0b1111101, // 6
        0b0000111, // 7
        0b1111111, // 8
        0b1101111  // 9
    };

    const int dW = static_cast<int>(cardW * 0.28) & ~1;
    const int dH = static_cast<int>(cardH * 0.60) & ~1;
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
            {ox + t,      startY,               dW - 2 * t, t},                 // A
            {ox + dW - t, startY + t,           t,          halfH - t - t / 2}, // B
            {ox + dW - t, startY + halfH + t/2, t,          halfH - t - t / 2}, // C
            {ox + t,      startY + dH - t,      dW - 2 * t, t},                 // D
            {ox,          startY + halfH + t/2, t,          halfH - t - t / 2}, // E
            {ox,          startY + t,           t,          halfH - t - t / 2}, // F
            {ox + t,      startY + halfH - t/2, dW - 2 * t, t}                  // G
        };

        for (int s = 0; s < 7; ++s) {
            const bool lit = ((mask >> s) & 1) != 0;
            SDL_Color c = lit
                ? theme.textPrimary
                : SDL_Color{theme.textMuted.r, theme.textMuted.g, theme.textMuted.b, 26};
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
                                                const Theme& theme, const std::string& badge) {
    char keyBuf[96];
    std::snprintf(keyBuf, sizeof(keyBuf), "%s_%dx%d_f%d_%08X_%s",
                  value.c_str(), w, h, fontIndex, colorToKey(theme.cardTop), badge.c_str());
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

    const int radius = 22;
    const int midY = h / 2;

    SDL_Rect topClip{0, 0, w, midY};
    SDL_RenderSetClipRect(renderer_, &topClip);
    drawFilledRoundedRect(0, 0, w, h, radius, theme.cardTop);

    SDL_Rect botClip{0, midY, w, h - midY};
    SDL_RenderSetClipRect(renderer_, &botClip);
    drawFilledRoundedRect(0, 0, w, h, radius, theme.cardBottom);
    SDL_RenderSetClipRect(renderer_, nullptr);

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, theme.cardHighlight.r, theme.cardHighlight.g, theme.cardHighlight.b, 180);
    SDL_RenderDrawLine(renderer_, radius, 1, w - 1 - radius, 1);

    drawRoundedRectOutline(0, 0, w, h, radius, theme.cardRim);

    if (fontIndex == 2) {
        drawSevenSegPair(value, w, h, theme);
    } else if (clockDigitFont_) {
        SDL_Surface* surf = TTF_RenderUTF8_Blended(clockDigitFont_, value.c_str(), theme.textPrimary);
        if (surf) {
            const SDL_Rect ink = computeInkBounds(surf);
            SDL_Texture* dTex = SDL_CreateTextureFromSurface(renderer_, surf);
            if (dTex && ink.w > 0 && ink.h > 0) {
                const float scaleX = getFontScaleX(fontIndex);
                const float maxAllowedW = static_cast<float>(w) * 0.78f;
                const float maxAllowedH = static_cast<float>(h) * 0.68f;

                int drawW = static_cast<int>(std::round(static_cast<float>(ink.w) * scaleX));
                int drawH = ink.h;
                if (drawW > maxAllowedW) {
                    const float ratio = maxAllowedW / static_cast<float>(drawW);
                    drawW = static_cast<int>(std::round(maxAllowedW));
                    drawH = static_cast<int>(std::round(static_cast<float>(drawH) * ratio));
                }
                if (drawH > maxAllowedH) {
                    const float ratio = maxAllowedH / static_cast<float>(drawH);
                    drawH = static_cast<int>(std::round(maxAllowedH));
                    drawW = static_cast<int>(std::round(static_cast<float>(drawW) * ratio));
                }

                SDL_Rect dst{(w - drawW) / 2, (h - drawH) / 2, drawW, drawH};
                SDL_RenderCopy(renderer_, dTex, &ink, &dst);
                SDL_DestroyTexture(dTex);
            } else if (dTex) {
                SDL_DestroyTexture(dTex);
            }
            SDL_FreeSurface(surf);
        }
    }

    if (!badge.empty()) {
        drawText(UiFontSlot::Small, badge, 18, 14, theme.accent, 0);
    }

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, theme.seam.r, theme.seam.g, theme.seam.b, 255);
    SDL_Rect seamRect{0, midY - 2, w, 4};
    SDL_RenderFillRect(renderer_, &seamRect);

    SDL_SetRenderDrawColor(renderer_, theme.cardHighlight.r, theme.cardHighlight.g, theme.cardHighlight.b, 90);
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
                                      const Theme& theme, const std::string& badge, uint32_t nowMs) {
    const FlipSlotState& slot = flipSlots_[slotIdx];
    const int midY = h / 2;

    for (int s = 3; s >= 1; --s) {
        drawFilledRoundedRect(x + s * 2, y + s * 4, w, h, 22, SDL_Color{0, 0, 0, static_cast<uint8_t>(28 * (4 - s))});
    }

    SDL_Texture* currTex = getOrCreateCardTexture(slot.curr, w, h, fontIndex, theme, badge);
    SDL_Texture* prevTex = slot.animating
        ? getOrCreateCardTexture(slot.prev, w, h, fontIndex, theme, badge)
        : currTex;

    if (!currTex || !prevTex) {
        return;
    }

    if (!slot.animating) {
        SDL_Rect dst{x, y, w, h};
        SDL_RenderCopy(renderer_, currTex, nullptr, &dst);
    } else {
        const double rawT = std::clamp(static_cast<double>(nowMs - slot.startMs) / static_cast<double>(kFlipDurationMs), 0.0, 1.0);

        SDL_Rect topSrc{0, 0, w, midY};
        SDL_Rect topDst{x, y, w, midY};
        SDL_RenderCopy(renderer_, currTex, &topSrc, &topDst);

        SDL_Rect botSrc{0, midY, w, h - midY};
        SDL_Rect botDst{x, y + midY, w, h - midY};
        SDL_RenderCopy(renderer_, (rawT < 0.5) ? prevTex : currTex, &botSrc, &botDst);

        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        if (rawT < 0.5) {
            const double angle = rawT * kPi;
            const double fold = std::max(0.0, std::cos(angle));
            const int flapH = std::max(1, static_cast<int>(std::round(static_cast<double>(midY) * fold)));
            SDL_Rect flapDst{x, y + midY - flapH, w, flapH};
            SDL_RenderCopy(renderer_, prevTex, &topSrc, &flapDst);

            const uint8_t shadeA = static_cast<uint8_t>(std::round(rawT * 2.0 * 145.0));
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, shadeA);
            SDL_RenderFillRect(renderer_, &flapDst);
        } else {
            const double angle = (1.0 - rawT) * kPi;
            const double fold = std::max(0.0, std::cos(angle));
            const int flapH = std::max(1, static_cast<int>(std::round(static_cast<double>(h - midY) * fold)));
            SDL_Rect flapDst{x, y + midY, w, flapH};
            SDL_RenderCopy(renderer_, currTex, &botSrc, &flapDst);

            const uint8_t shadeA = static_cast<uint8_t>(std::round((1.0 - rawT) * 2.0 * 145.0));
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, shadeA);
            SDL_RenderFillRect(renderer_, &flapDst);
        }

        SDL_SetRenderDrawColor(renderer_, theme.seam.r, theme.seam.g, theme.seam.b, 255);
        SDL_Rect seamRect{x, y + midY - 2, w, 4};
        SDL_RenderFillRect(renderer_, &seamRect);
    }

    drawFilledRoundedRect(x - 4, y + midY - 14, 10, 28, 3, theme.cardHinge);
    drawFilledRoundedRect(x + w - 6, y + midY - 14, 10, 28, 3, theme.cardHinge);
}

void UiRenderer::drawColonDots(int centerX, int centerY, int dotRadius, SDL_Color color) {
    const int gapY = dotRadius * 4;
    drawFilledRoundedRect(centerX - dotRadius, centerY - gapY - dotRadius, dotRadius * 2, dotRadius * 2, dotRadius, color);
    drawFilledRoundedRect(centerX - dotRadius, centerY + gapY - dotRadius, dotRadius * 2, dotRadius * 2, dotRadius, color);
}

void UiRenderer::render(const AppConfig& cfg, const UiRenderState& state) {
    const Theme& theme = getTheme(cfg.themeIndex);
    if (loadedFontIndex_ != cfg.fontIndex) {
        loadClockFont(cfg.fontIndex, state.customFonts);
    }

    const int ox = cfg.oledPixelShift ? state.offsetX : 0;
    const int oy = cfg.oledPixelShift ? state.offsetY : 0;
    const uint32_t nowMs = SDL_GetTicks();

    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_, theme.bg.r, theme.bg.g, theme.bg.b, 255);
    SDL_RenderClear(renderer_);

    // 1. Zone 1: Top Safe-Area Bar (y = 36..72, x = 64..1216)
    if (!cfg.minimalHud) {
        drawFilledRoundedRect(kSafeX + ox, kSafeY + oy, 74, 30, 15, theme.pillBg);
        drawRoundedRectOutline(kSafeX + ox, kSafeY + oy, 74, 30, 15, theme.dockBorder);
        drawText(UiFontSlot::Small, "常亮", kSafeX + 37 + ox, kSafeY + 4 + oy, theme.accent, 1);

        const std::string tagText = std::string(theme.name) + " · " + getFontDisplayName(cfg.fontIndex, state.customFonts);
        const CachedTexture* tagTex = getOrCreateText(UiFontSlot::Small, tagText, theme.textMuted);
        const int pillW = std::max(140, (tagTex ? tagTex->w : 140) + 28);
        drawFilledRoundedRect(kSafeX + 84 + ox, kSafeY + oy, pillW, 30, 15, theme.pillBg);
        drawRoundedRectOutline(kSafeX + 84 + ox, kSafeY + oy, pillW, 30, 15, theme.dockBorder);
        drawText(UiFontSlot::Small, tagText, kSafeX + 84 + pillW / 2 + ox, kSafeY + 4 + oy, theme.textMuted, 1);

        char dateBuf[64];
        std::snprintf(dateBuf, sizeof(dateBuf), "%04d年%02d月%02d日 · %s",
                      state.now.year, state.now.month, state.now.day, weekdayNameZh(state.weekday));
        drawText(UiFontSlot::Body, dateBuf, kScreenW / 2 + ox, kSafeY + 1 + oy, theme.textMuted, 1);
    }

    // Top-right power & brightness status aligned flush to x = 1216
    {
        char batBuf[16];
        if (state.power.valid) {
            std::snprintf(batBuf, sizeof(batBuf), "%u%%", state.power.batteryPercent);
        } else {
            std::snprintf(batBuf, sizeof(batBuf), "--%%");
        }
        const SDL_Color batColor = state.power.isCharging ? theme.success : theme.textPrimary;
        const CachedTexture* batTex = getOrCreateText(UiFontSlot::Small, batBuf, batColor);
        const int batTextW = batTex ? batTex->w : 40;

        int cursorRight = kSafeX + kSafeW + ox; // 1216
        if (state.power.valid && state.power.isCharging) {
            const int boltW = 14;
            const int boltH = 19;
            drawLightningBolt(cursorRight - boltW, kSafeY + 5 + oy, boltW, boltH, theme.success);
            cursorRight -= (boltW + 8);
        }

        drawText(UiFontSlot::Small, batBuf, cursorRight, kSafeY + 4 + oy, batColor, 2);

        const int iconX = cursorRight - batTextW - 50;
        drawBatteryIcon(iconX, kSafeY + 5 + oy, state.power.batteryPercent, state.power.isCharging, theme);

        if (!cfg.minimalHud) {
            char modeBuf[48];
            if (state.isHandheld) {
                const int bPct = static_cast<int>(std::round(state.brightness * 100.0f));
                std::snprintf(modeBuf, sizeof(modeBuf), "亮度 %d%%", bPct);
            } else {
                std::snprintf(modeBuf, sizeof(modeBuf), "底座模式");
            }
            drawText(UiFontSlot::Small, modeBuf, iconX - 16, kSafeY + 4 + oy, theme.textMuted, 2);
        }
    }

    // 2. Zone 2: Skeuomorphic Split-Flap Clock
    const bool dockVisible = cfg.countdownEnabled && !state.countdown.expired;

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

    if (cfg.showSeconds) {
        const int cardW = 352;
        const int cardH = dockVisible ? 336 : 364;
        const int gutter = 48;
        const int cardY = (dockVisible ? 104 : 162) + oy;
        const int x0 = kSafeX + ox;         // 64
        const int x1 = x0 + cardW + gutter; // 464
        const int x2 = x1 + cardW + gutter; // 864 (ends at 1216)

        drawAnimatedFlipCard(0, x0, cardY, cardW, cardH, cfg.fontIndex, theme, ampm, nowMs);
        drawColonDots(x0 + cardW + gutter / 2, cardY + cardH / 2, 7, theme.textMuted);
        drawAnimatedFlipCard(1, x1, cardY, cardW, cardH, cfg.fontIndex, theme, "", nowMs);
        drawColonDots(x1 + cardW + gutter / 2, cardY + cardH / 2, 7, theme.accent);
        drawAnimatedFlipCard(2, x2, cardY, cardW, cardH, cfg.fontIndex, theme, "", nowMs);
    } else {
        const int cardW = 480;
        const int cardH = dockVisible ? 350 : 388;
        const int gutter = 64;
        const int totalW = cardW * 2 + gutter;
        const int cardY = (dockVisible ? 98 : 150) + oy;
        const int x0 = kSafeX + (kSafeW - totalW) / 2 + ox; // 128
        const int x1 = x0 + cardW + gutter;                 // 672

        drawAnimatedFlipCard(0, x0, cardY, cardW, cardH, cfg.fontIndex, theme, ampm, nowMs);
        drawColonDots(x0 + cardW + gutter / 2, cardY + cardH / 2, 8, theme.accent);
        drawAnimatedFlipCard(1, x1, cardY, cardW, cardH, cfg.fontIndex, theme, "", nowMs);
    }

    // 3. Zone 3: Flat Large-Typography Countdown Dock (no flip tiles, auto-disappears when expired)
    if (dockVisible) {
        const int dockX = kSafeX + ox;
        const int dockY = 476 + oy;
        const int dockW = kSafeW; // 1152
        const int dockH = 144;

        drawFilledRoundedRect(dockX, dockY, dockW, dockH, 18, theme.dockBg);
        drawRoundedRectOutline(dockX, dockY, dockW, dockH, 18, theme.dockBorder);
        drawFilledRoundedRect(dockX + 24, dockY + 26, 6, dockH - 52, 3, theme.accent);

        drawText(UiFontSlot::DockTitle, cfg.targetTitle, dockX + 48, dockY + 26, theme.textPrimary, 0);

        char targetBuf[48];
        std::snprintf(targetBuf, sizeof(targetBuf), "目标时间  %04d-%02d-%02d %02d:%02d",
                      cfg.targetDate.year, cfg.targetDate.month, cfg.targetDate.day,
                      cfg.targetDate.hour, cfg.targetDate.minute);
        drawText(UiFontSlot::Body, targetBuf, dockX + 48, dockY + 84, theme.textMuted, 0);

        // Right-aligned countdown string on shared typographic baseline
        char dBuf[16], hBuf[8], mBuf[8], sBuf[8];
        std::snprintf(dBuf, sizeof(dBuf), "%d", state.countdown.days);
        std::snprintf(hBuf, sizeof(hBuf), "%02d", state.countdown.hours);
        std::snprintf(mBuf, sizeof(mBuf), "%02d", state.countdown.minutes);
        std::snprintf(sBuf, sizeof(sBuf), "%02d", state.countdown.seconds);

        struct Segment {
            UiFontSlot slot;
            const char* text;
            SDL_Color color;
            int gapBefore;
        };
        const Segment segs[8] = {
            {UiFontSlot::CountdownDays,   dBuf,  theme.accent,      0},
            {UiFontSlot::Body,            "天",  theme.textMuted,   6},
            {UiFontSlot::CountdownDigits, hBuf,  theme.textPrimary, 24},
            {UiFontSlot::Body,            "时",  theme.textMuted,   5},
            {UiFontSlot::CountdownDigits, mBuf,  theme.textPrimary, 18},
            {UiFontSlot::Body,            "分",  theme.textMuted,   5},
            {UiFontSlot::CountdownDigits, sBuf,  theme.textPrimary, 18},
            {UiFontSlot::Body,            "秒",  theme.textMuted,   5}
        };

        int totalSegW = 0;
        const CachedTexture* segTex[8] = {};
        for (int i = 0; i < 8; ++i) {
            segTex[i] = getOrCreateText(segs[i].slot, segs[i].text, segs[i].color);
            totalSegW += segs[i].gapBefore + (segTex[i] ? segTex[i]->w : 0);
        }

        const int baselineY = dockY + 98;
        int curX = dockX + dockW - 36 - totalSegW;
        for (int i = 0; i < 8; ++i) {
            curX += segs[i].gapBefore;
            const int ascent = getFontAscent(segs[i].slot);
            drawText(segs[i].slot, segs[i].text, curX, baselineY - ascent, segs[i].color, 0);
            curX += segTex[i] ? segTex[i]->w : 0;
        }
    }

    // 4. Optional Toast
    if (!state.toastText.empty() && nowMs < state.toastExpireTick) {
        const CachedTexture* t = getOrCreateText(UiFontSlot::Small, state.toastText, theme.textPrimary);
        const int tw = (t ? t->w : 180) + 44;
        const int tx = (kScreenW - tw) / 2;
        drawFilledRoundedRect(tx, 628, tw, 32, 16, theme.accentSoft);
        drawRoundedRectOutline(tx, 628, tw, 32, 16, theme.accent);
        drawText(UiFontSlot::Small, state.toastText, kScreenW / 2, 632, theme.textPrimary, 1);
    }

    // 5. Zone 4: Bottom Control Hints
    if (!cfg.minimalHud && !state.settingsOpen) {
        drawText(UiFontSlot::Small,
                 "[A] 设置   [X] 主题   [B] 换字体   [Y] 纯净   [L/R] 亮度   [+] 退出",
                 kScreenW / 2 + ox, kSafeBottom - 24 + oy, theme.textMuted, 1);
    }

    // 6. Settings Modal
    if (state.settingsOpen) {
        renderSettingsModal(state, theme);
    }

    SDL_RenderPresent(renderer_);
}

void UiRenderer::renderSettingsModal(const UiRenderState& state, const Theme& theme) {
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 180);
    SDL_Rect dim{0, 0, kScreenW, kScreenH};
    SDL_RenderFillRect(renderer_, &dim);

    const int modalW = 780;
    const int modalH = 604;
    const int modalX = (kScreenW - modalW) / 2;
    const int modalY = (kScreenH - modalH) / 2;

    drawFilledRoundedRect(modalX, modalY, modalW, modalH, 20, theme.dockBg);
    drawRoundedRectOutline(modalX, modalY, modalW, modalH, 20, theme.dockBorder);
    drawFilledRoundedRect(modalX + 36, modalY, modalW - 72, 4, 2, theme.accent);

    drawText(UiFontSlot::Heading, "翻页时钟与倒计时设置", modalX + 36, modalY + 20, theme.textPrimary, 0);
    drawText(UiFontSlot::Small, "目标名称按 [A] 可键盘输入", modalX + modalW - 36, modalY + 26, theme.textMuted, 2);

    const AppConfig& d = state.draftConfig;
    const char* labels[kSettingsRowCount] = {
        "倒计时功能",
        "目标名称",
        "目标年份",
        "目标月份",
        "目标日期",
        "目标时间",
        "时钟字体",
        "配色主题",
        "时间制式",
        "显示秒数",
        "OLED 防烧屏漂移"
    };

    char valBuf[128];
    const int listStartY = modalY + 70;
    const int rowH = 44;

    for (int i = 0; i < kSettingsRowCount; ++i) {
        const int ry = listStartY + i * rowH;
        const bool selected = (i == state.selectedSetting);

        if (selected) {
            drawFilledRoundedRect(modalX + 24, ry, modalW - 48, rowH - 4, 10, theme.cardTop);
            drawRoundedRectOutline(modalX + 24, ry, modalW - 48, rowH - 4, 10, theme.accent);
        }

        switch (i) {
            case 0:
                std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.countdownEnabled ? "开启" : "关闭");
                break;
            case 1:
                std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.targetTitle.c_str());
                break;
            case 2:
                std::snprintf(valBuf, sizeof(valBuf), "<  %04d 年  >", d.targetDate.year);
                break;
            case 3:
                std::snprintf(valBuf, sizeof(valBuf), "<  %02d 月  >", d.targetDate.month);
                break;
            case 4:
                std::snprintf(valBuf, sizeof(valBuf), "<  %02d 日  >", d.targetDate.day);
                break;
            case 5:
                std::snprintf(valBuf, sizeof(valBuf), "<  %02d:%02d  >", d.targetDate.hour, d.targetDate.minute);
                break;
            case 6: {
                const std::string fn = getFontDisplayName(d.fontIndex, state.customFonts);
                std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", fn.c_str());
                break;
            }
            case 7:
                std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", getTheme(d.themeIndex).name);
                break;
            case 8:
                std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.use24Hour ? "24 小时制" : "12 小时制");
                break;
            case 9:
                std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.showSeconds ? "开启" : "关闭");
                break;
            case 10:
                std::snprintf(valBuf, sizeof(valBuf), "<  %s  >", d.oledPixelShift ? "开启" : "关闭");
                break;
            default:
                valBuf[0] = '\0';
                break;
        }

        const SDL_Color labelColor = selected ? theme.textPrimary : theme.textMuted;
        const SDL_Color valColor = selected ? theme.accent : theme.textPrimary;

        drawText(UiFontSlot::Body, labels[i], modalX + 42, ry + 6, labelColor, 0);
        drawText(UiFontSlot::Body, valBuf, modalX + modalW - 42, ry + 6, valColor, 2);
    }

    drawText(UiFontSlot::Small,
             "[↑/↓] 选择   [←/→] 调整   [A] 键盘输入/保存   [B] 取消",
             modalX + modalW / 2, modalY + modalH - 36, theme.textMuted, 1);
}
