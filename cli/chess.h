#pragma once

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace adjourn {

enum Color { WHITE = 0, BLACK = 1 };

enum PieceType { EMPTY = 0, PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };

struct Piece {
    Color color = WHITE;
    PieceType type = EMPTY;
};

struct Move {
    int from = 0;
    int to = 0;
    PieceType promotion = EMPTY;
    bool is_capture = false;
    bool is_ep = false;
    bool is_castle_kingside = false;
    bool is_castle_queenside = false;
};

struct Position {
    std::array<Piece, 64> board{};
    Color side_to_move = WHITE;
    int castling = 0;
    int ep_square = -1;
    int halfmove = 0;
    int fullmove = 1;
    int castle_rook_sq[2][2] = {{-1, -1}, {-1, -1}};
};

struct FenValidation {
    bool valid = false;
    std::string error;
    Position pos;
};

FenValidation parse_and_validate_fen(const std::string& fen);
std::vector<Move> generate_legal_moves(const Position& pos);
bool is_in_check(const Position& pos, Color c);
std::string square_to_string(int sq);
std::string move_to_uci(const Move& m);
std::optional<std::string> uci_move_to_san(const Position& pos, const std::string& uci_move);
std::optional<std::pair<std::string, std::string>> split_uci_squares(const std::string& uci_move);

}
