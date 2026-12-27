#include "chess.h"
#include "uci_client.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

namespace {

int failures = 0;

void check(bool cond, const std::string& name) {
    if (!cond) {
        std::cerr << "FAIL: " << name << "\n";
        ++failures;
    }
}

void test_fen_validation() {
    auto start = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    check(start.valid, "startpos valid");
    check(adjourn::generate_legal_moves(start.pos).size() == 20, "startpos 20 moves");

    auto ep_ok = adjourn::parse_and_validate_fen(
        "rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3");
    check(ep_ok.valid, "ep position valid");

    auto bad_empty = adjourn::parse_and_validate_fen("");
    check(!bad_empty.valid, "empty fen rejected");

    auto bad_fields = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -");
    check(!bad_fields.valid, "missing fields rejected");

    auto bad_ranks = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    check(!bad_ranks.valid, "7 ranks rejected");

    auto bad_rank_len = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/7/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    check(!bad_rank_len.valid, "short rank rejected");

    auto bad_no_king = adjourn::parse_and_validate_fen(
        "rnbq1bnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    check(!bad_no_king.valid, "missing black king rejected");

    auto bad_two_kings = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/4K3/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    check(!bad_two_kings.valid, "two white kings rejected");

    auto bad_pawn_rank1 = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/PNBQKBNR w KQkq - 0 1");
    check(!bad_pawn_rank1.valid, "pawn on rank 1 rejected");

    auto bad_pawn_rank8 = adjourn::parse_and_validate_fen(
        "Pnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    check(!bad_pawn_rank8.valid, "pawn on rank 8 rejected");

    auto bad_opp_check = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppp1ppp/8/8/4Q3/8/PPPPPPPP/RNB1KBNR w KQkq - 0 1");
    check(!bad_opp_check.valid, "opponent in check rejected");

    auto bad_ep_rank = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e4 0 1");
    check(!bad_ep_rank.valid, "ep on wrong rank rejected");

    auto bad_castling = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkqX - 0 1");
    check(!bad_castling.valid, "bad castling rejected");

    auto bad_halfmove = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - -1 1");
    check(!bad_halfmove.valid, "negative halfmove rejected");

    auto bad_fullmove = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 0");
    check(!bad_fullmove.valid, "zero fullmove rejected");
}

void test_san_formatting() {
    auto start = adjourn::parse_and_validate_fen(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    check(adjourn::uci_move_to_san(start.pos, "e2e4") == std::optional<std::string>("e4"),
          "startpos e2e4 -> e4");
    check(adjourn::uci_move_to_san(start.pos, "g1f3") == std::optional<std::string>("Nf3"),
          "startpos g1f3 -> Nf3");

    auto castle = adjourn::parse_and_validate_fen(
        "r3k2r/pppppppp/8/8/8/8/PPPPPPPP/R3K2R w KQkq - 0 1");
    check(castle.valid, "castle fen valid");
    check(adjourn::uci_move_to_san(castle.pos, "e1g1") == std::optional<std::string>("O-O"),
          "white kingside castle -> O-O");
    check(adjourn::uci_move_to_san(castle.pos, "e1c1") == std::optional<std::string>("O-O-O"),
          "white queenside castle -> O-O-O");

    auto promo = adjourn::parse_and_validate_fen(
        "3rk3/4P3/8/8/8/8/8/4K3 w - - 0 1");
    check(promo.valid, "promo fen valid");
    check(adjourn::uci_move_to_san(promo.pos, "e7d8q") == std::optional<std::string>("exd8=Q+"),
          "capture promotion check -> exd8=Q+");

    auto mate = adjourn::parse_and_validate_fen(
        "rnbqkbnr/ppppp2p/5p2/6p1/4P3/2N5/PPPP1PPP/R1BQKBNR w KQkq - 0 3");
    check(mate.valid, "fool mate setup valid");
    check(adjourn::uci_move_to_san(mate.pos, "d1h5") == std::optional<std::string>("Qh5#"),
          "checkmate -> Qh5#");

    auto disamb_file = adjourn::parse_and_validate_fen(
        "4k3/8/8/8/8/8/4K3/R6R w - - 0 1");
    check(disamb_file.valid, "rook disamb file valid");
    check(adjourn::uci_move_to_san(disamb_file.pos, "a1d1") == std::optional<std::string>("Rad1"),
          "file disambiguation -> Rad1");

    auto disamb_rank = adjourn::parse_and_validate_fen(
        "4k3/8/8/R7/8/8/8/R3K3 w - - 0 1");
    check(disamb_rank.valid, "rook disamb rank valid");
    check(adjourn::uci_move_to_san(disamb_rank.pos, "a5a3") == std::optional<std::string>("R5a3"),
          "rank disambiguation -> R5a3");

    auto disamb_both = adjourn::parse_and_validate_fen(
        "4k3/8/3Q4/8/3Q1Q2/8/8/4K3 w - - 0 1");
    check(disamb_both.valid, "queen 3-way disamb valid");
    check(adjourn::uci_move_to_san(disamb_both.pos, "d4f6") == std::optional<std::string>("Qd4f6"),
          "both file and rank disambiguation -> Qd4f6");

    auto ep_cap = adjourn::parse_and_validate_fen(
        "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    check(ep_cap.valid, "ep capture fen valid");
    check(adjourn::uci_move_to_san(ep_cap.pos, "e5d6") == std::optional<std::string>("exd6"),
          "ep capture -> exd6");

    auto sq = adjourn::split_uci_squares("e7e8q");
    check(sq.has_value() && sq->first == "e7" && sq->second == "e8", "split uci squares");
}

void test_memory_syzygy_and_uci_parsing() {
    long self_rss = adjourn::read_process_rss_kb(getpid());
    check(self_rss > 0, "read_process_rss_kb returns positive RSS for self");

    int h512 = adjourn::derive_hash_mb(512, 180L * 1024L, 4L * 1024L, 1, 16);
    check(h512 == 313, "derive_hash_mb for 512MB limit");

    int h_syz = adjourn::derive_hash_mb(512, 180L * 1024L, 4L * 1024L, 1, 28);
    check(h_syz == 301, "derive_hash_mb reserves syzygy margin");

    int h_min = adjourn::derive_hash_mb(128, 180L * 1024L, 4L * 1024L, 1, 16);
    check(h_min == 1, "derive_hash_mb clamps to >= 1");

    std::filesystem::path tmp_tb = std::filesystem::temp_directory_path()
                                 / ("adjourn_tb_test_" + std::to_string(getpid()));
    std::filesystem::create_directories(tmp_tb);
    check(!adjourn::scan_syzygy_directory(tmp_tb.string()).usable, "empty syzygy dir not usable");

    {
        std::ofstream wdl(tmp_tb / "KQvK.rtbw", std::ios::binary);
        const char wdl_magic[4] = {0x71, static_cast<char>(0xE8), 0x23, 0x5D};
        wdl.write(wdl_magic, 4);
        std::ofstream dtz(tmp_tb / "KQvK.rtbz", std::ios::binary);
        const char dtz_magic[4] = {static_cast<char>(0xD7), 0x66, 0x0C, static_cast<char>(0xA5)};
        dtz.write(dtz_magic, 4);
    }
    auto good_tb = adjourn::scan_syzygy_directory(tmp_tb.string());
    check(good_tb.usable && good_tb.valid_wdl == 1 && good_tb.valid_dtz == 1,
          "valid syzygy magic accepted");

    {
        std::ofstream bad(tmp_tb / "KRvK.rtbw", std::ios::binary);
        bad.write("BAD!", 4);
    }
    auto bad_tb = adjourn::scan_syzygy_directory(tmp_tb.string());
    check(!bad_tb.usable && bad_tb.invalid_files == 1, "corrupt syzygy file rejected");
    std::filesystem::remove_all(tmp_tb);

    int depth = 0;
    bool has_score = false;
    bool is_mate = false;
    int score = 0;
    bool is_exact = false;

    check(adjourn::parse_info_line(
              "info depth 14 seldepth 20 multipv 1 score cp 42 nodes 5000 pv e2e4 e7e5",
              depth, has_score, is_mate, score, is_exact),
          "parse exact cp info line");
    check(depth == 14 && has_score && !is_mate && score == 42 && is_exact,
          "exact cp info values");

    check(adjourn::parse_info_line(
              "info depth 15 seldepth 21 multipv 1 score cp 80 lowerbound nodes 6000 pv e2e4",
              depth, has_score, is_mate, score, is_exact),
          "parse lowerbound info line");
    check(!is_exact && depth == 15 && score == 80, "lowerbound detected");

    check(adjourn::parse_info_line(
              "info depth 18 score mate -3 pv d1h5",
              depth, has_score, is_mate, score, is_exact),
          "parse mate info line");
    check(depth == 18 && has_score && is_mate && score == -3 && is_exact, "mate values");

    check(!adjourn::parse_info_line("info string NNUE evaluation", depth, has_score, is_mate, score, is_exact),
          "ignore info string");

    std::string bm;
    check(adjourn::parse_bestmove_line("bestmove e2e4 ponder e7e5", bm) && bm == "e2e4",
          "parse bestmove with ponder");
    check(adjourn::parse_bestmove_line("bestmove (none)", bm) && bm == "(none)",
          "parse bestmove none");
}

void test_uci_integration_if_configured() {
    const char* engine_env = std::getenv("ADJOURN_TEST_ENGINE");
    const char* eval_env = std::getenv("ADJOURN_EVAL_FILE");
    const char* syz_env = std::getenv("ADJOURN_SYZYGY_PATH");
    if (!engine_env)
        return;

    adjourn::UciClient client;
    adjourn::MemoryConfig mem;
    std::string err;
    bool started = client.start(engine_env, 256, eval_env ? eval_env : "", syz_env ? syz_env : "", mem, err);
    check(started, std::string("uci 256MB start failed: ") + err);
    if (!started)
        return;

    check(mem.hash_mb >= 1, "hash >= 1");
    check(mem.final_rss_kb > 0, "final rss measured");
    check(mem.final_rss_kb + mem.cli_rss_kb <= 256L * 1024L, "total rss within 256MB limit");

    auto res = client.search("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 150, nullptr);
    check(res.ok, std::string("search failed: ") + res.error);
    check(!res.bestmove.empty() && res.bestmove != "(none)", "got legal bestmove");
    check(res.depth >= 1, "search depth >= 1");
    check(res.has_score, "search returned score");

    long after_rss = client.current_engine_rss_kb();
    check(after_rss > 0 && after_rss + mem.cli_rss_kb <= 256L * 1024L,
          "post-search rss within 256MB limit");

    int stop_pipe[2] = {-1, -1};
    check(::pipe(stop_pipe) == 0, "create stop pipe");
    if (stop_pipe[0] >= 0) {
        adjourn::StdinReader stop_reader(stop_pipe[0]);
        check(::write(stop_pipe[1], "\n", 1) == 1, "write newline to stop pipe");
        auto inf_res = client.search(
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 0, &stop_reader);
        check(inf_res.ok && !inf_res.bestmove.empty(), "go infinite stopped on enter");
        ::close(stop_pipe[0]);
        ::close(stop_pipe[1]);
    }

    auto mate_res = client.search("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1", 100, nullptr);
    check(mate_res.ok && mate_res.bestmove == "(none)", "checkmate returns bestmove (none)");

    client.stop();

    for (int limit_mb : {512, 1024}) {
        adjourn::UciClient client_n;
        adjourn::MemoryConfig mem_n;
        bool ok_n = client_n.start(engine_env, limit_mb, eval_env ? eval_env : "", syz_env ? syz_env : "", mem_n, err);
        check(ok_n, std::string("uci start failed at limit ") + std::to_string(limit_mb));
        if (ok_n) {
            check(mem_n.hash_mb > mem.hash_mb, "larger RAM limit gives larger Hash than 256MB");
            check(mem_n.final_rss_kb + mem_n.cli_rss_kb <= static_cast<long>(limit_mb) * 1024L,
                  "total rss within limit");
            client_n.stop();
        }
    }
}

}

int main() {
    test_fen_validation();
    test_san_formatting();
    test_memory_syzygy_and_uci_parsing();
    test_uci_integration_if_configured();
    if (failures > 0) {
        std::cerr << failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All tests passed.\n";
    return 0;
}
