# 01 — Board Representation, Move Generation & Win Detection

Source: [include/board.hpp](../include/board.hpp), [src/board.cpp](../src/board.cpp)

## 1. Data Layout & Coordinate System

The game is played on a `30×30` grid (`Board::SIZE = 30`, `900` cells) with a win condition of `5` consecutive stones (`Board::WIN_LEN = 5`).

- `Mark`: `enum class Mark { X, O, EMPTY };`
- `Move`: `struct Move { int row; int col; };` (`0 <= row, col < 30`)
- `Board::grid`: `std::array<std::array<Mark, 30>, 30>` stored inline by value. Because `Board` is a fixed `900`-element array with no heap allocations, search algorithms (`MinimaxStrategy`, `UCTStrategy`) copy or mutate-and-undo `Board` directly on the stack.

### Serialization (`to_string` / `from_string`)

`Board` serializes to/from a flat `900`-character row-major string (`idx = r * 30 + c`):
- `'X'` → `Mark::X`
- `'O'` → `Mark::O`
- `'.'` → `Mark::EMPTY`

This 900-byte string is the exact state payload exchanged between `web/index.html`, `web/server.py`, and `tic_tac_toe_agent --serve`.

---

## 2. Candidate Move Pruning (`get_candidate_moves`)

Searching all empty cells on a `30×30` board has a branching factor up to `900`, which is intractable for both Minimax and MCTS. `Board::get_candidate_moves(int radius = 2)` restricts legal moves to the active neighborhood around existing stones:

```mermaid
flowchart TD
    Start["get_candidate_moves(radius)"] --> Scan["Scan 30x30 grid for non-EMPTY cells"]
    Scan --> AnyStone{"Any stone<br/>on board?"}
    AnyStone -->|No| Center["Return single move: {15, 15}"]
    AnyStone -->|Yes| MarkBox["For each stone (r, c):<br/>mark bool near[nr][nc] = true<br/>for nr in [r-radius, r+radius],<br/>nc in [c-radius, c+radius]"]
    MarkBox --> Collect["Collect all (r, c) where<br/>near[r][c] && grid[r][c] == EMPTY"]
    Collect --> Fallback{"moves.empty()?"}
    Fallback -->|Yes| AllEmpty["Fallback: get_empty_moves()"]
    Fallback -->|No| ReturnMoves["Return candidate moves"]
```

- **Empty board**: returns `{{15, 15}}` (`{SIZE / 2, SIZE / 2}`), skipping symmetric opening search.
- **Search radius**:
  - `MinimaxStrategy` and `UCTStrategy` root expansion use `radius = 2` (Chebyshev distance $\le 2$, i.e., a `5×5` box around each stone).
  - `UCTStrategy` tree child expansion and rollouts use `radius = 1` (`3×3` box) to keep tree breadth and rollout overhead low.

---

## 3. Win Detection & Line Extraction

The codebase uses **two distinct win-check paths** depending on whether the caller just placed a stone or is inspecting an arbitrary board state:

1. **Incremental 1-move check (`is_winning_move(Move move, Mark mark)`)** — *O(WIN_LEN) per axis*
   - Used inside `MinimaxStrategy::negamax`, `UCTStrategy` tree traversal, and rollouts immediately after `place(move, mark)`.
   - Checks the 4 axis directions defined by `kDr = {0, 1, 1, -1}` and `kDc = {1, 0, 1, 1}` (horizontal, vertical, main diagonal, anti-diagonal).
   - Walks both forward (`+1`) and backward (`-1`) from `move` while cells match `mark`. Returns `true` as soon as `count >= 5`.

2. **Full-board scan (`get_winning_line()` / `get_winner()`)** — *O(SIZE² × 4 × WIN_LEN)*
   - Used by `Agent::is_game_over()`, `--exp matchup` game loops, and `--serve` JSON responses (`winning_line` array of 5 `[row, col]` pairs).
   - Scans every cell `(r, c)` and checks forward `WIN_LEN` steps in each of the 4 directions `kDr`/`kDc`, returning the first 5-in-a-row coordinates found.
