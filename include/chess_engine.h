#pragma once

#include "game_types.h"

struct BoardState {
    uint8_t  squares[64];     // PieceCode per square (0..63, a1=0, h8=63)
    bool     whiteToMove;
    uint8_t  castlingRights;  // bit0=WK, bit1=WQ, bit2=BK, bit3=BQ
    uint8_t  epSquare;        // SQ_NONE or 0..63 target square
    uint16_t halfmoveClock;
    uint16_t fullmoveNumber;
    uint8_t  lastFromSq;
    uint8_t  lastToSq;
    uint8_t  inCheckSq;       // King square if side-to-move is in check, else SQ_NONE
};

class ChessEngine {
public:
    BoardState state;

    ChessEngine() { reset(); }

    void reset();
    bool applyPackedPly(const PackedPly& ply);
    bool parseAndApplySan(const char* san, PackedPly& outPly);
    bool rebuildToPly(const StoredGame& game, uint16_t ply);

    bool isSquareAttacked(uint8_t sq, bool byWhite) const;
    bool isKingInCheck(bool whiteKing) const;
    int  materialBalance() const; // White minus Black in pawn units

    static uint8_t uciToSq(const char* uci2);
    static void    sqToStr(uint8_t sq, char out[3]);

private:
    bool canPieceReach(uint8_t fromSq, uint8_t toSq, uint8_t piece, bool isCapture) const;
    bool leavesKingInCheck(uint8_t fromSq, uint8_t toSq, bool isEp) const;
    uint8_t findKing(bool whiteKing) const;
};
