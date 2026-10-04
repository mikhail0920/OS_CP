# Network Battleship

Client-server implementation of **Battleship in C** using ZeroMQ for communication and ncurses for the terminal UI.

The project was built as an operating-systems/network programming coursework project. The server owns the game state, while clients create or join games, place ships, poll game state and send shots over a simple request/reply protocol.

## Features

- client-server architecture over **ZeroMQ**
- multiple game sessions on one server
- two-player turn-based gameplay
- automatic ship placement
- terminal UI built with **ncurses**
- non-blocking client loop with periodic state polling
- server-side validation of turns, shots and game state

## Architecture

```text
┌──────────────┐        ZeroMQ REQ/REP        ┌──────────────┐
│   Client 1   │ ───────────────────────────► │              │
│   ncurses    │ ◄─────────────────────────── │              │
└──────────────┘                              │              │
                                              │    Server    │
┌──────────────┐        ZeroMQ REQ/REP        │              │
│   Client 2   │ ───────────────────────────► │              │
│   ncurses    │ ◄─────────────────────────── │              │
└──────────────┘                              └──────────────┘
```

The server listens on TCP port `5555` and keeps the authoritative state of each game.

The client sends commands such as:

```text
CREATE_GAME:<game_id>
LIST_GAMES
JOIN_GAME:<game_id>:<player>
AUTO_PLACE:<game_id>:<player>
FIRE:<game_id>:<player>:<row>:<column>
STATUS:<game_id>:<player>
```

## Tech

- C
- ZeroMQ
- ncurses
- TCP
- Linux / POSIX APIs

## Build

Install ZeroMQ and ncurses development packages, then compile:

```bash
gcc src/server.c -o server -lzmq
gcc src/client.c -o client -lzmq -lncurses
```

## Run

Start the server:

```bash
./server
```

Then open two terminals and start a client in each:

```bash
./client
```

The client can create or join a game. Once both players are connected, ships are placed automatically and the game can be controlled from the terminal UI.

### Controls

- arrow keys — move the cursor
- `Space` — fire
- `P` — auto-place ships
- `R` — refresh state
- `Q` — quit

## Repository structure

```text
OS_CP/
├── src/
│   ├── client.c
│   ├── server.c
│   └── queues/
└── doc/
    └── report.docx
```

## Notes

This is an educational project focused on inter-process/network communication, protocol design and terminal interfaces rather than a production-ready game server.
