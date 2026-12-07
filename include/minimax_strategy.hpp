#pragma once

#include "strategy.hpp"

class MinimaxStrategy : public Strategy {
 private:
	int max_depth;
	bool use_alpha_beta;

	int negamax(Board& board, int depth, int alpha, int beta, Mark current,
							int ply, uint64_t& nodes) const;

 public:
	explicit MinimaxStrategy(int depth = 3, bool use_alpha_beta = true);

	Move choose_move(const Board& board, Mark mark) override;
	SearchResult search_with_stats(const Board& board, Mark mark) override;

	static int evaluate_board(const Board& board, Mark perspective);
	static int score_move_local(const Board& board, Move move, Mark perspective);
};
