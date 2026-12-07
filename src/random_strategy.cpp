#include "random_strategy.hpp"

#include <stdexcept>

RandomStrategy::RandomStrategy(int seed) : rng(static_cast<unsigned>(seed)) {}

Move RandomStrategy::choose_move(const Board& board, Mark) {
	std::vector<Move> valid_moves = board.get_empty_moves();
	if (valid_moves.empty()) {
		throw std::runtime_error("No valid moves available");
	}
	std::uniform_int_distribution<size_t> dist(0, valid_moves.size() - 1);
	return valid_moves[dist(rng)];
}
