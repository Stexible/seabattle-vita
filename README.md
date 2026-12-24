# Naval Strike Vita

Native PS Vita homebrew client for the existing SeaBattle service.

This is a standalone repository for the native PS Vita application. It does not replace or modify the browser client or server. Development happens here, independently of the web project.

## Target hardware

- PS Vita OLED (PCH-1000), 960x544
- HENkaku / taiHEN homebrew environment
- VPK package

## Current milestone

The first native shell establishes:

- VitaSDK + CMake build structure
- SDL2 rendering at the Vita screen's native 960x544 resolution
- controller-first menu navigation
- D-pad and left-stick navigation
- optional front-touch menu selection and board cursor positioning
- a 10x10 input-test board with D-pad / left-stick cursor movement
- Cross to mark a cell and Circle to return

The board is deliberately an input/rendering test, not a playable match yet. Online, authentication, AI, fleet placement, extended rules and leaderboard are not wired into this native client at this stage.

## Build prerequisites

Install VitaSDK following https://vitasdk.org/ and install the SDL2 package:

```sh
export VITASDK=/usr/local/vitasdk
export PATH="$VITASDK/bin:$PATH"
vdpm install sdl2
```

Build:

```sh
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

The output VPK is generated in `build/NavalStrikeVita.vpk`.

## Controls (initial prototype)

- D-pad / left stick: move menu selection or board cursor
- Cross: select / mark the highlighted cell in the input test
- Circle: return to menu
- Front touchscreen: select menu item or position the board cursor

The final control scheme will be context-sensitive and fully playable without touch. Front and rear touch will remain optional.

## Planned integration

The existing server uses Express session cookies for HTTP authentication and Socket.IO for authenticated multiplayer. The Vita client must implement cookie persistence and the Socket.IO Engine.IO v4 WebSocket protocol (or use a compatible native client), not just open an arbitrary WebSocket. HTTPS certificate validation must remain enabled.

The browser's `js/` modules depend on DOM, Canvas, Web Audio and browser storage. Game rules therefore need to be moved into a platform-neutral model or ported with parity tests; the Vita UI will remain native.

Leaderboard endpoints:
- `GET /api/scores/leaderboard?category=all`
- `POST /api/scores/save` (authenticated session required)

Authentication endpoints:
- `POST /api/auth/login`
- `POST /api/auth/register`
- `GET /api/auth/me`
- `POST /api/auth/logout`

Do not put server credentials or session secrets in the VPK.
