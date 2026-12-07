#pragma once

#include "strategy.hpp"

enum class UctRolloutMode { Random, Heuristic };

class UCTStrategy : public Strategy {
 private:
	int iterations;
	double exploration_constant;
	UctRolloutMode rollout_mode;

 public:
	UCTStrategy(int iterations = 1500, double exploration_constant = 1.41421356,
							UctRolloutMode rollout_mode = UctRolloutMode::Heuristic);

	Move choose_move(const Board& board, Mark mark) override;
	SearchResult search_with_stats(const Board& board, Mark mark) override;
};
