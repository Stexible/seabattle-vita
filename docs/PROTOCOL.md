# Native client integration contract

This document records the existing server contract for the Vita client. It is intentionally an adapter specification: the server remains authoritative and the browser client remains unchanged.

## Authentication and session

Identity is split into two independent profiles:

- Offline profile: a locally stored nickname, editable in Vita settings. It identifies the player in LAN games only and is never submitted to the global leaderboard. It must work without internet access or a SeaBattle account.
- Online profile: an account on the existing SeaBattle server, used for internet multiplayer and the global leaderboard. Vita settings should expose sign-in, registration, account name/status, and sign-out independently of the offline nickname.

Selecting Multiplayer first shows Internet and Local modes. Only selecting Internet while signed out opens the online authentication gate. Local LAN games use the offline nickname and do not require online login.

The existing server registration accepts `username` as the online nickname and a password. Current registration validation: username 2–24 ASCII letters/digits/underscore; password 8–128 characters with at least one digit. Auth routes are `POST /api/auth/register`, `POST /api/auth/login`, `GET /api/auth/me`, and `POST /api/auth/logout`. Successful login/registration establishes the `connect.sid` session cookie. The session is stored server-side in PostgreSQL and the cookie expires after 24 hours. Socket.IO connections require that authenticated session cookie; unauthenticated sockets are rejected. Vita keeps the cookie in RAM while running and persists it in `ux0:data/NavalStrikeVita/settings.dat` so the player does not need to enter credentials after every launch. When Internet mode is selected, the client validates the saved cookie with `GET /api/auth/me`; an expired/rejected cookie is cleared and the player is asked to sign in again. Passwords are never persisted. The current file-based cookie storage is not a hardware-backed encrypted keystore: filesystem access controls are applied where supported, but someone with access to the console app data may be able to extract the session token.

The server exposes:

- `POST /api/auth/login` with JSON `{ "username": "...", "password": "..." }`
- `POST /api/auth/register` with the same JSON shape
- `GET /api/auth/me`
- `POST /api/auth/logout`
- `GET /api/scores/leaderboard?category=all`
- `POST /api/scores/save`

A successful login/register sets the `connect.sid` session cookie. The native client must retain the cookie and send it on subsequent HTTPS requests and on the Socket.IO WebSocket handshake. Do not persist the password after login and do not disable TLS certificate validation.

The leaderboard GET route is public. Score saving requires the authenticated session. Network match results are verified by the server's in-memory network-result record; the client must not submit a self-asserted multiplayer result as trusted.

## Socket.IO transport

The current server is Socket.IO v4 with Engine.IO v4. The existing browser client explicitly requests WebSocket transport. A native implementation must complete the Engine.IO open/connect exchange, parse Socket.IO event packets, answer Engine.IO ping packets and send periodic traffic as required by the protocol.

A raw WebSocket that sends JSON directly is not compatible.

Typical Engine.IO / Socket.IO packet forms used by the native adapter:

- Engine.IO open: `0{...}`
- Socket.IO namespace connect: `40`
- Socket.IO event: `42["event_name",{"key":"value"}]`
- Engine.IO ping / pong: `2` / `3`

The implementation must also handle disconnects, reconnects and server error packets. Reconnect must not silently replay a shot or a ready event.

## Client-to-server events

| Event | Payload | Purpose |
|---|---|---|
| `create_room` | `{mode:"classic"|"extended"}` | Create a room |
| `join_room` | `{code:"ABC123"}` | Join a room |
| `set_mode` | `{mode}` | Host changes mode before opponent joins |
| `player_ready` | `{ships:[...],fogCells?:[...]} ` | Submit validated fleet |
| `player_shoot` | `{r,c}` | Fire at a cell |
| `player_airstrike` | `{cells:[{r,c},...],whichStrike}` | Use an unlocked airstrike |
| `player_radar` | no payload | Use radar |
| `place_mine` | `{r,c}` | Place an extended-mode mine |
| `player_surrender` | no payload | Surrender / leave |
| `leave_room` | no payload | Leave a room |
| `chat_message` | `{msg}` | Send chat text |

Fleet entries must contain `id`, `size`, and `cells` as arrays of `[row,column]` pairs. The server validates the exact fleet composition, contiguous straight ships, board bounds and non-touching placement. Extended mode also requires exactly 12 unique fog cells.

## Server-to-client events

| Event | Payload / meaning |
|---|---|
| `room_created` | `{code}` |
| `room_joined` | `{code,opponent,mode}` |
| `opponent_joined` | `{opponent}` |
| `opponent_ready` | Opponent submitted a valid fleet |
| `battle_start` | Enemy ship descriptors, fog cells and `yourTurn` |
| `enemy_shot` | `{r,c}` |
| `shot_result` | Authoritative shot outcome and optional sunk cells |
| `enemy_airstrike` | Incoming strike cells |
| `airstrike_result` | Authoritative result cells and `gameOver` |
| `mine_placed` | `{r,c}` |
| `radar_result` | Five scanned cells |
| `game_over` | `{winner}` |
| `opponent_left` / `opponent_surrendered` | Opponent ended the room |
| `chat_message` | `{user,msg}` |
| `error_msg` | Human-readable error |

The server limits each socket to 40 game events per 10 seconds. It validates shots, fleet placement, mines, radar and airstrikes. Client-reported `shot_result`, `airstrike_result` and `game_over` events are ignored by the authoritative server.

## Implementation order

1. HTTPS login/session cookie storage and `/me`.
2. Public leaderboard read.
3. Engine.IO v4 WebSocket connection using the session cookie.
4. Room create/join and room-state screens.
5. Fleet placement and `player_ready`.
6. Authoritative turn events, extended abilities, chat and reconnect handling.
7. Score submission and parity tests against server rules.

No API secrets, database credentials or session secrets belong in the VPK.
