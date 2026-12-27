#include "chess.h"
#include "uci_client.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
        ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
    return s.substr(start, end - start);
}

std::string lower(std::string s) {
    for (char& ch : s)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

std::string resolve_syzygy_path() {
    const char* env = std::getenv("ADJOURN_SYZYGY_PATH");
    if (env && env[0] != '\0')
        return std::string(env);
    std::error_code ec;
    if (std::filesystem::is_directory("syzygy", ec))
        return "syzygy";
    return "";
}

bool prompt_ram_limit(adjourn::StdinReader& reader, int& ram_mb) {
    for (;;) {
        std::cout << "\nTotal RAM limit:\n"
                  << "  1) 256 MB\n"
                  << "  2) 512 MB (default)\n"
                  << "  3) 1 GB\n"
                  << "Select [2]: " << std::flush;
        std::string line;
        if (!reader.read_line(line))
            return false;
        std::string choice = lower(trim(line));
        if (choice.empty() || choice == "2" || choice == "512" || choice == "512mb") {
            ram_mb = 512;
            return true;
        }
        if (choice == "1" || choice == "256" || choice == "256mb") {
            ram_mb = 256;
            return true;
        }
        if (choice == "3" || choice == "1024" || choice == "1024mb" || choice == "1gb" || choice == "1g") {
            ram_mb = 1024;
            return true;
        }
        std::cout << "Invalid choice. Enter 1, 2, or 3.\n";
    }
}

bool prompt_thinking_time(adjourn::StdinReader& reader, int& movetime_ms) {
    for (;;) {
        std::cout << "\nThinking time:\n"
                  << "  1) 3s\n"
                  << "  2) 10s\n"
                  << "  3) 30s\n"
                  << "  4) Until Enter\n"
                  << "Select (1-4): " << std::flush;
        std::string line;
        if (!reader.read_line(line))
            return false;
        std::string choice = lower(trim(line));
        if (choice == "1" || choice == "3" || choice == "3s") {
            movetime_ms = 3000;
            return true;
        }
        if (choice == "2" || choice == "10" || choice == "10s") {
            movetime_ms = 10000;
            return true;
        }
        if (choice == "3" || choice == "30" || choice == "30s") {
            movetime_ms = 30000;
            return true;
        }
        if (choice == "4" || choice == "enter" || choice == "until enter" || choice == "infinite") {
            movetime_ms = 0;
            return true;
        }
        std::cout << "Invalid choice. Enter 1, 2, 3, or 4.\n";
    }
}

std::string format_eval(const adjourn::SearchResult& res) {
    if (!res.has_score)
        return "n/a";
    if (res.is_mate) {
        if (res.score_value > 0)
            return "Mate in " + std::to_string(res.score_value) + " (side to move)";
        if (res.score_value < 0)
            return "Mated in " + std::to_string(-res.score_value) + " (side to move)";
        return "Mate in 0";
    }
    std::ostringstream ss;
    double pawns = static_cast<double>(res.score_value) / 100.0;
    ss << std::showpos << std::fixed << std::setprecision(2) << pawns << " (side to move)";
    return ss.str();
}

}

int main(int argc, char* argv[]) {
    std::string engine_path = "./src/stockfish";
    if (argc > 1 && argv[1][0] != '\0')
        engine_path = argv[1];

    const char* eval_env = std::getenv("ADJOURN_EVAL_FILE");
    std::string eval_override = eval_env ? eval_env : "";
    std::string syzygy_path = resolve_syzygy_path();

    std::cout << "Adjourn Chess Terminal\n"
              << "One position. One move.\n"
              << "Based on Stockfish. Not for use in games against people who do not know about it.\n";

    adjourn::StdinReader reader(0);

    int ram_limit_mb = 512;
    if (!prompt_ram_limit(reader, ram_limit_mb))
        return 0;

    int movetime_ms = 10000;
    if (!prompt_thinking_time(reader, movetime_ms))
        return 0;

    if (!syzygy_path.empty()) {
        auto tb = adjourn::scan_syzygy_directory(syzygy_path);
        if (tb.invalid_files > 0) {
            std::cout << "\nWarning: invalid Syzygy file(s) in " << syzygy_path
                      << "; Syzygy disabled.\n";
            syzygy_path.clear();
        }
    }

    adjourn::UciClient client;
    adjourn::MemoryConfig mem;
    std::string err;
    if (!client.start(engine_path, ram_limit_mb, eval_override, syzygy_path, mem, err)) {
        std::cerr << "Error starting engine (" << engine_path << "): " << err << "\n";
        return 1;
    }

    long total_mb = (mem.final_rss_kb + std::max(0L, mem.cli_rss_kb) + 512L) / 1024L;
    long base_mb = (mem.base_rss_kb + 512L) / 1024L;
    std::cout << "\nEngine ready (base RSS: " << base_mb
              << " MB, Hash: " << mem.hash_mb
              << " MB, total RSS: " << total_mb << " MB / " << mem.ram_limit_mb << " MB"
              << ", Syzygy: " << (mem.syzygy_enabled ? (std::to_string(mem.syzygy_files) + " files") : "off")
              << ")\n";

    for (;;) {
        std::cout << "\nFEN (or 'quit' to exit): " << std::flush;
        std::string line;
        if (!reader.read_line(line))
            break;

        std::string fen = trim(line);
        if (fen.empty())
            continue;

        std::string cmd = lower(fen);
        if (cmd == "quit" || cmd == "exit" || cmd == "q")
            break;

        adjourn::FenValidation val = adjourn::parse_and_validate_fen(fen);
        if (!val.valid) {
            std::cout << val.error << "\n";
            continue;
        }

        if (adjourn::generate_legal_moves(val.pos).empty()) {
            bool in_check = adjourn::is_in_check(val.pos, val.pos.side_to_move);
            std::cout << "Best move : (none) [" << (in_check ? "checkmate" : "stalemate") << "]\n"
                      << "Depth     : 0\n"
                      << "Evaluation: " << (in_check ? "Mate in 0" : "0.00") << "\n";
            continue;
        }

        if (movetime_ms == 0)
            std::cout << "Searching... Press Enter to stop." << std::endl;

        adjourn::SearchResult res = client.search(fen, movetime_ms, &reader);
        if (!res.ok) {
            std::cerr << "Search error: " << res.error << "\n";
            break;
        }

        auto squares = adjourn::split_uci_squares(res.bestmove);
        auto san = adjourn::uci_move_to_san(val.pos, res.bestmove);

        if (squares.has_value()) {
            std::cout << "Best move : " << squares->first << " to " << squares->second;
            if (san.has_value())
                std::cout << " (" << *san << ")";
            std::cout << "\n";
        } else {
            std::cout << "Best move : " << res.bestmove << "\n";
        }
        std::cout << "Depth     : " << res.depth << "\n"
                  << "Evaluation: " << format_eval(res) << "\n";
    }

    client.stop();
    return 0;
}
