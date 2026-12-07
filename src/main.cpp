#include <atomic>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "agent.hpp"
#include "argparse.hpp"
#include "board.hpp"
#include "minimax_strategy.hpp"
#include "random_strategy.hpp"
#include "uct_strategy.hpp"

namespace {

Move get_opponent_move() {
	int row, col;
	std::cin >> row >> col;
	return Move{row, col};
}

void print_move(const Move& move) {
	std::cout << move.row << " " << move.col << std::endl;
}

std::string trim(const std::string& s) {
	size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return "";
	size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

Mark parse_mark(const std::string& s) {
	return (s == "O" || s == "o") ? Mark::O : Mark::X;
}

std::unique_ptr<Strategy> create_strategy(const std::string& spec, int seed) {
	std::vector<std::string> parts;
	std::stringstream ss(spec);
	std::string item;
	while (std::getline(ss, item, ':')) parts.push_back(item);

	std::string algo = parts.empty() ? "mcts_heuristic" : parts[0];
	if (algo == "random") {
		return std::make_unique<RandomStrategy>(seed);
	}
	if (algo == "minimax") {
		int depth = (parts.size() > 1) ? std::stoi(parts[1]) : 2;
		return std::make_unique<MinimaxStrategy>(depth, false);
	}
	if (algo == "alphabeta") {
		int depth = (parts.size() > 1) ? std::stoi(parts[1]) : 3;
		return std::make_unique<MinimaxStrategy>(depth, true);
	}
	if (algo == "mcts_random" || algo == "mcts_heuristic") {
		int iters = (parts.size() > 1) ? std::stoi(parts[1]) : 1500;
		double c = (parts.size() > 2) ? std::stod(parts[2]) : 1.41421356;
		UctRolloutMode mode = (algo == "mcts_random") ? UctRolloutMode::Random
																									: UctRolloutMode::Heuristic;
		return std::make_unique<UCTStrategy>(iters, c, mode);
	}
	return std::make_unique<UCTStrategy>();
}

std::string board_status(const Board& b) {
	Mark w = b.get_winner();
	if (w == Mark::X) return "x_win";
	if (w == Mark::O) return "o_win";
	if (b.is_full()) return "draw";
	return "ongoing";
}

void write_board_fields(std::ostringstream& oss, const Board& b) {
	auto line = b.get_winning_line();
	oss << "\"board\":\"" << b.to_string() << "\","
			<< "\"status\":\"" << board_status(b) << "\","
			<< "\"static_eval\":" << MinimaxStrategy::evaluate_board(b, Mark::X)
			<< ",\"winning_line\":[";
	for (size_t i = 0; i < line.size(); ++i) {
		if (i > 0) oss << ',';
		oss << "[" << line[i].row << "," << line[i].col << "]";
	}
	oss << "]";
}

void run_serve_mode() {
	std::string line;
	while (std::getline(std::cin, line)) {
		line = trim(line);
		if (line.empty()) continue;

		std::istringstream iss(line);
		std::string cmd;
		iss >> cmd;
		if (cmd == "quit" || cmd == "exit") break;

		if (cmd == "state") {
			std::string state_str;
			iss >> state_str;
			Board b;
			if (!state_str.empty() && !b.from_string(state_str)) {
				std::cout << "{\"ok\":false,\"error\":\"Invalid board string\"}\n"
									<< std::flush;
				continue;
			}
			std::ostringstream oss;
			oss << "{\"ok\":true,";
			write_board_fields(oss, b);
			oss << "}";
			std::cout << oss.str() << "\n" << std::flush;
		} else if (cmd == "apply") {
			int r = -1, c = -1;
			std::string mark_str, state_str;
			iss >> r >> c >> mark_str >> state_str;
			Board b;
			if (!state_str.empty() && !b.from_string(state_str)) {
				std::cout << "{\"ok\":false,\"error\":\"Invalid board string\"}\n"
									<< std::flush;
				continue;
			}
			if (board_status(b) != "ongoing" ||
					!b.place({r, c}, parse_mark(mark_str))) {
				std::cout << "{\"ok\":false,\"error\":\"Illegal move\"}\n"
									<< std::flush;
				continue;
			}
			std::ostringstream oss;
			oss << "{\"ok\":true,\"move\":[" << r << "," << c << "],";
			write_board_fields(oss, b);
			oss << "}";
			std::cout << oss.str() << "\n" << std::flush;
		} else if (cmd == "search") {
			std::string spec, mark_str, state_str;
			iss >> spec >> mark_str >> state_str;
			Board b;
			if (!state_str.empty() && !b.from_string(state_str)) {
				std::cout << "{\"ok\":false,\"error\":\"Invalid board string\"}\n"
									<< std::flush;
				continue;
			}
			if (board_status(b) != "ongoing") {
				std::ostringstream oss;
				oss << "{\"ok\":true,\"move\":[-1,-1],\"nodes\":0,\"time_ms\":0,"
							 "\"eval\":0,\"top_moves\":[],";
				write_board_fields(oss, b);
				oss << "}";
				std::cout << oss.str() << "\n" << std::flush;
				continue;
			}
			Mark m = parse_mark(mark_str);
			auto strat = create_strategy(spec, 42);
			SearchResult res = strat->search_with_stats(b, m);
			b.place(res.best_move, m);

			std::ostringstream oss;
			oss << std::fixed << std::setprecision(4);
			oss << "{\"ok\":true,"
					<< "\"algo\":\"" << res.algo_name << "\","
					<< "\"move\":[" << res.best_move.row << "," << res.best_move.col
					<< "],"
					<< "\"eval\":" << res.eval << ","
					<< "\"nodes\":" << res.nodes << ","
					<< "\"time_ms\":" << res.time_ms << ","
					<< "\"top_moves\":[";
			for (size_t i = 0; i < res.top_moves.size(); ++i) {
				const auto& st = res.top_moves[i];
				if (i > 0) oss << ',';
				double uct_safe = std::isfinite(st.uct) ? st.uct : 9999.0;
				oss << "{\"row\":" << st.move.row << ",\"col\":" << st.move.col
						<< ",\"visits\":" << st.visits << ",\"wins\":" << st.wins
						<< ",\"win_rate\":" << (st.visits > 0 ? st.wins / st.visits : 0.0)
						<< ",\"uct\":" << uct_safe << ",\"eval\":" << st.eval << "}";
			}
			oss << "],";
			write_board_fields(oss, b);
			oss << "}";
			std::cout << oss.str() << "\n" << std::flush;
		} else {
			std::cout << "{\"ok\":false,\"error\":\"Unknown command\"}\n"
								<< std::flush;
		}
	}
}

struct MatchupStats {
	int p1_wins = 0, p2_wins = 0, draws = 0;
	double p1_avg_ms = 0.0, p2_avg_ms = 0.0;
	double p1_avg_nodes = 0.0, p2_avg_nodes = 0.0;
};

MatchupStats run_matchup(const std::string& p1_spec, const std::string& p2_spec,
												 int num_games, int num_threads) {
	std::atomic<int> next_game{0};
	std::mutex mtx;
	int p1_wins = 0, p2_wins = 0, draws = 0;
	double p1_time = 0, p2_time = 0;
	uint64_t p1_nodes = 0, p2_nodes = 0, p1_moves = 0, p2_moves = 0;

	auto worker = [&]() {
		while (true) {
			int g = next_game.fetch_add(1);
			if (g >= num_games) break;

			bool p1_is_x = (g % 2 == 0);
			auto s1 = create_strategy(p1_spec, 1000 + g * 2);
			auto s2 = create_strategy(p2_spec, 1000 + g * 2 + 1);

			Board b;
			Mark turn = Mark::X;
			double lt1 = 0, lt2 = 0;
			uint64_t ln1 = 0, ln2 = 0, lm1 = 0, lm2 = 0;

			while (b.get_winner() == Mark::EMPTY && !b.is_full()) {
				bool p1_turn = (turn == Mark::X) ? p1_is_x : !p1_is_x;
				SearchResult r = p1_turn ? s1->search_with_stats(b, turn)
																 : s2->search_with_stats(b, turn);
				b.place(r.best_move, turn);
				if (p1_turn) {
					lt1 += r.time_ms;
					ln1 += r.nodes;
					++lm1;
				} else {
					lt2 += r.time_ms;
					ln2 += r.nodes;
					++lm2;
				}
				turn = (turn == Mark::X) ? Mark::O : Mark::X;
			}

			Mark w = b.get_winner();
			std::lock_guard<std::mutex> lock(mtx);
			if (w == Mark::EMPTY)
				++draws;
			else if ((w == Mark::X && p1_is_x) || (w == Mark::O && !p1_is_x))
				++p1_wins;
			else
				++p2_wins;

			p1_time += lt1;
			p2_time += lt2;
			p1_nodes += ln1;
			p2_nodes += ln2;
			p1_moves += lm1;
			p2_moves += lm2;
		}
	};

	int threads = std::max(1, std::min(num_threads, num_games));
	std::vector<std::thread> pool;
	for (int i = 0; i < threads; ++i) pool.emplace_back(worker);
	for (auto& t : pool) t.join();

	MatchupStats ms;
	ms.p1_wins = p1_wins;
	ms.p2_wins = p2_wins;
	ms.draws = draws;
	ms.p1_avg_ms = p1_moves > 0 ? p1_time / static_cast<double>(p1_moves) : 0.0;
	ms.p2_avg_ms = p2_moves > 0 ? p2_time / static_cast<double>(p2_moves) : 0.0;
	ms.p1_avg_nodes = p1_moves > 0 ? static_cast<double>(p1_nodes) /
																			 static_cast<double>(p1_moves)
																 : 0.0;
	ms.p2_avg_nodes = p2_moves > 0 ? static_cast<double>(p2_nodes) /
																			 static_cast<double>(p2_moves)
																 : 0.0;
	return ms;
}

void run_pruning_benchmark(const std::string& out_csv) {
	// Midgame position near center with 6 stones placed
	constexpr int mid_c = Board::SIZE / 2;
	Board mid;
	mid.place({mid_c, mid_c}, Mark::X);
	mid.place({mid_c, mid_c + 1}, Mark::O);
	mid.place({mid_c + 1, mid_c}, Mark::X);
	mid.place({mid_c + 1, mid_c + 1}, Mark::O);
	mid.place({mid_c - 1, mid_c}, Mark::X);
	mid.place({mid_c + 2, mid_c + 1}, Mark::O);

	std::ofstream ofs(out_csv);
	std::ostream& out = out_csv.empty() ? std::cout : ofs;
	out << "algo,depth,nodes,time_ms,best_move,eval\n";

	std::vector<std::pair<std::string, int>> configs = {
			{"minimax", 2},		{"alphabeta", 2}, {"minimax", 3},
			{"alphabeta", 3}, {"minimax", 4},		{"alphabeta", 4},
	};
	for (const auto& [algo, depth] : configs) {
		auto s = create_strategy(algo + ":" + std::to_string(depth), 42);
		SearchResult r = s->search_with_stats(mid, Mark::X);
		out << algo << "," << depth << "," << r.nodes << "," << std::fixed
				<< std::setprecision(2) << r.time_ms << "," << r.best_move.row << "_"
				<< r.best_move.col << "," << r.eval << "\n";
		if (!out_csv.empty()) {
			std::cout << "[pruning] " << algo << " d=" << depth
								<< " -> nodes=" << r.nodes << ", time=" << r.time_ms << " ms\n";
		}
	}
}

void run_uct_sweep(int games, int threads, const std::string& opp,
									 const std::string& rollout, const std::string& out_csv) {
	std::vector<double> cs = {0.5, 1.0, 1.4, 2.0};
	std::vector<int> iters_list = {100, 300, 500, 1000};

	std::ofstream ofs(out_csv);
	std::ostream& out = out_csv.empty() ? std::cout : ofs;
	out << "rollout,c,iterations,opponent,games,wins,draws,losses,win_rate,score_"
				 "rate,avg_time_ms\n";

	for (double c : cs) {
		for (int iters : iters_list) {
			std::ostringstream spec;
			spec << "mcts_" << rollout << ":" << iters << ":" << c;
			auto ms = run_matchup(spec.str(), opp, games, threads);
			double wr = static_cast<double>(ms.p1_wins) / games;
			double sr = (ms.p1_wins + 0.5 * ms.draws) / games;
			out << rollout << "," << c << "," << iters << "," << opp << "," << games
					<< "," << ms.p1_wins << "," << ms.draws << "," << ms.p2_wins << ","
					<< std::fixed << std::setprecision(4) << wr << "," << sr << ","
					<< std::setprecision(2) << ms.p1_avg_ms << "\n";
			if (!out_csv.empty()) {
				std::cout << "[uct-sweep] c=" << c << " iters=" << iters
									<< " -> W/D/L=" << ms.p1_wins << "/" << ms.draws << "/"
									<< ms.p2_wins << " (avg=" << ms.p1_avg_ms << " ms)\n";
			}
		}
	}
}

}	 // namespace

int main(int argc, char* argv[]) {
	// Fast-path for --serve and --exp modes (preserving argparse for -f/--first)
	if (argc >= 2 && std::string(argv[1]) == "--serve") {
		run_serve_mode();
		return 0;
	}
	if (argc >= 3 && std::string(argv[1]) == "--exp") {
		std::string exp_type = argv[2];
		std::string p1 = "mcts_heuristic:500:1.4";
		std::string p2 = "random";
		std::string opp = "random";
		std::string rollout = "heuristic";
		std::string out_csv;
		int games = 50;
		int threads =
				static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));

		for (int i = 3; i < argc; ++i) {
			std::string arg = argv[i];
			if (arg == "--p1" && i + 1 < argc)
				p1 = argv[++i];
			else if (arg == "--p2" && i + 1 < argc)
				p2 = argv[++i];
			else if (arg == "--opp" && i + 1 < argc)
				opp = argv[++i];
			else if (arg == "--rollout" && i + 1 < argc)
				rollout = argv[++i];
			else if (arg == "--games" && i + 1 < argc)
				games = std::stoi(argv[++i]);
			else if (arg == "--threads" && i + 1 < argc)
				threads = std::stoi(argv[++i]);
			else if (arg == "--out" && i + 1 < argc)
				out_csv = argv[++i];
		}

		if (exp_type == "pruning") {
			run_pruning_benchmark(out_csv);
		} else if (exp_type == "matchup") {
			auto ms = run_matchup(p1, p2, games, threads);
			std::cout << "=== Tic-Tac-Toe " << Board::SIZE << "x" << Board::SIZE
								<< " (5-in-a-row) Matchup ===\n"
								<< "P1: " << p1 << "\nP2: " << p2 << "\nGames: " << games
								<< "\nP1 Wins: " << ms.p1_wins << " | Draws: " << ms.draws
								<< " | P2 Wins: " << ms.p2_wins << "\n"
								<< "P1 Avg Time: " << ms.p1_avg_ms
								<< " ms | Avg Nodes: " << ms.p1_avg_nodes << "\n"
								<< "P2 Avg Time: " << ms.p2_avg_ms
								<< " ms | Avg Nodes: " << ms.p2_avg_nodes << "\n";
		} else if (exp_type == "uct-sweep") {
			run_uct_sweep(games, threads, opp, rollout, out_csv);
		}
		return 0;
	}

	argparse::ArgumentParser program("Tic Tac Toe Agent");
	program.add_argument("-f", "--first")
			.help("Whether the agent plays first")
			.default_value(false)
			.implicit_value(true);

	try {
		program.parse_args(argc, argv);
	} catch (const std::runtime_error& err) {
		std::cerr << err.what() << std::endl;
		std::cerr << program;
		exit(1);
	}

	auto first = program.get<bool>("-f");

	Agent agent(Mark::O, std::make_unique<UCTStrategy>());

	if (first) {
		Move agent_move = agent.make_move();
		print_move(agent_move);
	}

	while (!agent.is_game_over()) {
		Move opponent_move = get_opponent_move();
		agent.receive_oppenent_move(opponent_move);
		if (agent.is_game_over()) break;
		Move agent_move = agent.make_move();
		print_move(agent_move);
	}

	return 0;
}
