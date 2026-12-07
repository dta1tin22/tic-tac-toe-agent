# 04 — CLI, Multi-Threaded Experiments & Web UI Bridge

Source: [src/main.cpp](../src/main.cpp), [include/agent.hpp](../include/agent.hpp), [src/agent.cpp](../src/agent.cpp), [web/server.py](../web/server.py), [web/index.html](../web/index.html)

## 1. Standard CLI Mode (`Agent`)

When invoked without `--serve` or `--exp`, `main()` uses `argparse::ArgumentParser` ([include/argparse.hpp](../include/argparse.hpp)) to parse `-f` / `--first`:
- Instantiates `Agent(Mark::O, std::make_unique<UCTStrategy>())`.
- If `-f` is passed, calls `agent.make_move()` first and prints `"row col\n"` to `stdout`.
- Loops until `agent.is_game_over()`: reads `"row col"` from `stdin`, updates the internal board via `Agent::receive_oppenent_move(Move)`, and replies with `agent.make_move()`.

---

## 2. Strategy Specification Parser (`create_strategy`)

Both `--exp` and `--serve` construct strategies from a colon-delimited string `spec`:

| `spec` Format | Concrete Class | Parameters / Defaults |
| :--- | :--- | :--- |
| `random` | `RandomStrategy` | `seed` (passed by caller) |
| `minimax[:depth]` | `MinimaxStrategy(depth, false)` | `depth` default `2` |
| `alphabeta[:depth]` | `MinimaxStrategy(depth, true)` | `depth` default `3` |
| `mcts_random[:iters[:c]]` | `UCTStrategy(iters, c, Random)` | `iters` default `1500`, `c` default `1.41421356` |
| `mcts_heuristic[:iters[:c]]` | `UCTStrategy(iters, c, Heuristic)` | `iters` default `1500`, `c` default `1.41421356` |

---

## 3. Experiment Runner (`--exp`)

`main()` fast-paths `--exp <type>` for automated benchmarking:

1. **`--exp pruning`**: runs `run_pruning_benchmark` on a fixed 6-stone midgame position near `(15, 15)` comparing `minimax` vs `alphabeta` at `depth` $\in \{2, 3, 4\}$, logging `algo,depth,nodes,time_ms,best_move,eval`.
2. **`--exp matchup`**: runs `run_matchup(p1_spec, p2_spec, games, threads)`:
   - Spawns `min(threads, games)` `std::thread` workers sharing an `std::atomic<int> next_game{0}` counter.
   - Alternates first-player color every game (`p1_is_x = (g % 2 == 0)`) to eliminate first-move bias.
   - Seeds strategies deterministically per game (`1000 + g * 2` and `1000 + g * 2 + 1`).
   - Aggregates wins, draws, average move time (ms), and average nodes under a single `std::mutex` at game completion.
3. **`--exp uct-sweep`**: runs `run_uct_sweep` over the grid $c \in \{0.5, 1.0, 1.4, 2.0\} \times \text{iterations} \in \{100, 300, 500, 1000\}$ against `--opp` (default `random`), writing CSV metrics (`win_rate`, `score_rate`, `avg_time_ms`).

---

## 4. Web UI & Persistent `--serve` IPC Bridge

`web/server.py` is a zero-dependency Python HTTP server (`ThreadingHTTPServer`, default `127.0.0.1:8081`) that serves [web/index.html](../web/index.html) and forwards `/api/*` requests to a persistent `bin/tic_tac_toe_agent --serve` child process via `EngineBridge`:

```mermaid
sequenceDiagram
    participant UI as Browser (web/index.html)
    participant Py as web/server.py (EngineBridge)
    participant Cpp as bin/tic_tac_toe_agent --serve

    UI->>Py: POST /api/apply {board, row, col, mark}
    Py->>Py: acquire self.lock
    Py->>Cpp: stdin: "apply <r> <c> <mark> <900-char-board>\n"
    Cpp-->>Py: stdout: {"ok":true,"move":[r,c],"board":"...","status":"...","static_eval":...,"winning_line":[...]}
    Py->>Py: release self.lock
    Py-->>UI: HTTP 200 JSON

    UI->>Py: POST /api/search {board, mark, spec}
    Py->>Py: acquire self.lock
    Py->>Cpp: stdin: "search <spec> <mark> <900-char-board>\n"
    Cpp-->>Py: stdout: {"ok":true,"algo":"...","move":[r,c],"eval":...,"nodes":...,"time_ms":...,"top_moves":[...],"board":"...","status":"...","static_eval":...,"winning_line":[...]}
    Py->>Py: release self.lock
    Py-->>UI: HTTP 200 JSON
```

### Protocol & Concurrency Details

- **Line-buffered stdio**: `EngineBridge` launches `--serve` with `text=True, bufsize=1` and flushes every command; `run_serve_mode()` in [src/main.cpp](../src/main.cpp) flushes every JSON response line immediately with `std::flush`.
- **Thread safety**: `ThreadingHTTPServer` handles concurrent HTTP requests on worker threads, while `EngineBridge.lock` (`threading.Lock`) serializes writes/reads on the single engine `stdin`/`stdout` pipe.
- **Auto-restart**: if the C++ process exits unexpectedly (`poll() is not None` or EOF on `stdout.readline()`), `EngineBridge` transparently restarts `--serve`.
- **Stateless requests**: every `state`, `apply`, and `search` command carries the full `900`-character board string, so undo/reset/algorithm switching in the UI requires no server-side session state.
- **Non-finite `UCT` guard**: in `--serve`, `st.uct` is clamped to `9999.0` if `!std::isfinite(st.uct)` (for unvisited nodes whose UCT is $+\infty$) so `json.loads()` in Python always receives valid JSON.
