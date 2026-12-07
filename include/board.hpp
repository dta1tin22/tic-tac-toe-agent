#pragma once

#include <array>
#include <string>
#include <vector>

enum class Mark { X, O, EMPTY };

inline Mark opposite_mark(Mark mark) {
	return mark == Mark::X ? Mark::O : Mark::X;
}

struct Move {
	int row;
	int col;
};

class Board {
 public:
	static constexpr int SIZE = 30;
	static constexpr int WIN_LEN = 5;

 private:
	std::array<std::array<Mark, SIZE>, SIZE> grid;

 public:
	Board();
	bool place(Move move, Mark mark);
	void undo(Move move);
	bool is_in_bounds(Move move) const;
	bool is_valid_move(Move move) const;
	Mark at(int row, int col) const;

	std::vector<Move> get_empty_moves() const;
	std::vector<Move> get_candidate_moves(int radius = 2) const;

	bool is_winning_move(Move move, Mark mark) const;
	Mark get_winner() const;
	std::vector<Move> get_winning_line() const;
	bool is_full() const;

	std::string to_string() const;
	bool from_string(const std::string& state);
};
