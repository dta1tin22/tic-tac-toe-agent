#include "board.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace {
constexpr int kDr[4] = {0, 1, 1, -1};
constexpr int kDc[4] = {1, 0, 1, 1};
}	 // namespace

Board::Board() {
	for (auto& row : grid) {
		row.fill(Mark::EMPTY);
	}
}

bool Board::place(Move move, Mark mark) {
	if (!is_valid_move(move)) return false;
	grid[move.row][move.col] = mark;
	return true;
}

void Board::undo(Move move) {
	if (is_in_bounds(move)) {
		grid[move.row][move.col] = Mark::EMPTY;
	}
}

bool Board::is_in_bounds(Move move) const {
	return move.row >= 0 && move.row < SIZE && move.col >= 0 && move.col < SIZE;
}

bool Board::is_valid_move(Move move) const {
	return is_in_bounds(move) && grid[move.row][move.col] == Mark::EMPTY;
}

Mark Board::at(int row, int col) const {
	if (!is_in_bounds({row, col})) return Mark::EMPTY;
	return grid[row][col];
}

std::vector<Move> Board::get_empty_moves() const {
	std::vector<Move> empty_moves;
	for (int r = 0; r < SIZE; ++r) {
		for (int c = 0; c < SIZE; ++c) {
			if (grid[r][c] == Mark::EMPTY) {
				empty_moves.push_back({r, c});
			}
		}
	}
	return empty_moves;
}

std::vector<Move> Board::get_candidate_moves(int radius) const {
	bool near[SIZE][SIZE] = {{false}};
	bool has_stone = false;

	for (int r = 0; r < SIZE; ++r) {
		for (int c = 0; c < SIZE; ++c) {
			if (grid[r][c] == Mark::EMPTY) continue;
			has_stone = true;
			int r0 = std::max(0, r - radius);
			int r1 = std::min(SIZE - 1, r + radius);
			int c0 = std::max(0, c - radius);
			int c1 = std::min(SIZE - 1, c + radius);
			for (int nr = r0; nr <= r1; ++nr) {
				for (int nc = c0; nc <= c1; ++nc) {
					near[nr][nc] = true;
				}
			}
		}
	}

	if (!has_stone) {
		return {{SIZE / 2, SIZE / 2}};
	}

	std::vector<Move> moves;
	for (int r = 0; r < SIZE; ++r) {
		for (int c = 0; c < SIZE; ++c) {
			if (near[r][c] && grid[r][c] == Mark::EMPTY) {
				moves.push_back({r, c});
			}
		}
	}
	return moves.empty() ? get_empty_moves() : moves;
}

bool Board::is_winning_move(Move move, Mark mark) const {
	if (mark == Mark::EMPTY || !is_in_bounds(move)) return false;
	for (int d = 0; d < 4; ++d) {
		int count = 1;
		for (int dir : {1, -1}) {
			int r = move.row + dir * kDr[d];
			int c = move.col + dir * kDc[d];
			while (is_in_bounds({r, c}) && grid[r][c] == mark) {
				++count;
				r += dir * kDr[d];
				c += dir * kDc[d];
			}
		}
		if (count >= WIN_LEN) return true;
	}
	return false;
}

std::vector<Move> Board::get_winning_line() const {
	for (int r = 0; r < SIZE; ++r) {
		for (int c = 0; c < SIZE; ++c) {
			Mark m = grid[r][c];
			if (m == Mark::EMPTY) continue;

			for (int d = 0; d < 4; ++d) {
				int end_r = r + kDr[d] * (WIN_LEN - 1);
				int end_c = c + kDc[d] * (WIN_LEN - 1);
				if (!is_in_bounds({end_r, end_c})) continue;

				int k = 1;
				while (k < WIN_LEN && grid[r + kDr[d] * k][c + kDc[d] * k] == m) {
					++k;
				}
				if (k == WIN_LEN) {
					std::vector<Move> line;
					for (int i = 0; i < WIN_LEN; ++i) {
						line.push_back({r + kDr[d] * i, c + kDc[d] * i});
					}
					return line;
				}
			}
		}
	}
	return {};
}

Mark Board::get_winner() const {
	auto line = get_winning_line();
	return line.empty() ? Mark::EMPTY : grid[line[0].row][line[0].col];
}

bool Board::is_full() const {
	for (int r = 0; r < SIZE; ++r) {
		for (int c = 0; c < SIZE; ++c) {
			if (grid[r][c] == Mark::EMPTY) return false;
		}
	}
	return true;
}

std::string Board::to_string() const {
	std::string s;
	s.reserve(SIZE * SIZE);
	for (int r = 0; r < SIZE; ++r) {
		for (int c = 0; c < SIZE; ++c) {
			if (grid[r][c] == Mark::X)
				s.push_back('X');
			else if (grid[r][c] == Mark::O)
				s.push_back('O');
			else
				s.push_back('.');
		}
	}
	return s;
}

bool Board::from_string(const std::string& state) {
	if (static_cast<int>(state.size()) != SIZE * SIZE) return false;
	for (int i = 0; i < SIZE * SIZE; ++i) {
		int r = i / SIZE;
		int c = i % SIZE;
		char ch = state[i];
		if (ch == 'X' || ch == 'x')
			grid[r][c] = Mark::X;
		else if (ch == 'O' || ch == 'o')
			grid[r][c] = Mark::O;
		else if (ch == '.')
			grid[r][c] = Mark::EMPTY;
		else
			return false;
	}
	return true;
}
