# 02 — Minimax, Alpha-Beta Pruning & Heuristic Evaluation

Source: [include/minimax_strategy.hpp](../include/minimax_strategy.hpp), [src/minimax_strategy.cpp](../src/minimax_strategy.cpp)

## 1. Negamax Search & Alpha-Beta Pruning

`MinimaxStrategy` implements Minimax in **Negamax** form (`MinimaxStrategy::negamax`), controlled by `max_depth` (default `3`) and `use_alpha_beta` (default `true`):

- `kWinScore = 1000000`, `kInf = 10000000`
- `kMaxBranch = 16` (maximum candidate moves explored per ply)

### How a Search Step Executes

```mermaid
flowchart TD
    Root["search_with_stats(board, mark)<br/>alpha = -kInf, beta = +kInf"] --> Cand["ordered_candidates(board, mark)<br/>radius=2, sorted by score_move_local, cap=16"]
    Cand --> Loop["For each move m in candidates"]
    Loop --> Place["work.place(m, mark)"]
    Place --> Win{"work.is_winning_move(m, mark)?"}
    Win -->|Yes| WinScore["score = kWinScore"]
    Win -->|No| Recurse["score = -negamax(work, max_depth - 1, -beta, -alpha, opp, ply=1, nodes)"]
    WinScore --> Undo["work.undo(m)"]
    Recurse --> Undo
    Undo --> UpdateBest["Update best_score / best_move"]
    UpdateBest --> AB{"use_alpha_beta && score > alpha?"}
    AB -->|Yes| SetAlpha["alpha = score"]
    AB -->|No| NextMove["Next move"]
    SetAlpha --> NextMove
```

Inside `negamax(board, depth, alpha, beta, current, ply, nodes)`:
1. Increments `nodes` on entry.
2. **Leaf cutoff**: if `depth == 0`, returns `evaluate_board(board, current)`.
3. Generates up to `16` ordered candidates via `ordered_candidates(board, current)`. If empty, returns `0`.
4. For each candidate `m`:
   - Places `current` on `board`.
   - If `is_winning_move(m, current)`, evaluates to `kWinScore - ply` (preferring faster wins and slower losses).
   - Otherwise recurses with negated bounds: `-negamax(board, depth - 1, -beta, -alpha, next, ply + 1, nodes)`.
   - Undoes `m`.
5. **Alpha-Beta cutoff**: when `use_alpha_beta` is `true`, updates `alpha = max(alpha, score)` and breaks out of the move loop as soon as `alpha >= beta`.
6. **Perspective normalization**: `SearchResult::eval` is always reported from `X`'s perspective (`best_score` if `mark == Mark::X`, `-best_score` if `mark == Mark::O`) so the Web UI evaluation bar remains consistent regardless of side to move.

---

## 2. Move Ordering (`ordered_candidates` & `score_move_local`)

Alpha-Beta pruning efficiency depends heavily on searching strong moves first. Before expanding any node, `ordered_candidates` calls `Board::get_candidate_moves(2)`, sorts moves descending by `MinimaxStrategy::score_move_local(board, m, current)`, and truncates to `kMaxBranch = 16`.

`score_move_local(board, move, perspective)` computes:

$$\text{local\_score} = \text{attack} + \lfloor 0.9 \times \text{defense} \rfloor + \text{center\_bonus}$$

- `attack = local_line_score(board, move, perspective)`: measures the contiguous run length and open ends formed *if* `perspective` plays at `move` across all 4 axes.
- `defense = local_line_score(board, move, opp)`: measures the threat blocked *if* `opp` had played at `move` (weighted at `0.9` so immediate winning attacks outrank blocks of equal length).
- `center_bonus = max(0, 30 - (|row - 15| + |col - 15|))`: Manhattan distance tie-breaker toward the board center `(15, 15)`.

> **Cross-strategy reuse**: `UCTStrategy` also calls `MinimaxStrategy::score_move_local` and `MinimaxStrategy::evaluate_board` for heuristic candidate ordering and heuristic rollout leaf evaluation.

---

## 3. Static Board Evaluation (`evaluate_board`)

`MinimaxStrategy::evaluate_board(board, perspective)` evaluates a non-terminal position from `perspective`'s point of view (the side about to move):

$$\text{eval} = \lfloor 1.15 \times \text{score\_lines\_for}(board, perspective) \rfloor - \text{score\_lines\_for}(board, opp)$$

The `1.15` multiplier grants a **tempo bonus** to the player with the initiative.

### Pattern Weight Table (`pattern_weight`)

`score_lines_for` scans every stone on the `30×30` board. To avoid double-counting a contiguous run, it skips any cell whose predecessor `(r - kDr[d], c - kDc[d])` has the same `mark`. For each maximal contiguous run of length `count` with `open_ends` $\in \{0, 1, 2\}$ empty adjacent endpoints:

| Run Length (`count`) | `open_ends == 2` (Open) | `open_ends == 1` (Half-open) | `open_ends == 0` (Blocked) |
| :---: | :---: | :---: | :---: |
| `>= 5` | `500000` | `500000` | `500000` |
| `4` | `80000` | `12000` | `0` |
| `3` | `6000` | `800` | `0` |
| `2` | `350` | `60` | `0` |
| `1` | `15` | `3` | `0` |

Additionally, each stone receives a small positional bonus `max(0, 30 - (|r - 15| + |c - 15|))`.
