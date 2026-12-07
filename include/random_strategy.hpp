#pragma once

#include <random>

#include "strategy.hpp"

class RandomStrategy : public Strategy {
 private:
	std::mt19937 rng;

 public:
	explicit RandomStrategy(int seed = 42);
	Move choose_move(const Board& board, Mark mark) override;
};
