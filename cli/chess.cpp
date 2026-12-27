#include "chess.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace adjourn {

namespace {

constexpr int CASTLE_WK = 1;
constexpr int CASTLE_WQ = 2;
constexpr int CASTLE_BK = 4;
constexpr int CASTLE_BQ = 8;

Color opposite(Color c) { return c == WHITE ? BLACK : WHITE; }

int make_sq(int file, int rank) { return rank * 8 + file; }

int file_of(int sq) { return sq & 7; }

int rank_of(int sq) { return sq >> 3; }

bool on_board(int file, int rank) { return file >= 0 && file < 8 && rank >= 0 && rank < 8; }

std::string to_lower(std::string s) {
    for (char& ch : s)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

bool parse_uint(const std::string& s, int min_val, int max_val, int& out) {
    if (s.empty())
        return false;
    long long v = 0;
    for (char ch : s) {
        if (!std::isdigit(static_cast<unsigned char>(ch)))
            return false;
        v = v * 10 + (ch - '0');
        if (v > max_val)
            return false;
    }
    if (v < min_val)
        return false;
    out = static_cast<int>(v);
    return true;
}

int find_king(const Position& pos, Color c) {
    for (int sq = 0; sq < 64; ++sq) {
        if (pos.board[sq].type == KING && pos.board[sq].color == c)
            return sq;
    }
    return -1;
}

bool is_square_attacked(const Position& pos, int sq, Color by) {
    const int f = file_of(sq);
    const int r = rank_of(sq);

    const int pawn_r = by == WHITE ? r - 1 : r + 1;
    if (pawn_r >= 0 && pawn_r < 8) {
        for (int df : {-1, 1}) {
            int pf = f + df;
            if (pf >= 0 && pf < 8) {
                const Piece& p = pos.board[make_sq(pf, pawn_r)];
                if (p.type == PAWN && p.color == by)
                    return true;
            }
        }
    }

    static constexpr int knight_df[8] = {-2, -2, -1, -1, 1, 1, 2, 2};
    static constexpr int knight_dr[8] = {-1, 1, -2, 2, -2, 2, -1, 1};
    for (int i = 0; i < 8; ++i) {
        int nf = f + knight_df[i];
        int nr = r + knight_dr[i];
        if (on_board(nf, nr)) {
            const Piece& p = pos.board[make_sq(nf, nr)];
            if (p.type == KNIGHT && p.color == by)
                return true;
        }
    }

    for (int df = -1; df <= 1; ++df) {
        for (int dr = -1; dr <= 1; ++dr) {
            if (df == 0 && dr == 0)
                continue;
            int kf = f + df;
            int kr = r + dr;
            if (on_board(kf, kr)) {
                const Piece& p = pos.board[make_sq(kf, kr)];
                if (p.type == KING && p.color == by)
                    return true;
            }
        }
    }

    static constexpr int ortho_df[4] = {-1, 1, 0, 0};
    static constexpr int ortho_dr[4] = {0, 0, -1, 1};
    for (int d = 0; d < 4; ++d) {
        int cf = f + ortho_df[d];
        int cr = r + ortho_dr[d];
        while (on_board(cf, cr)) {
            const Piece& p = pos.board[make_sq(cf, cr)];
            if (p.type != EMPTY) {
                if (p.color == by && (p.type == ROOK || p.type == QUEEN))
                    return true;
                break;
            }
            cf += ortho_df[d];
            cr += ortho_dr[d];
        }
    }

    static constexpr int diag_df[4] = {-1, -1, 1, 1};
    static constexpr int diag_dr[4] = {-1, 1, -1, 1};
    for (int d = 0; d < 4; ++d) {
        int cf = f + diag_df[d];
        int cr = r + diag_dr[d];
        while (on_board(cf, cr)) {
            const Piece& p = pos.board[make_sq(cf, cr)];
            if (p.type != EMPTY) {
                if (p.color == by && (p.type == BISHOP || p.type == QUEEN))
                    return true;
                break;
            }
            cf += diag_df[d];
            cr += diag_dr[d];
        }
    }

    return false;
}

Position apply_move(const Position& pos, const Move& m) {
    Position next = pos;
    Piece moving = next.board[m.from];
    next.board[m.from] = {};
    next.ep_square = -1;

    if (m.is_ep) {
        int cap_sq = make_sq(file_of(m.to), rank_of(m.from));
        next.board[cap_sq] = {};
    }

    if (m.is_castle_kingside) {
        int r = rank_of(m.from);
        int rook_from = next.castle_rook_sq[pos.side_to_move][0];
        if (rook_from < 0)
            rook_from = make_sq(7, r);
        Piece rook = next.board[rook_from];
        next.board[rook_from] = {};
        next.board[make_sq(6, r)] = moving;
        next.board[make_sq(5, r)] = rook;
    } else if (m.is_castle_queenside) {
        int r = rank_of(m.from);
        int rook_from = next.castle_rook_sq[pos.side_to_move][1];
        if (rook_from < 0)
            rook_from = make_sq(0, r);
        Piece rook = next.board[rook_from];
        next.board[rook_from] = {};
        next.board[make_sq(2, r)] = moving;
        next.board[make_sq(3, r)] = rook;
    } else {
        if (m.promotion != EMPTY)
            moving.type = m.promotion;
        next.board[m.to] = moving;
    }

    if (moving.type == PAWN && std::abs(rank_of(m.to) - rank_of(m.from)) == 2) {
        int ep_r = (rank_of(m.from) + rank_of(m.to)) / 2;
        next.ep_square = make_sq(file_of(m.from), ep_r);
    }

    next.side_to_move = opposite(pos.side_to_move);
    return next;
}

void add_pawn_move(std::vector<Move>& out, int from, int to, bool is_cap, bool is_ep, Color stm) {
    int promo_rank = stm == WHITE ? 7 : 0;
    if (rank_of(to) == promo_rank) {
        for (PieceType pt : {QUEEN, ROOK, BISHOP, KNIGHT}) {
            Move m;
            m.from = from;
            m.to = to;
            m.promotion = pt;
            m.is_capture = is_cap;
            out.push_back(m);
        }
    } else {
        Move m;
        m.from = from;
        m.to = to;
        m.is_capture = is_cap;
        m.is_ep = is_ep;
        out.push_back(m);
    }
}

std::vector<Move> generate_pseudo_legal(const Position& pos) {
    std::vector<Move> moves;
    moves.reserve(64);
    const Color stm = pos.side_to_move;
    const Color opp = opposite(stm);

    for (int sq = 0; sq < 64; ++sq) {
        const Piece& p = pos.board[sq];
        if (p.type == EMPTY || p.color != stm)
            continue;

        const int f = file_of(sq);
        const int r = rank_of(sq);

        if (p.type == PAWN) {
            const int dir = stm == WHITE ? 1 : -1;
            const int start_rank = stm == WHITE ? 1 : 6;
            int one_r = r + dir;
            if (one_r >= 0 && one_r < 8) {
                int one_sq = make_sq(f, one_r);
                if (pos.board[one_sq].type == EMPTY) {
                    add_pawn_move(moves, sq, one_sq, false, false, stm);
                    if (r == start_rank) {
                        int two_sq = make_sq(f, r + 2 * dir);
                        if (pos.board[two_sq].type == EMPTY) {
                            Move m;
                            m.from = sq;
                            m.to = two_sq;
                            moves.push_back(m);
                        }
                    }
                }
                for (int df : {-1, 1}) {
                    int cf = f + df;
                    if (cf >= 0 && cf < 8) {
                        int cap_sq = make_sq(cf, one_r);
                        if (pos.board[cap_sq].type != EMPTY && pos.board[cap_sq].color == opp) {
                            add_pawn_move(moves, sq, cap_sq, true, false, stm);
                        } else if (cap_sq == pos.ep_square) {
                            add_pawn_move(moves, sq, cap_sq, true, true, stm);
                        }
                    }
                }
            }
        } else if (p.type == KNIGHT) {
            static constexpr int knight_df[8] = {-2, -2, -1, -1, 1, 1, 2, 2};
            static constexpr int knight_dr[8] = {-1, 1, -2, 2, -2, 2, -1, 1};
            for (int i = 0; i < 8; ++i) {
                int nf = f + knight_df[i];
                int nr = r + knight_dr[i];
                if (!on_board(nf, nr))
                    continue;
                int to = make_sq(nf, nr);
                if (pos.board[to].color == stm && pos.board[to].type != EMPTY)
                    continue;
                Move m;
                m.from = sq;
                m.to = to;
                m.is_capture = pos.board[to].type != EMPTY;
                moves.push_back(m);
            }
        } else if (p.type == BISHOP || p.type == ROOK || p.type == QUEEN) {
            static constexpr int dirs[8][2] = {
                {-1, 0}, {1, 0}, {0, -1}, {0, 1},
                {-1, -1}, {-1, 1}, {1, -1}, {1, 1}
            };
            int start_d = (p.type == BISHOP) ? 4 : 0;
            int end_d = (p.type == ROOK) ? 4 : 8;
            for (int d = start_d; d < end_d; ++d) {
                int cf = f + dirs[d][0];
                int cr = r + dirs[d][1];
                while (on_board(cf, cr)) {
                    int to = make_sq(cf, cr);
                    if (pos.board[to].type == EMPTY) {
                        Move m;
                        m.from = sq;
                        m.to = to;
                        moves.push_back(m);
                    } else {
                        if (pos.board[to].color == opp) {
                            Move m;
                            m.from = sq;
                            m.to = to;
                            m.is_capture = true;
                            moves.push_back(m);
                        }
                        break;
                    }
                    cf += dirs[d][0];
                    cr += dirs[d][1];
                }
            }
        } else if (p.type == KING) {
            for (int df = -1; df <= 1; ++df) {
                for (int dr = -1; dr <= 1; ++dr) {
                    if (df == 0 && dr == 0)
                        continue;
                    int nf = f + df;
                    int nr = r + dr;
                    if (!on_board(nf, nr))
                        continue;
                    int to = make_sq(nf, nr);
                    if (pos.board[to].type != EMPTY && pos.board[to].color == stm)
                        continue;
                    Move m;
                    m.from = sq;
                    m.to = to;
                    m.is_capture = pos.board[to].type != EMPTY;
                    moves.push_back(m);
                }
            }

            int home_r = stm == WHITE ? 0 : 7;
            int k_flag = stm == WHITE ? CASTLE_WK : CASTLE_BK;
            int q_flag = stm == WHITE ? CASTLE_WQ : CASTLE_BQ;
            if (r == home_r && f == 4 && !is_square_attacked(pos, sq, opp)) {
                if ((pos.castling & k_flag) != 0) {
                    int f_sq = make_sq(5, home_r);
                    int g_sq = make_sq(6, home_r);
                    int r_sq = make_sq(7, home_r);
                    if (pos.board[f_sq].type == EMPTY && pos.board[g_sq].type == EMPTY
                        && pos.board[r_sq].type == ROOK && pos.board[r_sq].color == stm
                        && !is_square_attacked(pos, f_sq, opp)
                        && !is_square_attacked(pos, g_sq, opp)) {
                        Move m;
                        m.from = sq;
                        m.to = g_sq;
                        m.is_castle_kingside = true;
                        moves.push_back(m);
                    }
                }
                if ((pos.castling & q_flag) != 0) {
                    int d_sq = make_sq(3, home_r);
                    int c_sq = make_sq(2, home_r);
                    int b_sq = make_sq(1, home_r);
                    int r_sq = make_sq(0, home_r);
                    if (pos.board[d_sq].type == EMPTY && pos.board[c_sq].type == EMPTY
                        && pos.board[b_sq].type == EMPTY
                        && pos.board[r_sq].type == ROOK && pos.board[r_sq].color == stm
                        && !is_square_attacked(pos, d_sq, opp)
                        && !is_square_attacked(pos, c_sq, opp)) {
                        Move m;
                        m.from = sq;
                        m.to = c_sq;
                        m.is_castle_queenside = true;
                        moves.push_back(m);
                    }
                }
            }
        }
    }

    return moves;
}

char piece_letter(PieceType pt) {
    switch (pt) {
        case KNIGHT: return 'N';
        case BISHOP: return 'B';
        case ROOK: return 'R';
        case QUEEN: return 'Q';
        case KING: return 'K';
        default: return '?';
    }
}

char promo_letter_lower(PieceType pt) {
    switch (pt) {
        case QUEEN: return 'q';
        case ROOK: return 'r';
        case BISHOP: return 'b';
        case KNIGHT: return 'n';
        default: return '\0';
    }
}

char promo_letter_upper(PieceType pt) {
    return static_cast<char>(std::toupper(static_cast<unsigned char>(promo_letter_lower(pt))));
}

}

bool is_in_check(const Position& pos, Color c) {
    int ksq = find_king(pos, c);
    if (ksq < 0)
        return false;
    return is_square_attacked(pos, ksq, opposite(c));
}

std::vector<Move> generate_legal_moves(const Position& pos) {
    std::vector<Move> legal;
    for (const Move& m : generate_pseudo_legal(pos)) {
        Position next = apply_move(pos, m);
        if (!is_in_check(next, pos.side_to_move))
            legal.push_back(m);
    }
    return legal;
}

std::string square_to_string(int sq) {
    if (sq < 0 || sq >= 64)
        return "??";
    return std::string{
        static_cast<char>('a' + file_of(sq)),
        static_cast<char>('1' + rank_of(sq))
    };
}

std::string move_to_uci(const Move& m) {
    std::string s = square_to_string(m.from) + square_to_string(m.to);
    if (m.promotion != EMPTY)
        s += promo_letter_lower(m.promotion);
    return s;
}

std::optional<std::pair<std::string, std::string>> split_uci_squares(const std::string& uci_move) {
    std::string s = to_lower(uci_move);
    if (s.size() < 4 || s.size() > 5)
        return std::nullopt;
    if (s[0] < 'a' || s[0] > 'h' || s[1] < '1' || s[1] > '8')
        return std::nullopt;
    if (s[2] < 'a' || s[2] > 'h' || s[3] < '1' || s[3] > '8')
        return std::nullopt;
    if (s.size() == 5 && s[4] != 'q' && s[4] != 'r' && s[4] != 'b' && s[4] != 'n')
        return std::nullopt;
    return std::make_pair(s.substr(0, 2), s.substr(2, 2));
}

std::optional<std::string> uci_move_to_san(const Position& pos, const std::string& uci_move) {
    std::string target = to_lower(uci_move);
    std::vector<Move> legal = generate_legal_moves(pos);
    const Move* matched = nullptr;
    for (const Move& m : legal) {
        if (move_to_uci(m) == target) {
            matched = &m;
            break;
        }
    }
    if (!matched)
        return std::nullopt;

    std::string san;
    const Piece& moving = pos.board[matched->from];

    if (matched->is_castle_kingside) {
        san = "O-O";
    } else if (matched->is_castle_queenside) {
        san = "O-O-O";
    } else if (moving.type == PAWN) {
        if (matched->is_capture) {
            san += static_cast<char>('a' + file_of(matched->from));
            san += 'x';
        }
        san += square_to_string(matched->to);
        if (matched->promotion != EMPTY) {
            san += '=';
            san += promo_letter_upper(matched->promotion);
        }
    } else {
        san += piece_letter(moving.type);
        bool same_dest = false;
        bool same_file = false;
        bool same_rank = false;
        for (const Move& other : legal) {
            if (other.from == matched->from)
                continue;
            if (other.to != matched->to)
                continue;
            if (pos.board[other.from].type != moving.type)
                continue;
            same_dest = true;
            if (file_of(other.from) == file_of(matched->from))
                same_file = true;
            if (rank_of(other.from) == rank_of(matched->from))
                same_rank = true;
        }
        if (same_dest) {
            if (!same_file) {
                san += static_cast<char>('a' + file_of(matched->from));
            } else if (!same_rank) {
                san += static_cast<char>('1' + rank_of(matched->from));
            } else {
                san += square_to_string(matched->from);
            }
        }
        if (matched->is_capture)
            san += 'x';
        san += square_to_string(matched->to);
    }

    Position next = apply_move(pos, *matched);
    if (is_in_check(next, next.side_to_move)) {
        if (generate_legal_moves(next).empty())
            san += '#';
        else
            san += '+';
    }

    return san;
}

FenValidation parse_and_validate_fen(const std::string& fen) {
    FenValidation res;
    std::istringstream ss(fen);
    std::vector<std::string> fields;
    std::string tok;
    while (ss >> tok)
        fields.push_back(tok);

    if (fields.size() != 6) {
        res.error = "Invalid FEN: expected 6 space-separated fields.";
        return res;
    }

    Position pos;
    const std::string& placement = fields[0];
    int rank = 7;
    int file = 0;
    int total_pieces = 0;
    int kings[2] = {0, 0};
    int pawns[2] = {0, 0};
    int knights[2] = {0, 0};
    int bishops[2] = {0, 0};
    int rooks[2] = {0, 0};
    int queens[2] = {0, 0};

    for (char ch : placement) {
        if (ch == '/') {
            if (file != 8) {
                res.error = "Invalid FEN: rank does not have 8 squares.";
                return res;
            }
            --rank;
            file = 0;
            if (rank < 0) {
                res.error = "Invalid FEN: too many ranks.";
                return res;
            }
        } else if (ch >= '1' && ch <= '8') {
            file += (ch - '0');
            if (file > 8) {
                res.error = "Invalid FEN: rank exceeds 8 squares.";
                return res;
            }
        } else {
            if (file >= 8) {
                res.error = "Invalid FEN: rank exceeds 8 squares.";
                return res;
            }
            Color c = std::isupper(static_cast<unsigned char>(ch)) ? WHITE : BLACK;
            char up = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            PieceType pt = EMPTY;
            switch (up) {
                case 'P': pt = PAWN; ++pawns[c]; break;
                case 'N': pt = KNIGHT; ++knights[c]; break;
                case 'B': pt = BISHOP; ++bishops[c]; break;
                case 'R': pt = ROOK; ++rooks[c]; break;
                case 'Q': pt = QUEEN; ++queens[c]; break;
                case 'K': pt = KING; ++kings[c]; break;
                default:
                    res.error = std::string("Invalid FEN: unknown piece '") + ch + "'.";
                    return res;
            }
            if (pt == PAWN && (rank == 0 || rank == 7)) {
                res.error = "Invalid FEN: pawn on rank 1 or 8.";
                return res;
            }
            if (++total_pieces > 32) {
                res.error = "Invalid FEN: more than 32 pieces.";
                return res;
            }
            pos.board[make_sq(file, rank)] = Piece{c, pt};
            ++file;
        }
    }

    if (rank != 0 || file != 8) {
        res.error = "Invalid FEN: incomplete board placement.";
        return res;
    }

    if (kings[WHITE] != 1 || kings[BLACK] != 1) {
        res.error = "Invalid FEN: each side must have exactly one king.";
        return res;
    }

    for (int ci = 0; ci < 2; ++ci) {
        if (pawns[ci] > 8) {
            res.error = "Invalid FEN: side has more than 8 pawns.";
            return res;
        }
        int extra = std::max(knights[ci] - 2, 0) + std::max(bishops[ci] - 2, 0)
                  + std::max(rooks[ci] - 2, 0) + std::max(queens[ci] - 1, 0);
        if (extra > 8 - pawns[ci]) {
            res.error = "Invalid FEN: too many promoted pieces.";
            return res;
        }
    }

    if (fields[1] == "w") {
        pos.side_to_move = WHITE;
    } else if (fields[1] == "b") {
        pos.side_to_move = BLACK;
    } else {
        res.error = "Invalid FEN: side to move must be 'w' or 'b'.";
        return res;
    }

    const std::string& castling = fields[2];
    if (castling != "-") {
        if (castling.size() > 4) {
            res.error = "Invalid FEN: too many castling flags.";
            return res;
        }
        bool seen[256] = {};
        for (char ch : castling) {
            unsigned char uch = static_cast<unsigned char>(ch);
            if (seen[uch]) {
                res.error = "Invalid FEN: duplicate castling flag.";
                return res;
            }
            seen[uch] = true;
            char up = static_cast<char>(std::toupper(uch));
            if (up != 'K' && up != 'Q' && (up < 'A' || up > 'H')) {
                res.error = std::string("Invalid FEN: invalid castling flag '") + ch + "'.";
                return res;
            }
            Color c = std::islower(uch) ? BLACK : WHITE;
            int home_r = c == WHITE ? 0 : 7;
            int ksq = find_king(pos, c);
            if (rank_of(ksq) != home_r || file_of(ksq) == 0 || file_of(ksq) == 7)
                continue;
            if (up == 'K') {
                for (int rf = 7; rf > file_of(ksq); --rf) {
                    const Piece& rp = pos.board[make_sq(rf, home_r)];
                    if (rp.type == ROOK && rp.color == c) {
                        pos.castling |= (c == WHITE ? CASTLE_WK : CASTLE_BK);
                        pos.castle_rook_sq[c][0] = make_sq(rf, home_r);
                        break;
                    }
                }
            } else if (up == 'Q') {
                for (int rf = 0; rf < file_of(ksq); ++rf) {
                    const Piece& rp = pos.board[make_sq(rf, home_r)];
                    if (rp.type == ROOK && rp.color == c) {
                        pos.castling |= (c == WHITE ? CASTLE_WQ : CASTLE_BQ);
                        pos.castle_rook_sq[c][1] = make_sq(rf, home_r);
                        break;
                    }
                }
            } else {
                int rf = up - 'A';
                const Piece& rp = pos.board[make_sq(rf, home_r)];
                if (rp.type == ROOK && rp.color == c) {
                    if (rf > file_of(ksq)) {
                        pos.castling |= (c == WHITE ? CASTLE_WK : CASTLE_BK);
                        pos.castle_rook_sq[c][0] = make_sq(rf, home_r);
                    } else if (rf < file_of(ksq)) {
                        pos.castling |= (c == WHITE ? CASTLE_WQ : CASTLE_BQ);
                        pos.castle_rook_sq[c][1] = make_sq(rf, home_r);
                    }
                }
            }
        }
    }

    const std::string& ep = fields[3];
    if (ep != "-") {
        if (ep.size() != 2 || ep[0] < 'a' || ep[0] > 'h'
            || ep[1] != (pos.side_to_move == WHITE ? '6' : '3')) {
            res.error = "Invalid FEN: invalid en passant square.";
            return res;
        }
        int ep_sq = make_sq(ep[0] - 'a', ep[1] - '1');
        int dir = pos.side_to_move == WHITE ? 1 : -1;
        int target_pawn_sq = ep_sq - dir * 8;
        int behind_sq = ep_sq + dir * 8;
        Color opp = opposite(pos.side_to_move);
        const Piece& target_pawn = pos.board[target_pawn_sq];
        if (target_pawn.type == PAWN && target_pawn.color == opp
            && pos.board[ep_sq].type == EMPTY && pos.board[behind_sq].type == EMPTY) {
            int ep_f = file_of(ep_sq);
            int ep_cap_r = rank_of(ep_sq) - dir;
            bool any_legal_ep = false;
            for (int df : {-1, 1}) {
                int pf = ep_f + df;
                if (pf >= 0 && pf < 8) {
                    int p_sq = make_sq(pf, ep_cap_r);
                    const Piece& p = pos.board[p_sq];
                    if (p.type == PAWN && p.color == pos.side_to_move) {
                        Move m;
                        m.from = p_sq;
                        m.to = ep_sq;
                        m.is_capture = true;
                        m.is_ep = true;
                        Position after = apply_move(pos, m);
                        if (!is_in_check(after, pos.side_to_move)) {
                            any_legal_ep = true;
                            break;
                        }
                    }
                }
            }
            if (any_legal_ep)
                pos.ep_square = ep_sq;
        }
    }

    if (!parse_uint(fields[4], 0, 32767, pos.halfmove)) {
        res.error = "Invalid FEN: invalid halfmove clock.";
        return res;
    }

    if (!parse_uint(fields[5], 1, 100000, pos.fullmove)) {
        res.error = "Invalid FEN: invalid fullmove number.";
        return res;
    }

    if (is_in_check(pos, opposite(pos.side_to_move))) {
        res.error = "Invalid FEN: side not to move is in check.";
        return res;
    }

    res.valid = true;
    res.pos = pos;
    return res;
}

}
