#pragma once

#include <SDL.h>
#include <algorithm>

struct Theme {
    SDL_Color bg;
    SDL_Color cardTop;
    SDL_Color cardBot;
    SDL_Color cardRim;
    SDL_Color cardHighlight;
    SDL_Color cardHinge;
    SDL_Color seam;
    SDL_Color dockTop;
    SDL_Color dockBot;
    SDL_Color dockBorder;
    SDL_Color textPrimary;
    SDL_Color textMuted;
    SDL_Color digitHour;
    SDL_Color digitMin;
    SDL_Color digitSec;
    SDL_Color accent;
    SDL_Color accentSoft;
    SDL_Color pillTop;
    SDL_Color pillBot;
    SDL_Color success;
    SDL_Color warning;
};

inline constexpr int kThemeCount = 3;

inline const Theme& getTheme(int index) {
    static const Theme kThemes[kThemeCount] = {
        {
            // 0: Classic Gold (OLED Black + Matte Frosted Charcoal + Amber)
            {0, 0, 0, 255},
            {28, 30, 36, 242},
            {23, 25, 30, 242},
            {78, 82, 96, 255},
            {148, 154, 172, 255},
            {68, 70, 82, 255},
            {5, 5, 7, 255},
            {22, 24, 30, 216},
            {18, 20, 25, 216},
            {68, 72, 86, 255},
            {244, 244, 246, 255},
            {154, 156, 168, 255},
            {244, 244, 246, 255},
            {244, 244, 246, 255},
            {245, 158, 11, 255},
            {245, 158, 11, 255},
            {78, 52, 14, 255},
            {28, 30, 36, 216},
            {23, 25, 30, 216},
            {52, 211, 153, 255},
            {248, 113, 113, 255}
        },
        {
            // 1: Midnight Glass (Deep Navy + Matte Sapphire Frosted Glass)
            {8, 14, 27, 255},
            {24, 37, 62, 240},
            {19, 31, 54, 240},
            {72, 98, 144, 255},
            {138, 172, 224, 255},
            {58, 82, 122, 255},
            {5, 9, 18, 255},
            {18, 29, 50, 215},
            {14, 24, 43, 215},
            {62, 86, 126, 255},
            {248, 250, 252, 255},
            {148, 163, 184, 255},
            {248, 250, 252, 255},
            {248, 250, 252, 255},
            {56, 189, 248, 255},
            {56, 189, 248, 255},
            {20, 62, 86, 255},
            {24, 37, 62, 215},
            {19, 31, 54, 215},
            {52, 211, 153, 255},
            {251, 146, 60, 255}
        },
        {
            // 2: Warm Espresso (Warm Walnut + Matte Espresso Glass + Amber)
            {22, 18, 14, 255},
            {42, 35, 29, 242},
            {36, 30, 25, 242},
            {92, 78, 65, 255},
            {148, 128, 108, 255},
            {78, 66, 54, 255},
            {12, 9, 7, 255},
            {32, 27, 22, 216},
            {27, 22, 18, 216},
            {80, 67, 56, 255},
            {245, 237, 224, 255},
            {172, 160, 145, 255},
            {245, 237, 224, 255},
            {245, 237, 224, 255},
            {224, 164, 72, 255},
            {224, 164, 72, 255},
            {74, 54, 24, 255},
            {40, 33, 28, 216},
            {34, 28, 23, 216},
            {134, 239, 172, 255},
            {248, 113, 113, 255}
        }
    };
    return kThemes[std::clamp(index, 0, kThemeCount - 1)];
}
