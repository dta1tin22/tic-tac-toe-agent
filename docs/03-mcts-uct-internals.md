# 03 — MCTS-UCT Internals

Source: [include/uct_strategy.hpp](../include/uct_strategy.hpp), [src/uct_strategy.cpp](../src/uct_strategy.cpp)

## 1. Configuration & Pre-Search Tactical Shortcuts

`UCTStrategy` is configured with:
- `iterations` (default `1500`)
- `exploration_constant` $c$ (default `1.41421356`, i.e., $\approx \sqrt{2}$)
- `rollout_mode`: `UctRolloutMode::Random` or `UctRolloutMode::Heuristic`

Before building the MCTS tree, `UCTStrategy::search_with_stats` runs three fast-path checks on `board.get_candidate_moves(2)`:
1. **Single candidate**: if only 1 candidate exists, returns it immediately (`nodes = 1`).
2. **Immediate 1-move win**: if placing `my_mark` at any candidate triggers `is_winning_move`, returns immediately (`eval = ±100000.0`, `win_rate = 1.0`).
3. **Immediate 1-move block**: if placing `opp_mark` at any candidate triggers `is_winning_move`, returns that blocking move immediately (`eval = evaluate_board(board, Mark::X)`).

---

## 2. Tree Node Structure (`MCTSNode`)

Each `MCTSNode` stores:
- `move`: the `Move` that led to this node (`{-1, -1}` at root)
- `player_just_moved`: `Mark` of the player who played `move` (`opp_mark` at root)
- `parent`: raw non-owning pointer `MCTSNode*`
- `children`: `std::vector<std::unique_ptr<MCTSNode>>`
- `untried_moves`: `std::vector<Move>` stored in **reverse priority order** so `untried_moves.back()` / `pop_back()` expands the highest-scoring move first in $O(1)$
- `visits` ($N_i$) and `wins` ($W_i$, accumulated from `player_just_moved`'s perspective)

### Candidate Filtering (`select_candidates`)

- **Random mode** (`!is_heuristic`): shuffles all `get_candidate_moves(radius)` uniformly.
- **Heuristic mode** (`is_heuristic`): scores candidates with `MinimaxStrategy::score_move_local`:
  - If any move has `score >= kWinMoveThreshold` (`500000`) and passes `is_winning_move`, returns **only** that winning move.
  - Otherwise, if any move has `score >= kBlockMoveThreshold` (`450000`), keeps **only** those forced blocking moves.
  - Otherwise, keeps the top `max_count` moves (`12` at root with `radius = 2`; `10` at internal nodes with `radius = 1`) and reverses them for `pop_back()`.

---

## 3. The 4-Phase MCTS Loop

`UCTStrategy::search_with_stats` runs `iterations` iterations, each starting from a fresh stack copy `Board state = board`:

```mermaid
sequenceDiagram
    participant Loop as MCTS Loop (iter = 0..N-1)
    participant Tree as MCTSNode Tree
    participant Roll as Rollout (Random / Heuristic)

    Loop->>Tree: 1. Selection: descend while is_fully_expanded() && !children.empty()<br/>pick child maximizing compute_uct(W_i, N_i, N_p, c)
    Note over Tree: Stop early if node->move wins (winner != EMPTY)

    Loop->>Tree: 2. Expansion: if winner == EMPTY && !untried_moves.empty()<br/>pop_back() next_move, create child MCTSNode
    Note over Tree: Populate child_moves via select_candidates(radius=1, max=10)

    Loop->>Roll: 3. Simulation: if terminal -> x_win_prob in {0.0, 1.0}<br/>else rollout(state, next_player) -> x_win_prob in [0, 1]
    Roll-->>Loop: x_win_prob (from Mark::X perspective)

    Loop->>Tree: 4. Backpropagation: walk node -> parent to root<br/>node->visits++<br/>reward = (player_just_moved == X) ? x_win_prob : (1 - x_win_prob)<br/>node->wins += reward
```

### UCT Formula (`compute_uct`)

$$\text{UCT}(i) = \begin{cases} +\infty & \text{if } N_i = 0 \\ \frac{W_i}{N_i} + c \cdot \sqrt{\frac{\ln(\max(1, N_p))}{N_i}} & \text{if } N_i > 0 \end{cases}$$

---

## 4. Rollout Modes Compared

| Property | `rollout_random` (`UctRolloutMode::Random`) | `rollout_heuristic` (`UctRolloutMode::Heuristic`) |
| :--- | :--- | :--- |
| **Candidate neighborhood** | `get_candidate_moves(1)` shuffled once | `get_candidate_moves(1)` maintained incrementally via `in_list[30][30]` |
| **Max rollout depth** | `kMaxSteps = 24` | `kMaxSteps = 6` |
| **Move selection per step** | Uniform random from shuffled list | Top-1 by `score_move_local` (with `8%` chance of Top-2 when `sc1 < 70000`) |
| **Non-terminal cutoff value** | `0.5` (draw / unknown) | `score_to_prob(evaluate_board(state, current_player), temp = 2000.0)` |

In `rollout_heuristic`, if no 5-in-a-row occurs within `6` plies, the horizon position is evaluated by `MinimaxStrategy::evaluate_board` and mapped to a win probability via a clamped logistic sigmoid:

$$p = \frac{1}{1 + e^{-\text{eval} / 2000.0}}$$

and converted to `Mark::X`'s perspective (`p` if `current_player == Mark::X`, else `1.0 - p`).

---

## 5. Final Move Selection & Inspector Stats

After all `iterations` complete:
1. **Robust child selection**: picks the root child with the highest visit count `visits` ($N_i$), breaking ties by `wins` ($W_i$).
2. **Top-8 Inspector table**: sorts root children by `(visits desc, win_rate desc)` and truncates to `8` entries in `SearchResult::top_moves`.
3. **Evaluation bar conversion**: converts the chosen child's win rate from `Mark::X`'s perspective (`x_prob`, clamped to `[0.001, 0.999]`) into a centipawn-like log-odds score:
   $$\text{eval} = 3000.0 \cdot \ln\left(\frac{x\_prob}{1 - x\_prob}\right)$$
