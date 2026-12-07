# Developer Documentation — Tic-Tac-Toe 30×30 (5-in-a-Row)

This directory documents what happens **under the hood** in `tic-tac-toe-agent`: data structures, search algorithms, heuristics, multi-threaded experiment execution, and the Web UI IPC bridge.

## Documentation Map

| Document | Focus | Key Source Files |
| :--- | :--- | :--- |
| [01-board-and-game-state.md](01-board-and-game-state.md) | 30×30 board representation, neighborhood pruning, win detection, serialization | [board.hpp](../include/board.hpp), [board.cpp](../src/board.cpp) |
| [02-minimax-and-heuristics.md](02-minimax-and-heuristics.md) | Negamax, Alpha-Beta pruning, move ordering, static pattern evaluation | [minimax_strategy.hpp](../include/minimax_strategy.hpp), [minimax_strategy.cpp](../src/minimax_strategy.cpp) |
| [03-mcts-uct-internals.md](03-mcts-uct-internals.md) | MCTS-UCT 4-phase loop, forced-move pruning, random vs. heuristic rollouts | [uct_strategy.hpp](../include/uct_strategy.hpp), [uct_strategy.cpp](../src/uct_strategy.cpp) |
| [04-cli-experiments-and-web-bridge.md](04-cli-experiments-and-web-bridge.md) | CLI loop, multi-threaded `--exp` benchmarks, `web/server.py` ↔ `--serve` IPC | [main.cpp](../src/main.cpp), [agent.cpp](../src/agent.cpp), [server.py](../web/server.py) |

## High-Level System Architecture

The C++20 binary `bin/tic_tac_toe_agent` acts as a single unified engine with three runtime modes selected in [main.cpp](../src/main.cpp):

```mermaid
flowchart TD
    User(["User / Script / Browser"])

    subgraph Modes["Entry Points (src/main.cpp)"]
        CLI["Standard CLI Mode<br/>(-f / --first)"]
        EXP["Experiment Runner<br/>(--exp pruning | matchup | uct-sweep)"]
        SERVE["Persistent JSON Engine<br/>(--serve)"]
    end

    subgraph Web["Web Stack (web/)"]
        Browser["web/index.html<br/>(Board + AI Inspector)"]
        PyServer["web/server.py<br/>(ThreadingHTTPServer + EngineBridge)"]
    end

    subgraph Core["C++20 Core Engine"]
        Agent["Agent<br/>(include/agent.hpp)"]
        Strategy["Strategy Interface<br/>(choose_move / search_with_stats)"]
        Board["Board (30x30)<br/>(include/board.hpp)"]
    end

    subgraph Algos["Search Strategies"]
        Minimax["MinimaxStrategy<br/>(Negamax + Alpha-Beta)"]
        UCT["UCTStrategy<br/>(MCTS-UCT: Random / Heuristic)"]
        Random["RandomStrategy<br/>(std::mt19937 baseline)"]
    end

    User -->|"stdin/stdout: row col"| CLI
    User -->|"CLI flags"| EXP
    User -->|"HTTP GET/POST"| Browser
    Browser -->|"POST /api/state, /api/apply, /api/search"| PyServer
    PyServer -->|"Locked stdio pipe"| SERVE

    CLI --> Agent
    Agent --> Strategy
    EXP --> Strategy
    SERVE --> Strategy

    Strategy --> Minimax
    Strategy --> UCT
    Strategy --> Random

    Minimax --> Board
    UCT --> Board
    Random --> Board
```

## Build & Runtime Quick Reference

Built with `g++ -std=c++20 -O3 -pthread` via [Makefile](../Makefile):

- `make build`: compiles `src/*.cpp` into `obj/*.o` (with `-MMD -MP` header dependency tracking) and links `bin/tic_tac_toe_agent`.
- `make serve`: builds the binary and launches `python3 web/server.py` on `http://127.0.0.1:8081`.
- `./bin/tic_tac_toe_agent [-f]`: runs the stdin/stdout match loop using `Agent(Mark::O, UCTStrategy())`.
- `./bin/tic_tac_toe_agent --exp <pruning|matchup|uct-sweep>`: runs single-threaded or multi-threaded evaluation benchmarks and outputs summary stats or CSV.
