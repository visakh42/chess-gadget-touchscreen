#include "chess_engine.h"
#include <ctype.h>
#include <stdlib.h>

void ChessEngine::reset() {
    memset(&state, 0, sizeof(state));
    const uint8_t backRankWhite[8] = {PIECE_WR, PIECE_WN, PIECE_WB, PIECE_WQ, PIECE_WK, PIECE_WB, PIECE_WN, PIECE_WR};
    const uint8_t backRankBlack[8] = {PIECE_BR, PIECE_BN, PIECE_BB, PIECE_BQ, PIECE_BK, PIECE_BB, PIECE_BN, PIECE_BR};
    for (int f = 0; f < 8; f++) {
        state.squares[f]      = backRankWhite[f];
        state.squares[8 + f]  = PIECE_WP;
        state.squares[48 + f] = PIECE_BP;
        state.squares[56 + f] = backRankBlack[f];
    }
    state.whiteToMove    = true;
    state.castlingRights = 0x0F;
    state.epSquare       = SQ_NONE;
    state.halfmoveClock  = 0;
    state.fullmoveNumber = 1;
    state.lastFromSq     = SQ_NONE;
    state.lastToSq       = SQ_NONE;
    state.inCheckSq      = SQ_NONE;
}

uint8_t ChessEngine::uciToSq(const char* uci2) {
    if (!uci2 || !uci2[0] || !uci2[1]) return SQ_NONE;
    char fc = uci2[0];
    char rc = uci2[1];
    if (fc < 'a' || fc > 'h' || rc < '1' || rc > '8') return SQ_NONE;
    return (uint8_t)((rc - '1') * 8 + (fc - 'a'));
}

void ChessEngine::sqToStr(uint8_t sq, char out[3]) {
    if (sq >= 64) {
        out[0] = '-'; out[1] = '-'; out[2] = '\0';
        return;
    }
    out[0] = (char)('a' + (sq & 7));
    out[1] = (char)('1' + (sq >> 3));
    out[2] = '\0';
}

uint8_t ChessEngine::findKing(bool whiteKing) const {
    uint8_t target = whiteKing ? PIECE_WK : PIECE_BK;
    for (uint8_t i = 0; i < 64; i++) {
        if (state.squares[i] == target) return i;
    }
    return SQ_NONE;
}

bool ChessEngine::isSquareAttacked(uint8_t sq, bool byWhite) const {
    if (sq >= 64) return false;
    int tr = sq >> 3;
    int tf = sq & 7;

    // Pawns
    uint8_t atkPawn = byWhite ? PIECE_WP : PIECE_BP;
    int pawnDir = byWhite ? -1 : 1; // square where attacking pawn sits relative to target
    int pr = tr + pawnDir;
    if (pr >= 0 && pr < 8) {
        if (tf - 1 >= 0 && state.squares[pr * 8 + (tf - 1)] == atkPawn) return true;
        if (tf + 1 < 8  && state.squares[pr * 8 + (tf + 1)] == atkPawn) return true;
    }

    // Knights
    uint8_t atkKnight = byWhite ? PIECE_WN : PIECE_BN;
    static const int kDr[8] = {-2, -2, -1, -1,  1,  1,  2,  2};
    static const int kDf[8] = {-1,  1, -2,  2, -2,  2, -1,  1};
    for (int i = 0; i < 8; i++) {
        int r = tr + kDr[i], f = tf + kDf[i];
        if (r >= 0 && r < 8 && f >= 0 && f < 8) {
            if (state.squares[r * 8 + f] == atkKnight) return true;
        }
    }

    // Kings
    uint8_t atkKing = byWhite ? PIECE_WK : PIECE_BK;
    for (int dr = -1; dr <= 1; dr++) {
        for (int df = -1; df <= 1; df++) {
            if (dr == 0 && df == 0) continue;
            int r = tr + dr, f = tf + df;
            if (r >= 0 && r < 8 && f >= 0 && f < 8) {
                if (state.squares[r * 8 + f] == atkKing) return true;
            }
        }
    }

    // Orthogonal sliders (Rook / Queen)
    uint8_t atkRook  = byWhite ? PIECE_WR : PIECE_BR;
    uint8_t atkQueen = byWhite ? PIECE_WQ : PIECE_BQ;
    static const int oDr[4] = {1, -1, 0, 0};
    static const int oDf[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; d++) {
        int r = tr + oDr[d], f = tf + oDf[d];
        while (r >= 0 && r < 8 && f >= 0 && f < 8) {
            uint8_t p = state.squares[r * 8 + f];
            if (p != PIECE_EMPTY) {
                if (p == atkRook || p == atkQueen) return true;
                break;
            }
            r += oDr[d];
            f += oDf[d];
        }
    }

    // Diagonal sliders (Bishop / Queen)
    uint8_t atkBishop = byWhite ? PIECE_WB : PIECE_BB;
    static const int dDr[4] = {1, 1, -1, -1};
    static const int dDf[4] = {1, -1, 1, -1};
    for (int d = 0; d < 4; d++) {
        int r = tr + dDr[d], f = tf + dDf[d];
        while (r >= 0 && r < 8 && f >= 0 && f < 8) {
            uint8_t p = state.squares[r * 8 + f];
            if (p != PIECE_EMPTY) {
                if (p == atkBishop || p == atkQueen) return true;
                break;
            }
            r += dDr[d];
            f += dDf[d];
        }
    }

    return false;
}

bool ChessEngine::isKingInCheck(bool whiteKing) const {
    uint8_t ksq = findKing(whiteKing);
    if (ksq == SQ_NONE) return false;
    return isSquareAttacked(ksq, !whiteKing);
}

bool ChessEngine::canPieceReach(uint8_t fromSq, uint8_t toSq, uint8_t piece, bool isCapture) const {
    if (fromSq == toSq || fromSq >= 64 || toSq >= 64) return false;
    int fr = fromSq >> 3, ff = fromSq & 7;
    int tr = toSq >> 3,   tf = toSq & 7;
    int dr = tr - fr, df = tf - ff;
    int adr = abs(dr), adf = abs(df);

    switch (piece) {
        case PIECE_WP:
            if (isCapture) return (dr == 1 && adf == 1);
            if (df != 0) return false;
            if (dr == 1 && state.squares[toSq] == PIECE_EMPTY) return true;
            if (dr == 2 && fr == 1 && state.squares[(fr + 1) * 8 + ff] == PIECE_EMPTY && state.squares[toSq] == PIECE_EMPTY) return true;
            return false;

        case PIECE_BP:
            if (isCapture) return (dr == -1 && adf == 1);
            if (df != 0) return false;
            if (dr == -1 && state.squares[toSq] == PIECE_EMPTY) return true;
            if (dr == -2 && fr == 6 && state.squares[(fr - 1) * 8 + ff] == PIECE_EMPTY && state.squares[toSq] == PIECE_EMPTY) return true;
            return false;

        case PIECE_WN:
        case PIECE_BN:
            return (adr == 2 && adf == 1) || (adr == 1 && adf == 2);

        case PIECE_WK:
        case PIECE_BK:
            return (adr <= 1 && adf <= 1);

        case PIECE_WB:
        case PIECE_BB:
        case PIECE_WR:
        case PIECE_BR:
        case PIECE_WQ:
        case PIECE_BQ: {
            bool isDiag = (adr == adf && adr > 0);
            bool isOrth = (dr == 0 || df == 0);
            if ((piece == PIECE_WB || piece == PIECE_BB) && !isDiag) return false;
            if ((piece == PIECE_WR || piece == PIECE_BR) && !isOrth) return false;
            if (!isDiag && !isOrth) return false;
            int sr = (dr > 0) ? 1 : ((dr < 0) ? -1 : 0);
            int sf = (df > 0) ? 1 : ((df < 0) ? -1 : 0);
            int r = fr + sr, f = ff + sf;
            while (r != tr || f != tf) {
                if (state.squares[r * 8 + f] != PIECE_EMPTY) return false;
                r += sr;
                f += sf;
            }
            return true;
        }

        default:
            return false;
    }
}

bool ChessEngine::leavesKingInCheck(uint8_t fromSq, uint8_t toSq, bool isEp) const {
    ChessEngine copy = *this;
    uint8_t moved = copy.state.squares[fromSq];
    bool white = isWhitePiece(moved);
    copy.state.squares[fromSq] = PIECE_EMPTY;
    copy.state.squares[toSq] = moved;
    if (isEp) {
        int epCapSq = white ? (toSq - 8) : (toSq + 8);
        if (epCapSq >= 0 && epCapSq < 64) {
            copy.state.squares[epCapSq] = PIECE_EMPTY;
        }
    }
    return copy.isKingInCheck(white);
}

bool ChessEngine::applyPackedPly(const PackedPly& ply) {
    if (ply.fromSq >= 64 || ply.toSq >= 64) return false;
    uint8_t piece = state.squares[ply.fromSq];
    if (piece == PIECE_EMPTY) return false;

    bool white = state.whiteToMove;
    uint8_t captured = state.squares[ply.toSq];

    // Update castling rights if king or rook moves, or rook is captured on corner square
    if (piece == PIECE_WK) state.castlingRights &= ~(0x03);
    if (piece == PIECE_BK) state.castlingRights &= ~(0x0C);
    if (ply.fromSq == 0 || ply.toSq == 0)   state.castlingRights &= ~(0x02); // a1
    if (ply.fromSq == 7 || ply.toSq == 7)   state.castlingRights &= ~(0x01); // h1
    if (ply.fromSq == 56 || ply.toSq == 56) state.castlingRights &= ~(0x08); // a8
    if (ply.fromSq == 63 || ply.toSq == 63) state.castlingRights &= ~(0x04); // h8

    // Handle en passant capture
    if (ply.flags & FLAG_EP) {
        int capSq = white ? (ply.toSq - 8) : (ply.toSq + 8);
        if (capSq >= 0 && capSq < 64) {
            state.squares[capSq] = PIECE_EMPTY;
        }
    }

    // Move piece
    state.squares[ply.fromSq] = PIECE_EMPTY;
    if ((ply.flags & FLAG_PROMO) && ply.promoPiece != PIECE_EMPTY) {
        state.squares[ply.toSq] = ply.promoPiece;
    } else {
        state.squares[ply.toSq] = piece;
    }

    // Move rook for castling
    if (ply.flags & FLAG_CASTLE_K) {
        if (white) {
            state.squares[5] = PIECE_WR;
            state.squares[7] = PIECE_EMPTY;
        } else {
            state.squares[61] = PIECE_BR;
            state.squares[63] = PIECE_EMPTY;
        }
    } else if (ply.flags & FLAG_CASTLE_Q) {
        if (white) {
            state.squares[3] = PIECE_WR;
            state.squares[0] = PIECE_EMPTY;
        } else {
            state.squares[59] = PIECE_BR;
            state.squares[56] = PIECE_EMPTY;
        }
    }

    // Update en passant target square
    state.epSquare = SQ_NONE;
    if ((piece == PIECE_WP && (ply.toSq - ply.fromSq) == 16) ||
        (piece == PIECE_BP && (ply.fromSq - ply.toSq) == 16)) {
        state.epSquare = (uint8_t)((ply.fromSq + ply.toSq) / 2);
    }

    // Clocks & turn
    if (piece == PIECE_WP || piece == PIECE_BP || captured != PIECE_EMPTY || (ply.flags & FLAG_EP)) {
        state.halfmoveClock = 0;
    } else {
        state.halfmoveClock++;
    }
    if (!white) {
        state.fullmoveNumber++;
    }
    state.whiteToMove = !white;
    state.lastFromSq = ply.fromSq;
    state.lastToSq   = ply.toSq;

    // Check indicator for side now to move
    uint8_t ksq = findKing(state.whiteToMove);
    state.inCheckSq = (ksq != SQ_NONE && isSquareAttacked(ksq, !state.whiteToMove)) ? ksq : SQ_NONE;
    return true;
}

bool ChessEngine::parseAndApplySan(const char* san, PackedPly& outPly) {
    if (!san || !san[0]) return false;

    memset(&outPly, 0, sizeof(outPly));
    outPly.fromSq     = SQ_NONE;
    outPly.toSq       = SQ_NONE;
    outPly.bestFromSq = SQ_NONE;
    outPly.bestToSq   = SQ_NONE;
    outPly.evalCp     = EVAL_NONE;
    outPly.clockAfterCs = -1;

    // Store clean SAN (strip NAGs like !? if any, keep +/#)
    char clean[16];
    size_t clen = 0;
    for (size_t i = 0; san[i] && clen < sizeof(clean) - 1; i++) {
        char c = san[i];
        if (c == '!' || c == '?') continue;
        clean[clen++] = c;
    }
    clean[clen] = '\0';
    if (clen == 0) return false;

    strncpy(outPly.san, clean, sizeof(outPly.san) - 1);
    outPly.san[sizeof(outPly.san) - 1] = '\0';

    // Strip trailing + or # for parsing, recording flags
    while (clen > 0 && (clean[clen - 1] == '+' || clean[clen - 1] == '#')) {
        if (clean[clen - 1] == '+') outPly.flags |= FLAG_CHECK;
        if (clean[clen - 1] == '#') outPly.flags |= (FLAG_CHECK | FLAG_MATE);
        clean[--clen] = '\0';
    }

    bool white = state.whiteToMove;

    // Handle castling
    if (strcmp(clean, "O-O") == 0 || strcmp(clean, "0-0") == 0) {
        outPly.flags |= FLAG_CASTLE_K;
        outPly.fromSq = white ? 4 : 60;
        outPly.toSq   = white ? 6 : 62;
        return applyPackedPly(outPly);
    }
    if (strcmp(clean, "O-O-O") == 0 || strcmp(clean, "0-0-0") == 0) {
        outPly.flags |= FLAG_CASTLE_Q;
        outPly.fromSq = white ? 4 : 60;
        outPly.toSq   = white ? 2 : 58;
        return applyPackedPly(outPly);
    }

    // Parse promotion suffix (=Q, =R, =B, =N)
    if (clen >= 2 && clean[clen - 2] == '=') {
        char pc = (char)toupper((unsigned char)clean[clen - 1]);
        outPly.flags |= FLAG_PROMO;
        if (pc == 'Q')      outPly.promoPiece = white ? PIECE_WQ : PIECE_BQ;
        else if (pc == 'R') outPly.promoPiece = white ? PIECE_WR : PIECE_BR;
        else if (pc == 'B') outPly.promoPiece = white ? PIECE_WB : PIECE_BB;
        else if (pc == 'N') outPly.promoPiece = white ? PIECE_WN : PIECE_BN;
        else return false;
        clen -= 2;
        clean[clen] = '\0';
    }

    if (clen < 2) return false;

    // Destination square is the last 2 characters
    uint8_t toSq = uciToSq(&clean[clen - 2]);
    if (toSq == SQ_NONE) return false;
    outPly.toSq = toSq;
    clen -= 2;
    clean[clen] = '\0';

    // Determine piece type
    uint8_t movingPiece = white ? PIECE_WP : PIECE_BP;
    size_t idx = 0;
    if (clen > 0 && isupper((unsigned char)clean[0])) {
        char p = clean[0];
        if (p == 'N')      movingPiece = white ? PIECE_WN : PIECE_BN;
        else if (p == 'B') movingPiece = white ? PIECE_WB : PIECE_BB;
        else if (p == 'R') movingPiece = white ? PIECE_WR : PIECE_BR;
        else if (p == 'Q') movingPiece = white ? PIECE_WQ : PIECE_BQ;
        else if (p == 'K') movingPiece = white ? PIECE_WK : PIECE_BK;
        else return false;
        idx = 1;
    }

    bool isCapture = false;
    int disambigFile = -1;
    int disambigRank = -1;

    for (size_t i = idx; i < clen; i++) {
        char c = clean[i];
        if (c == 'x') {
            isCapture = true;
        } else if (c >= 'a' && c <= 'h') {
            disambigFile = c - 'a';
        } else if (c >= '1' && c <= '8') {
            disambigRank = c - '1';
        }
    }

    if (isCapture) outPly.flags |= FLAG_CAPTURE;

    bool isEp = false;
    if ((movingPiece == PIECE_WP || movingPiece == PIECE_BP) && isCapture &&
        state.squares[toSq] == PIECE_EMPTY && toSq == state.epSquare) {
        isEp = true;
        outPly.flags |= FLAG_EP;
    }

    // Find matching legal piece on the board
    uint8_t foundFrom = SQ_NONE;
    for (uint8_t sq = 0; sq < 64; sq++) {
        if (state.squares[sq] != movingPiece) continue;
        int f = sq & 7;
        int r = sq >> 3;
        if (disambigFile >= 0 && f != disambigFile) continue;
        if (disambigRank >= 0 && r != disambigRank) continue;
        if (!canPieceReach(sq, toSq, movingPiece, isCapture)) continue;
        // Verify destination isn't occupied by friendly piece
        uint8_t target = state.squares[toSq];
        if (target != PIECE_EMPTY && isWhitePiece(target) == white) continue;
        // Verify move doesn't leave own king in check
        if (leavesKingInCheck(sq, toSq, isEp)) continue;

        foundFrom = sq;
        break;
    }

    if (foundFrom == SQ_NONE) return false;
    outPly.fromSq = foundFrom;
    return applyPackedPly(outPly);
}

bool ChessEngine::rebuildToPly(const StoredGame& game, uint16_t ply) {
    reset();
    uint16_t limit = (ply <= game.meta.plyCount) ? ply : game.meta.plyCount;
    for (uint16_t i = 0; i < limit; i++) {
        if (!applyPackedPly(game.plies[i])) return false;
    }
    return true;
}

int ChessEngine::materialBalance() const {
    static const int vals[13] = {
        0,
        1, 3, 3, 5, 9, 0,
        -1, -3, -3, -5, -9, 0
    };
    int sum = 0;
    for (int i = 0; i < 64; i++) {
        uint8_t p = state.squares[i];
        if (p < 13) sum += vals[p];
    }
    return sum;
}
