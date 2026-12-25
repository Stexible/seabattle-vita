# Naval Strike Vita

Native PS Vita homebrew client for the existing SeaBattle service.

This is a standalone repository. It does not modify or replace the browser client or server in `Stexible/seabattle`.

## Target hardware

- PS Vita OLED (PCH-1000), 960x544
- HENkaku / taiHEN
- VPK package

## Current playable milestone

- Native SDL2 interface with controller-first navigation.
- Classic 10x10 and extended 15x15 local matches.
- Both fields displayed simultaneously.
- Fleet generation uses the source game's exact fleet composition:
  - Classic: 1x4, 2x3, 3x2, 4x1.
  - Extended: 1x5, 2x4, 3x3, 4x2, 5x1.
- Ships are placed straight, in bounds, and may not touch diagonally or orthogonally.
- Player and AI turns, hit/miss tracking, sunk ships, and win/loss detection.
- AI hunts around successful hits and otherwise searches using a checkerboard pattern.
- Main menu has nested AI, multiplayer and settings pages. AI offers classic 10x10 and extended 15x15. Opening Multiplayer shows Internet and Local modes. Selecting Internet while signed out opens the sign-in/registration gate; Local mode is intended to use a separate offline nickname and must not require an online account. Vita preferences and the offline nickname are stored under `ux0:data/NavalStrikeVita/settings.dat`; the session-cookie field is persisted separately from passwords. A saved cookie is checked against `/api/auth/me` when Internet mode is selected. The sign-in/registration UI and the code path that obtains a cookie are still pending. Settings currently expose master volume and the Russian language placeholder.
- D-pad / left stick moves the target; × fires; □ selects an airstrike; △ activates radar; ○ enters mine placement. Mine placement automatically focuses the player field and selects a legal cell. START opens a confirmation before returning to the menu.
- Hold L to zoom your own field; hold R to zoom the opponent field. Releasing restores the default layout. Zoom transitions take 75 ms; the enlarged field is drawn above the reduced field.
- Shooting into fog disperses it and consumes the turn. The cell is then available to target again on a later turn, matching the browser game.
- Rear touch panel is disabled to prevent accidental input; front touchscreen remains active.
- Manual fleet placement with live legal/illegal preview; × places a ship, □ rotates it, and △ auto-places the remaining fleet.
- Extended mode generates 12 fog cells on each field in one or two connected blobs. Shooting into fog clears it, absorbs the shot, and consumes the turn.
- Sinking a 3-cell ship awards a mine. The player can place it on an empty cell of their own field (R to zoom the field, then Cross; front touchscreen also works). The AI places its own mines automatically. Triggering a mine transfers the turn to its owner and grants three bonus turns; a missed shot consumes one bonus turn.
- Player radar and both airstrikes are available with the original unlock and turn rules. AI-side radar and airstrike decisions are not yet ported; the AI currently uses ordinary targeting and automatic mines.
- Front touchscreen can place a ship or select a target cell.
- Native synthesized hit, miss, sinking, win and loss sounds, plus animated shot feedback restricted to the field being attacked. Battle sounds are panned 75% toward the field where the shot occurs; master volume is adjustable in settings and defaults louder.

This milestone is a playable local core, not yet full parity with the browser game. Extended-mode fog, mines, radar and airstrikes are implemented in the native model and Vita battle UI. Accounts, credential entry, online rooms, LAN authentication/rooms, chat and leaderboard are still pending. Internet multiplayer requires an authenticated SeaBattle account. LAN multiplayer uses a separate offline nickname, does not enter the global leaderboard, and must remain usable without internet access.

## Source game rules

The native model is being ported against the existing source project:
- `js/config.js` — board sizes and fleet definitions.
- `js/setup.js` — legal ship placement and extended-mode fog setup.
- `js/game.js` — local shot, turn, hit, miss and sinking behavior.
- `js/ai.js` — AI targeting behavior.
- `server/game.js` — authoritative online validation and extended abilities.

The Vita implementation remains separate. Its rules are being ported against `server/game.js` so the future Vita-hosted LAN server and the existing internet server can share the same authoritative mechanics.

## Build prerequisites

Install VitaSDK from https://vitasdk.org/ and install SDL2 and SDL2_ttf:

```sh
export VITASDK=/usr/local/vitasdk
export PATH="$VITASDK/bin:$PATH"
vdpm install sdl2 sdl2_ttf
```

Build:

```sh
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

The output package is `build/NavalStrikeVita.vpk`.

## Controls

- D-pad / left stick: navigate menus and move target cursor.
- ×: select menu item / fire / restart after game over.
- ○: enter mine placement when mines are available.
- START: request return to menu; confirmation required.
- □: select airstrike. △: radar.
- Front touchscreen: select menu item or fire at a target cell. Rear touch panel is disabled.

## Planned work

1. Manual fleet placement UI with rotation, validation and auto-place.
2. Verify extended-mode fog, mines, radar and airstrikes against the original server rules on real hardware.
3. Difficulty levels and closer AI parity with the browser game.
4. HTTPS authentication, session cookies, Socket.IO v4 multiplayer, reconnect handling and leaderboard.
5. Device-side testing and layout tuning on the OLED screen.

The network client must use the existing authenticated HTTPS + Socket.IO Engine.IO v4 protocol described in [docs/PROTOCOL.md](docs/PROTOCOL.md). TLS certificate verification must remain enabled. No credentials or session secrets belong in the VPK.
