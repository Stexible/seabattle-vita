# Authoritative gameplay rules and parity

The existing SeaBattle server implementation in `Stexible/seabattle/server/game.js` is the reference for multiplayer rules. The future Vita LAN host and the existing internet server must apply the same gameplay rules. Transport, room discovery, passwords, authentication and leaderboard handling are separate concerns and must not fork the rules.

## Extended mode

- Board size: 15x15. Extended fleet: 1x5, 2x4, 3x3, 4x2, 5x1.
- Each player's field receives 12 fog cells, generated as either one connected blob of 12 or two connected blobs of 6.
- A shot into fog removes that fog cell, does not damage a ship or trigger a mine, and consumes the shot and turn.
- Fog is checked before mines. A mine placed under fog is therefore not triggered until the fog has been cleared.
- Sinking a 3-cell ship awards one mine to the player who sank it. The mine is placed on an empty cell of that player's own field. A cell already shot by the opponent cannot receive a mine.
- When a mine is triggered, the mine is removed and the mine owner receives three bonus turns. The turn passes to the mine owner.
- A successful hit retains the current turn. A miss consumes one available bonus turn and retains the turn; otherwise the turn passes. A fog-absorbed shot is also a non-hit for this bonus-turn accounting.
- Radar unlocks after sinking a 5-cell ship. It is usable once, reveals five random cells not previously shot, and does not consume the turn.
- Each sunk 4-cell ship unlocks one airstrike; the extended fleet has two such ships and therefore two airstrikes.
- An airstrike affects a contiguous rectangular area up to 3x3, normally centered on the selected cell and clipped at board edges. Every cell must be in bounds, unique and not previously shot.
- Airstrikes pierce and clear fog. They destroy mines without triggering them. A hit anywhere in the affected area retains the turn; otherwise a bonus turn is consumed if available, or the turn passes.
- A sunk ship reached by an airstrike grants the same unlocks as a ship sunk by an ordinary shot.

## Implementation status in the Vita port

- Implemented: extended fog generation, fog rendering, shot absorption and turn loss.
- Implemented: mine rewards, mine placement validation, mine triggering, craters and bonus-turn accounting.
- Implemented: radar unlock/use, five-cell reveal, airstrike unlock/use, 3x3 edge clipping, fog piercing, mine destruction without triggering, hit/miss turn rules and tests.
- The native game model is the shared rules layer for the Vita client and the planned Vita-hosted LAN server. Do not duplicate rule calculations in the future HTTP/WebSocket transport layer.
