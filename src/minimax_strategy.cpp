#include "minimax_strategy.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {

constexpr int kWinScore = 1000000;
constexpr int kInf = 10000000;
constexpr size_t kMaxBranch = 50;
constexpr int kDr[4] = {0, 1, 1, -1};
constexpr int kDc[4] = {1, 0, 1, 1};

int pattern_weight(int count, int open_ends) {
	if (count >= 5) return 500000;
	if (open_ends == 0) return 0;
	switch (count) {
		case 4:
			return (open_ends == 2) ? 80000 : 12000;
		case 3:
			return (open_ends == 2) ? 6000 : 800;
		case 2:
			return (open_ends == 2) ? 350 : 60;
		case 1:
			return (open_ends == 2) ? 15 : 3;
		default:
			return 0;
	}
}

int score_lines_for(const Board& board, Mark mark) {
	int total = 0;
	constexpr int kCenter = Board::SIZE / 2;

	for (int r = 0; r < Board::SIZE; ++r) {
		for (int c = 0; c < Board::SIZE; ++c) {
			if (board.at(r, c) != mark) continue;

			int dist = std::abs(r - kCenter) + std::abs(c - kCenter);
			total += std::max(0, Board::SIZE - dist);

			for (int d = 0; d < 4; ++d) {
				int pr = r - kDr[d], pc = c - kDc[d];
				if (board.is_in_bounds({pr, pc}) && board.at(pr, pc) == mark) continue;

				int count = 0;
				int nr = r, nc = c;
				while (board.is_in_bounds({nr, nc}) && board.at(nr, nc) == mark) {
					++count;
					nr += kDr[d];
					nc += kDc[d];
				}

				int open_ends = 0;
				if (board.is_in_bounds({pr, pc}) && board.at(pr, pc) == Mark::EMPTY)
					++open_ends;
				if (board.is_in_bounds({nr, nc}) && board.at(nr, nc) == Mark::EMPTY)
					++open_ends;

				total += pattern_weight(count, open_ends);
			}
		}
	}
	return total;
}

int local_line_score(const Board& board, Move m, Mark mark) {
	int score = 0;
	for (int d = 0; d < 4; ++d) {
		int count = 1;
		int open_ends = 0;

		for (int dir : {1, -1}) {
			int r = m.row + dir * kDr[d];
			int c = m.col + dir * kDc[d];
			while (board.is_in_bounds({r, c}) && board.at(r, c) == mark) {
				++count;
				r += dir * kDr[d];
				c += dir * kDc[d];
			}
			if (board.is_in_bounds({r, c}) && board.at(r, c) == Mark::EMPTY) {
				++open_ends;
			}
		}
		score += pattern_weight(count, open_ends);
	}
	return score;
}

std::vector<Move> ordered_candidates(const Board& board, Mark current) {
	auto moves = board.get_candidate_moves(2);
	std::sort(moves.begin(), moves.end(), [&](Move a, Move b) {
		return MinimaxStrategy::score_move_local(board, a, current) >
					 MinimaxStrategy::score_move_local(board, b, current);
	});
	if (moves.size() > kMaxBranch) moves.resize(kMaxBranch);
	return moves;
}

}	 // namespace

MinimaxStrategy::MinimaxStrategy(int depth, bool use_alpha_beta)
		: max_depth(depth), use_alpha_beta(use_alpha_beta) {}

int MinimaxStrategy::evaluate_board(const Board& board, Mark perspective) {
	Mark opp = opposite_mark(perspective);
	// perspective la ben sap di nuoc tiep theo nen duoc cong loi the tempo
	return static_cast<int>(1.15 * score_lines_for(board, perspective)) -
				 score_lines_for(board, opp);
}

int MinimaxStrategy::score_move_local(const Board& board, Move move,
																			Mark perspective) {
	Mark opp = opposite_mark(perspective);
	int attack = local_line_score(board, move, perspective);
	int defense = local_line_score(board, move, opp);
	constexpr int kCenter = Board::SIZE / 2;
	int center = std::max(0, Board::SIZE - (std::abs(move.row - kCenter) +
																					std::abs(move.col - kCenter)));
	return attack + static_cast<int>(0.9 * defense) + center;
}

int MinimaxStrategy::negamax(Board& board, int depth, int alpha, int beta,
														 Mark current, int ply, uint64_t& nodes) const {
	++nodes;
	if (depth == 0) return evaluate_board(board, current);

	auto moves = ordered_candidates(board, current);
	if (moves.empty()) return 0;

	int best = -kInf;
	Mark next = opposite_mark(current);

	for (Move m : moves) {
		board.place(m, current);
		int score =
				board.is_winning_move(m, current)
						? (kWinScore - ply)
						: -negamax(board, depth - 1, -beta, -alpha, next, ply + 1, nodes);
		board.undo(m);

		if (score > best) best = score;
		if (use_alpha_beta) {
			if (score > alpha) alpha = score;
			if (alpha >= beta) break;
		}
	}
	return best;
}

SearchResult MinimaxStrategy::search_with_stats(const Board& board, Mark mark) {
	auto t0 = std::chrono::steady_clock::now();
	SearchResult res;

	std::ostringstream name;
	name << (use_alpha_beta ? "AlphaBeta" : "Minimax") << "(d=" << max_depth
			 << ")";
	res.algo_name = name.str();

	auto moves = ordered_candidates(board, mark);
	if (moves.empty()) {
		throw std::runtime_error("No valid moves available");
	}

	Board work = board;
	uint64_t nodes = 0;
	int alpha = -kInf;
	int beta = kInf;
	int best_score = -kInf;
	Move best_move = moves[0];
	Mark opp = opposite_mark(mark);

	std::vector<MoveStat> stats;
	stats.reserve(moves.size());

	for (Move m : moves) {
		work.place(m, mark);
		int score =
				work.is_winning_move(m, mark)
						? kWinScore
						: -negamax(work, max_depth - 1, -beta, -alpha, opp, 1, nodes);
		work.undo(m);

		MoveStat st;
		st.move = m;
		st.eval = static_cast<double>(score);
		stats.push_back(st);

		if (score > best_score) {
			best_score = score;
			best_move = m;
		}
		if (use_alpha_beta && score > alpha) {
			alpha = score;
		}
	}

	std::sort(
			stats.begin(), stats.end(),
			[](const MoveStat& a, const MoveStat& b) { return a.eval > b.eval; });
	if (stats.size() > 8) stats.resize(8);

	auto t1 = std::chrono::steady_clock::now();
	res.best_move = best_move;
	res.eval = (mark == Mark::X) ? static_cast<double>(best_score)
															 : static_cast<double>(-best_score);
	res.nodes = nodes;
	res.time_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
	res.top_moves = std::move(stats);
	return res;
}

Move MinimaxStrategy::choose_move(const Board& board, Mark mark) {
	return search_with_stats(board, mark).best_move;
}
