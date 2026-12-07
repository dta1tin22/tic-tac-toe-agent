#include "uct_strategy.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "minimax_strategy.hpp"

namespace {

constexpr int kWinMoveThreshold = 500000;
constexpr int kBlockMoveThreshold = 450000;

double score_to_prob(int score, double temp = 2000.0) {
	double x = static_cast<double>(score) / temp;
	if (x > 20.0) return 1.0;
	if (x < -20.0) return 0.0;
	return 1.0 / (1.0 + std::exp(-x));
}

// UCT(i) = W_i / N_i + c * sqrt(ln(N_parent) / N_i)
double compute_uct(double wins, int visits, int parent_visits, double c) {
	if (visits == 0) return std::numeric_limits<double>::infinity();
	double n = static_cast<double>(visits);
	double np = static_cast<double>(std::max(1, parent_visits));
	return (wins / n) + c * std::sqrt(std::log(np) / n);
}

// Sap xep ung vien theo diem heuristic (tang dan de pop_back lay nuoc tot nhat)
std::vector<Move> select_candidates(const Board& board, Mark player, int radius,
																		size_t max_count, bool use_heuristic,
																		std::mt19937& rng) {
	auto moves = board.get_candidate_moves(radius);
	if (!use_heuristic) {
		std::shuffle(moves.begin(), moves.end(), rng);
		return moves;
	}

	std::vector<std::pair<int, Move>> scored;
	scored.reserve(moves.size());
	for (const Move& m : moves) {
		scored.push_back({MinimaxStrategy::score_move_local(board, m, player), m});
	}
	std::sort(scored.begin(), scored.end(),
						[](const auto& a, const auto& b) { return a.first > b.first; });

	// Neu co nuoc thang ngay thi chi giu nuoc thang; neu co nuoc chan 4 thi chi
	// giu cac nuoc chan
	Board tmp = board;
	for (const auto& [sc, m] : scored) {
		if (sc < kWinMoveThreshold) break;
		tmp.place(m, player);
		bool win = tmp.is_winning_move(m, player);
		tmp.undo(m);
		if (win) return {m};
	}
	if (!scored.empty() && scored[0].first >= kBlockMoveThreshold) {
		std::vector<Move> forced;
		for (const auto& [sc, m] : scored) {
			if (sc >= kBlockMoveThreshold) forced.push_back(m);
		}
		std::reverse(forced.begin(), forced.end());
		return forced;
	}

	if (scored.size() > max_count) scored.resize(max_count);

	// Dao nguoc de pop_back() mo rong nuoc tot nhat truoc
	std::vector<Move> result;
	result.reserve(scored.size());
	for (auto it = scored.rbegin(); it != scored.rend(); ++it) {
		result.push_back(it->second);
	}
	return result;
}

struct MCTSNode {
	Move move;
	Mark player_just_moved;
	MCTSNode* parent;
	std::vector<std::unique_ptr<MCTSNode>> children;
	std::vector<Move> untried_moves;
	int visits = 0;
	double wins = 0.0;

	MCTSNode(Move move, Mark player_just_moved, MCTSNode* parent,
					 std::vector<Move>&& candidates)
			: move(move),
				player_just_moved(player_just_moved),
				parent(parent),
				untried_moves(std::move(candidates)) {}

	bool is_fully_expanded() const { return untried_moves.empty(); }

	MCTSNode* select_child(double c) const {
		MCTSNode* best = nullptr;
		double best_score = -std::numeric_limits<double>::infinity();
		for (const auto& child : children) {
			double uct = compute_uct(child->wins, child->visits, visits, c);
			if (uct > best_score) {
				best_score = uct;
				best = child.get();
			}
		}
		return best;
	}
};

// Rollout ngau nhien: chon nuoc ngau nhien trong vung lan can
double rollout_random(Board state, Mark current_player, std::mt19937& rng) {
	constexpr int kMaxSteps = 24;
	auto moves = state.get_candidate_moves(1);
	std::shuffle(moves.begin(), moves.end(), rng);

	int steps = 0;
	for (const Move& m : moves) {
		if (steps >= kMaxSteps) break;
		if (!state.is_valid_move(m)) continue;
		state.place(m, current_player);
		if (state.is_winning_move(m, current_player)) {
			return (current_player == Mark::X) ? 1.0 : 0.0;
		}
		++steps;
		current_player = opposite_mark(current_player);
	}
	return 0.5;
}

// Rollout heuristic: chon nuoc tot theo heuristic cuc bo + danh gia tai chan
// troi
double rollout_heuristic(Board state, Mark current_player, std::mt19937& rng) {
	constexpr int kMaxSteps = 6;
	std::uniform_real_distribution<double> prob(0.0, 1.0);

	// Khoi tao tap ung vien lan can 1 lan va cap nhat dan de tang toc
	auto moves = state.get_candidate_moves(1);
	bool in_list[Board::SIZE][Board::SIZE] = {{false}};
	for (const Move& m : moves) in_list[m.row][m.col] = true;

	for (int step = 0; step < kMaxSteps; ++step) {
		if (moves.empty()) return 0.5;

		size_t best1_idx = 0, best2_idx = 0;
		int sc1 = std::numeric_limits<int>::min();
		int sc2 = std::numeric_limits<int>::min();

		for (size_t i = 0; i < moves.size(); ++i) {
			int sc =
					MinimaxStrategy::score_move_local(state, moves[i], current_player);
			if (sc > sc1) {
				sc2 = sc1;
				best2_idx = best1_idx;
				sc1 = sc;
				best1_idx = i;
			} else if (sc > sc2) {
				sc2 = sc;
				best2_idx = i;
			}
		}

		size_t chosen_idx = best1_idx;
		if (moves.size() > 1 && sc1 < 70000 && prob(rng) < 0.08) {
			chosen_idx = best2_idx;
		}
		Move chosen = moves[chosen_idx];

		state.place(chosen, current_player);
		if (state.is_winning_move(chosen, current_player)) {
			return (current_player == Mark::X) ? 1.0 : 0.0;
		}

		// Xoa o vua danh va bo sung cac o trong lan can moi
		moves[chosen_idx] = moves.back();
		moves.pop_back();
		for (int dr = -1; dr <= 1; ++dr) {
			for (int dc = -1; dc <= 1; ++dc) {
				int nr = chosen.row + dr;
				int nc = chosen.col + dc;
				if (state.is_valid_move({nr, nc}) && !in_list[nr][nc]) {
					in_list[nr][nc] = true;
					moves.push_back({nr, nc});
				}
			}
		}

		current_player = opposite_mark(current_player);
	}

	int eval = MinimaxStrategy::evaluate_board(state, current_player);
	double p = score_to_prob(eval);
	return (current_player == Mark::X) ? p : (1.0 - p);
}

}	 // namespace

UCTStrategy::UCTStrategy(int iterations, double exploration_constant,
												 UctRolloutMode rollout_mode)
		: iterations(iterations),
			exploration_constant(exploration_constant),
			rollout_mode(rollout_mode) {}

SearchResult UCTStrategy::search_with_stats(const Board& board, Mark my_mark) {
	auto t0 = std::chrono::steady_clock::now();
	SearchResult res;

	const bool is_heuristic = (rollout_mode == UctRolloutMode::Heuristic);
	std::ostringstream name;
	name << "MCTS(" << (is_heuristic ? "heuristic" : "random")
			 << ",n=" << iterations << ",c=" << exploration_constant << ")";
	res.algo_name = name.str();

	auto all_candidates = board.get_candidate_moves(2);
	if (all_candidates.empty()) {
		throw std::runtime_error("No valid moves available");
	}

	auto finish_quick = [&](Move m, double eval_score, double wr) {
		res.best_move = m;
		res.nodes = 1;
		res.eval = eval_score;
		res.top_moves.push_back({m, 1, wr, wr, wr});
		auto t1 = std::chrono::steady_clock::now();
		res.time_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
		return res;
	};

	if (all_candidates.size() == 1) {
		return finish_quick(all_candidates[0], 0.0, 0.5);
	}

	Mark opp_mark = opposite_mark(my_mark);

	// Kiem tra thang ngay hoac chan thua ngay trong 1 nuoc
	Board tmp = board;
	for (const Move& m : all_candidates) {
		tmp.place(m, my_mark);
		bool win = tmp.is_winning_move(m, my_mark);
		tmp.undo(m);
		if (win) {
			return finish_quick(m, (my_mark == Mark::X) ? 100000.0 : -100000.0, 1.0);
		}
	}
	for (const Move& m : all_candidates) {
		tmp.place(m, opp_mark);
		bool opp_win = tmp.is_winning_move(m, opp_mark);
		tmp.undo(m);
		if (opp_win) {
			double ev =
					static_cast<double>(MinimaxStrategy::evaluate_board(board, Mark::X));
			return finish_quick(m, ev, 0.5);
		}
	}

	std::mt19937 rng(std::random_device{}());
	auto root_candidates =
			select_candidates(board, my_mark, 2, 12, is_heuristic, rng);

	auto root = std::make_unique<MCTSNode>(Move{-1, -1}, opp_mark, nullptr,
																				 std::move(root_candidates));

	for (int iter = 0; iter < iterations; ++iter) {
		Board state = board;
		MCTSNode* node = root.get();
		Mark winner = Mark::EMPTY;

		// 1. Selection (UCT)
		while (node->is_fully_expanded() && !node->children.empty()) {
			node = node->select_child(exploration_constant);
			state.place(node->move, node->player_just_moved);
			if (state.is_winning_move(node->move, node->player_just_moved)) {
				winner = node->player_just_moved;
				break;
			}
		}

		// 2. Expansion
		if (winner == Mark::EMPTY && !node->untried_moves.empty()) {
			Move next_move = node->untried_moves.back();
			node->untried_moves.pop_back();

			Mark next_player = opposite_mark(node->player_just_moved);
			state.place(next_move, next_player);
			if (state.is_winning_move(next_move, next_player)) {
				winner = next_player;
			}

			std::vector<Move> child_moves;
			if (winner == Mark::EMPTY) {
				Mark reply_player = opposite_mark(next_player);
				child_moves =
						select_candidates(state, reply_player, 1, 10, is_heuristic, rng);
			}

			auto child = std::make_unique<MCTSNode>(next_move, next_player, node,
																							std::move(child_moves));
			MCTSNode* child_ptr = child.get();
			node->children.push_back(std::move(child));
			node = child_ptr;
		}

		// 3. Simulation (Rollout) -> x_win_prob in [0, 1]
		double x_win_prob = 0.5;
		if (winner != Mark::EMPTY) {
			x_win_prob = (winner == Mark::X) ? 1.0 : 0.0;
		} else if (!state.is_full()) {
			Mark next_player = opposite_mark(node->player_just_moved);
			x_win_prob = is_heuristic ? rollout_heuristic(state, next_player, rng)
																: rollout_random(state, next_player, rng);
		}

		// 4. Backpropagation
		while (node != nullptr) {
			node->visits++;
			double reward = (node->player_just_moved == Mark::X) ? x_win_prob
																													 : (1.0 - x_win_prob);
			node->wins += reward;
			node = node->parent;
		}
	}

	// Chon nuoc co so lan tham N_i lon nhat (robust child)
	std::vector<MoveStat> stats;
	stats.reserve(root->children.size());

	const MCTSNode* best_child = nullptr;
	for (const auto& child : root->children) {
		if (!best_child || child->visits > best_child->visits ||
				(child->visits == best_child->visits &&
				 child->wins > best_child->wins)) {
			best_child = child.get();
		}

		MoveStat st;
		st.move = child->move;
		st.visits = child->visits;
		st.wins = child->wins;
		st.eval = child->visits > 0 ? (child->wins / child->visits) : 0.0;
		st.uct = compute_uct(child->wins, child->visits, root->visits,
												 exploration_constant);
		stats.push_back(st);
	}

	std::sort(stats.begin(), stats.end(),
						[](const MoveStat& a, const MoveStat& b) {
							if (a.visits != b.visits) return a.visits > b.visits;
							return a.eval > b.eval;
						});
	if (stats.size() > 8) stats.resize(8);

	auto t1 = std::chrono::steady_clock::now();
	res.best_move = best_child ? best_child->move : root->children.front()->move;
	if (best_child && best_child->visits > 0) {
		double wr = best_child->wins / best_child->visits;
		double x_prob = (my_mark == Mark::X) ? wr : (1.0 - wr);
		double clamped = std::clamp(x_prob, 0.001, 0.999);
		res.eval = 3000.0 * std::log(clamped / (1.0 - clamped));
	}
	res.nodes = static_cast<uint64_t>(iterations);
	res.time_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
	res.top_moves = std::move(stats);
	return res;
}

Move UCTStrategy::choose_move(const Board& board, Mark my_mark) {
	return search_with_stats(board, my_mark).best_move;
}
