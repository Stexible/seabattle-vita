#include <SDL.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
constexpr int kScreenWidth = 960;
constexpr int kScreenHeight = 544;
constexpr int kGridSize = 10;

struct AppState {
    bool running = true;
    bool inBattlePrototype = false;
    int menuIndex = 0;
    int cursorRow = 0;
    int cursorCol = 0;
    std::array<std::array<int, kGridSize>, kGridSize> shots{};
    Uint32 nextAnalogMove = 0;
};

void setColor(SDL_Renderer* renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a = 255) {
    SDL_SetRenderDrawColor(renderer, r, g, b, a);
}

void fillRect(SDL_Renderer* renderer, int x, int y, int w, int h,
              Uint8 r, Uint8 g, Uint8 b, Uint8 a = 255) {
    setColor(renderer, r, g, b, a);
    SDL_Rect rect{x, y, w, h};
    SDL_RenderFillRect(renderer, &rect);
}

void drawFrame(SDL_Renderer* renderer, int x, int y, int w, int h,
               Uint8 r, Uint8 g, Uint8 b) {
    setColor(renderer, r, g, b);
    SDL_Rect rect{x, y, w, h};
    SDL_RenderDrawRect(renderer, &rect);
}

// Tiny built-in bitmap font keeps the first Vita build independent of external
// font assets. Each glyph is a 5x7 bitmap; unsupported characters are skipped.
struct Glyph { char c; std::array<Uint8, 7> rows; };
constexpr Glyph kFont[] = {
    {'A',{14,17,17,31,17,17,17}}, {'B',{30,17,17,30,17,17,30}},
    {'C',{14,17,16,16,16,17,14}}, {'D',{30,17,17,17,17,17,30}},
    {'E',{31,16,16,30,16,16,31}}, {'F',{31,16,16,30,16,16,16}},
    {'G',{14,17,16,23,17,17,15}}, {'H',{17,17,17,31,17,17,17}},
    {'I',{31,4,4,4,4,4,31}}, {'J',{7,2,2,2,18,18,12}},
    {'K',{17,18,20,24,20,18,17}}, {'L',{16,16,16,16,16,16,31}},
    {'M',{17,27,21,21,17,17,17}}, {'N',{17,25,21,19,17,17,17}},
    {'O',{14,17,17,17,17,17,14}}, {'P',{30,17,17,30,16,16,16}},
    {'Q',{14,17,17,17,21,18,13}}, {'R',{30,17,17,30,20,18,17}},
    {'S',{15,16,16,14,1,1,30}}, {'T',{31,4,4,4,4,4,4}},
    {'U',{17,17,17,17,17,17,14}}, {'V',{17,17,17,17,17,10,4}},
    {'W',{17,17,17,21,21,21,10}}, {'X',{17,17,10,4,10,17,17}},
    {'Y',{17,17,10,4,4,4,4}}, {'Z',{31,1,2,4,8,16,31}},
    {'0',{14,17,19,21,25,17,14}}, {'1',{4,12,4,4,4,4,14}},
    {'2',{14,17,1,2,4,8,31}}, {'3',{30,1,1,14,1,1,30}},
    {'4',{2,6,10,18,31,2,2}}, {'5',{31,16,16,30,1,1,30}},
    {'6',{14,16,16,30,17,17,14}}, {'7',{31,1,2,4,8,8,8}},
    {'8',{14,17,17,14,17,17,14}}, {'9',{14,17,17,15,1,1,14}},
    {'-',{0,0,0,31,0,0,0}}, {':',{0,4,4,0,4,4,0}},
    {' ',{0,0,0,0,0,0,0}}, {'/',{1,2,2,4,8,8,16}}
};

const Glyph* findGlyph(char c) {
    for (const auto& glyph : kFont) if (glyph.c == c) return &glyph;
    return nullptr;
}

void drawText(SDL_Renderer* renderer, int x, int y, const std::string& text,
              int scale, Uint8 r, Uint8 g, Uint8 b) {
    setColor(renderer, r, g, b);
    int penX = x;
    for (char raw : text) {
        const char c = raw >= 'a' && raw <= 'z' ? static_cast<char>(raw - 32) : raw;
        const Glyph* glyph = findGlyph(c);
        if (!glyph) { penX += 6 * scale; continue; }
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((glyph->rows[row] >> (4 - col)) & 1) {
                    SDL_Rect pixel{penX + col * scale, y + row * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
        penX += 6 * scale;
    }
}

void drawMenu(SDL_Renderer* renderer, const AppState& state) {
    fillRect(renderer, 0, 0, kScreenWidth, kScreenHeight, 5, 19, 34);
    fillRect(renderer, 0, 0, kScreenWidth, 5, 22, 151, 190);
    drawText(renderer, 56, 48, "NAVAL STRIKE", 5, 224, 245, 250);
    drawText(renderer, 60, 92, "PLAYSTATION VITA EDITION", 2, 80, 190, 210);

    const std::array<std::string, 4> items{
        "LOCAL BATTLE", "ONLINE", "LEADERBOARD", "SETTINGS"
    };
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const int y = 190 + i * 64;
        const bool selected = i == state.menuIndex;
        if (selected) {
            fillRect(renderer, 58, y - 12, 430, 48, 15, 92, 116);
            fillRect(renderer, 58, y - 12, 5, 48, 54, 218, 230);
        }
        drawText(renderer, 82, y, items[i], 3,
                 selected ? 255 : 145, selected ? 255 : 190, selected ? 255 : 205);
    }

    fillRect(renderer, 570, 170, 330, 260, 8, 35, 54);
    drawFrame(renderer, 570, 170, 330, 260, 34, 112, 137);
    drawText(renderer, 600, 205, "FLEET COMMAND", 2, 80, 190, 210);
    drawText(renderer, 600, 252, "CLASSIC AND", 2, 220, 235, 240);
    drawText(renderer, 600, 278, "EXTENDED MODES", 2, 220, 235, 240);
    drawText(renderer, 600, 330, "ONLINE CROSSPLAY", 2, 220, 235, 240);
    drawText(renderer, 600, 356, "PC + VITA", 2, 220, 235, 240);

    fillRect(renderer, 0, 500, kScreenWidth, 44, 3, 12, 24);
    drawText(renderer, 52, 516, "D-PAD  MOVE", 2, 130, 190, 205);
    drawText(renderer, 360, 516, "CROSS  SELECT", 2, 130, 190, 205);
    drawText(renderer, 700, 516, "CIRCLE  BACK", 2, 130, 190, 205);
}

void drawBattlePrototype(SDL_Renderer* renderer, const AppState& state) {
    fillRect(renderer, 0, 0, kScreenWidth, kScreenHeight, 5, 19, 34);
    drawText(renderer, 34, 24, "LOCAL BATTLE - INPUT TEST", 3, 225, 245, 250);
    drawText(renderer, 36, 66, "D-PAD MOVE   CROSS MARK CELL   CIRCLE MENU", 2, 100, 190, 205);

    constexpr int cell = 38;
    constexpr int originX = 250;
    constexpr int originY = 100;
    for (int row = 0; row < kGridSize; ++row) {
        for (int col = 0; col < kGridSize; ++col) {
            const int x = originX + col * cell;
            const int y = originY + row * cell;
            const int shot = state.shots[row][col];
            fillRect(renderer, x + 1, y + 1, cell - 2, cell - 2,
                     shot ? 22 : 10, shot ? 91 : 52, shot ? 112 : 75);
            if (shot) {
                drawText(renderer, x + 13, y + 13, "X", 2, 255, 220, 120);
            }
            if (row == state.cursorRow && col == state.cursorCol) {
                drawFrame(renderer, x, y, cell, cell, 255, 255, 255);
                drawFrame(renderer, x + 2, y + 2, cell - 4, cell - 4, 255, 255, 255);
            } else {
                drawFrame(renderer, x, y, cell, cell, 28, 105, 128);
            }
        }
    }
    fillRect(renderer, 40, 130, 160, 190, 8, 35, 54);
    drawFrame(renderer, 40, 130, 160, 190, 34, 112, 137);
    drawText(renderer, 60, 160, "CURSOR", 2, 80, 190, 210);
    char coord[16];
    std::snprintf(coord, sizeof(coord), "%c%d",
                  'A' + state.cursorCol, state.cursorRow + 1);
    drawText(renderer, 60, 205, coord, 4, 255, 255, 255);
    drawText(renderer, 60, 270, "TEST", 2, 145, 190, 205);
    fillRect(renderer, 0, 500, kScreenWidth, 44, 3, 12, 24);
    drawText(renderer, 52, 516, "CROSS  MARK", 2, 130, 190, 205);
    drawText(renderer, 700, 516, "CIRCLE  MENU", 2, 130, 190, 205);
}

void moveCursor(AppState& state, int dx, int dy) {
    state.cursorCol = std::clamp(state.cursorCol + dx, 0, kGridSize - 1);
    state.cursorRow = std::clamp(state.cursorRow + dy, 0, kGridSize - 1);
}

void handleButton(AppState& state, SDL_GameControllerButton button) {
    if (!state.inBattlePrototype) {
        switch (button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP:
                state.menuIndex = (state.menuIndex + 3) % 4; break;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                state.menuIndex = (state.menuIndex + 1) % 4; break;
            case SDL_CONTROLLER_BUTTON_A:
                if (state.menuIndex == 0) state.inBattlePrototype = true;
                break;
            case SDL_CONTROLLER_BUTTON_B:
                state.running = false; break;
            default: break;
        }
        return;
    }

    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: moveCursor(state, 0, -1); break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: moveCursor(state, 0, 1); break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: moveCursor(state, -1, 0); break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: moveCursor(state, 1, 0); break;
        case SDL_CONTROLLER_BUTTON_A:
            state.shots[state.cursorRow][state.cursorCol] ^= 1; break;
        case SDL_CONTROLLER_BUTTON_B:
            state.inBattlePrototype = false; break;
        default: break;
    }
}

void handleTouch(AppState& state, const SDL_TouchFingerEvent& touch) {
    const int x = static_cast<int>(touch.x * kScreenWidth);
    const int y = static_cast<int>(touch.y * kScreenHeight);
    if (!state.inBattlePrototype) {
        if (x >= 50 && x <= 500 && y >= 175 && y <= 430) {
            state.menuIndex = std::clamp((y - 178) / 64, 0, 3);
            if (state.menuIndex == 0) state.inBattlePrototype = true;
        }
        return;
    }

    constexpr int cell = 38;
    constexpr int originX = 250;
    constexpr int originY = 100;
    if (x >= originX && x < originX + kGridSize * cell &&
        y >= originY && y < originY + kGridSize * cell) {
        state.cursorCol = (x - originX) / cell;
        state.cursorRow = (y - originY) / cell;
    }
}

void pollAnalogStick(AppState& state, SDL_GameController* controller) {
    if (!controller) return;
    const Sint16 axisX = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
    const Sint16 axisY = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
    const bool horizontal = std::abs(static_cast<int>(axisX)) > 16000;
    const bool vertical = std::abs(static_cast<int>(axisY)) > 16000;
    if (!horizontal && !vertical) return;

    const Uint32 now = SDL_GetTicks();
    if (now < state.nextAnalogMove) return;
    if (horizontal && (!vertical || std::abs(static_cast<int>(axisX)) >
                                    std::abs(static_cast<int>(axisY)))) {
        if (state.inBattlePrototype) moveCursor(state, axisX < 0 ? -1 : 1, 0);
    } else if (vertical) {
        if (state.inBattlePrototype) moveCursor(state, 0, axisY < 0 ? -1 : 1);
        else state.menuIndex = (state.menuIndex + (axisY < 0 ? 3 : 1)) % 4;
    }
    state.nextAnalogMove = now + 150;
}

void handleKey(AppState& state, SDL_Keycode key) {
    switch (key) {
        case SDLK_UP: handleButton(state, SDL_CONTROLLER_BUTTON_DPAD_UP); break;
        case SDLK_DOWN: handleButton(state, SDL_CONTROLLER_BUTTON_DPAD_DOWN); break;
        case SDLK_LEFT: handleButton(state, SDL_CONTROLLER_BUTTON_DPAD_LEFT); break;
        case SDLK_RIGHT: handleButton(state, SDL_CONTROLLER_BUTTON_DPAD_RIGHT); break;
        case SDLK_RETURN: case SDLK_SPACE:
            handleButton(state, SDL_CONTROLLER_BUTTON_A); break;
        case SDLK_ESCAPE: handleButton(state, SDL_CONTROLLER_BUTTON_B); break;
        default: break;
    }
}
} // namespace

int main(int, char**) {
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "Naval Strike Vita", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        kScreenWidth, kScreenHeight, SDL_WINDOW_SHOWN
    );
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED
    );
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        std::fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_GameController* controller = nullptr;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            controller = SDL_GameControllerOpen(i);
            if (controller) break;
        }
    }

    AppState state;
    while (state.running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) state.running = false;
            if (event.type == SDL_CONTROLLERBUTTONDOWN)
                handleButton(state, static_cast<SDL_GameControllerButton>(event.cbutton.button));
            if (event.type == SDL_KEYDOWN && event.key.repeat == 0)
                handleKey(state, event.key.keysym.sym);
            if (event.type == SDL_FINGERDOWN)
                handleTouch(state, event.tfinger);
            if (event.type == SDL_CONTROLLERDEVICEADDED && !controller &&
                SDL_IsGameController(event.cdevice.which))
                controller = SDL_GameControllerOpen(event.cdevice.which);
            if (event.type == SDL_CONTROLLERDEVICEREMOVED && controller &&
                event.cdevice.which == SDL_JoystickInstanceID(
                    SDL_GameControllerGetJoystick(controller))) {
                SDL_GameControllerClose(controller);
                controller = nullptr;
            }
        }

        pollAnalogStick(state, controller);

        if (state.inBattlePrototype) drawBattlePrototype(renderer, state);
        else drawMenu(renderer, state);

        SDL_RenderPresent(renderer);
        SDL_Delay(16);
    }

    if (controller) SDL_GameControllerClose(controller);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
