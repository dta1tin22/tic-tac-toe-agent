#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "board.hpp"

struct MoveStat {
	Move move{-1, -1};
	int visits = 0;
	double wins = 0.0;
	double uct = 0.0;
	double eval = 0.0;
};

struct SearchResult {
	Move best_move{-1, -1};
	double eval = 0.0;  // Score from X's perspective
	uint64_t nodes = 0;
	double time_ms = 0.0;
	std::string algo_name;
	std::vector<MoveStat> top_moves;
};

class Strategy {
 public:
	virtual ~Strategy() = default;
	virtual Move choose_move(const Board&, Mark) = 0;

	virtual SearchResult search_with_stats(const Board& board, Mark mark) {
		auto t0 = std::chrono::steady_clock::now();
		SearchResult res;
		res.best_move = choose_move(board, mark);
		res.nodes = 1;
		res.algo_name = "Strategy";
		auto t1 = std::chrono::steady_clock::now();
		res.time_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
		return res;
	}
};
