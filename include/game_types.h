#pragma once

#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <string.h>

static constexpr uint16_t MAX_PLIES = 320;
static constexpr uint8_t  SQ_NONE   = 255;
static constexpr int16_t  EVAL_NONE = -32768;

enum PieceCode : uint8_t {
    PIECE_EMPTY = 0,
    PIECE_WP = 1, PIECE_WN = 2, PIECE_WB = 3, PIECE_WR = 4, PIECE_WQ = 5, PIECE_WK = 6,
    PIECE_BP = 7, PIECE_BN = 8, PIECE_BB = 9, PIECE_BR = 10, PIECE_BQ = 11, PIECE_BK = 12
};

enum MoveFlag : uint8_t {
    FLAG_NONE     = 0,
    FLAG_CAPTURE  = 1 << 0,
    FLAG_EP       = 1 << 1,
    FLAG_CASTLE_K = 1 << 2,
    FLAG_CASTLE_Q = 1 << 3,
    FLAG_PROMO    = 1 << 4,
    FLAG_CHECK    = 1 << 5,
    FLAG_MATE     = 1 << 6
};

enum MoveJudgment : uint8_t {
    JUDGMENT_NONE       = 0,
    JUDGMENT_INACCURACY = 1,
    JUDGMENT_MISTAKE    = 2,
    JUDGMENT_BLUNDER    = 3
};

enum WinnerSide : uint8_t {
    WINNER_NONE  = 0,
    WINNER_WHITE = 1,
    WINNER_BLACK = 2,
    WINNER_DRAW  = 3
};

struct PackedPly {
    uint8_t  fromSq;       // 0..63 (a1=0, h1=7, a8=56, h8=63)
    uint8_t  toSq;         // 0..63
    uint8_t  promoPiece;   // PieceCode (0 if none)
    uint8_t  flags;        // MoveFlag bitmask
    char     san[10];      // SAN token e.g. "Qxe5+"
    int32_t  clockAfterCs; // Remaining clock in centiseconds (-1 if unknown)
    uint32_t thinkTimeMs;  // Actual time spent on this ply in ms
    int16_t  evalCp;       // Centipawns from White perspective (EVAL_NONE if unanalysed)
    int8_t   mateIn;       // >0 White mates in N, <0 Black mates in |N|, 0 if none
    uint8_t  judgment;     // MoveJudgment
    uint8_t  bestFromSq;   // Stockfish best move from square (SQ_NONE if none)
    uint8_t  bestToSq;     // Stockfish best move to square (SQ_NONE if none)
    char     bestSan[24];  // Best variation first few SAN moves
};

struct PlayerInfo {
    char     name[24];
    char     title[6];
    uint16_t rating;
    int16_t  ratingDiff;
    uint8_t  accuracy;     // 0..100 (255 if unavailable)
    uint16_t inaccuracy;
    uint16_t mistake;
    uint16_t blunder;
    uint16_t acpl;
    uint8_t  hasAnalysis;  // 1 if player accuracy stats exist
};

struct GameMeta {
    char       id[12];
    int64_t    createdAtMs;
    PlayerInfo white;
    PlayerInfo black;
    uint16_t   clockInitialSec;
    uint16_t   clockIncrementSec;
    char       openingEco[6];
    char       openingName[48];
    uint8_t    openingPly;
    char       status[16];
    uint8_t    winner;       // WinnerSide
    uint8_t    hasAnalysis;  // 1 if Stockfish per-move evals exist
    uint16_t   plyCount;
    uint16_t   avgRating;
};

struct StoredGame {
    GameMeta  meta;
    PackedPly plies[MAX_PLIES];
};

static constexpr uint32_t INDEX_MAGIC   = 0x43485456; // "CHTV"
static constexpr uint16_t INDEX_VERSION = 1;
static constexpr uint8_t  INDEX_MAX_GAMES = 24;

struct GameIndexEntry {
    char     id[12];
    int64_t  createdAtMs;
    uint16_t avgRating;
    uint16_t plyCount;
    uint8_t  hasAnalysis;
    uint8_t  reserved[3];
    uint32_t fileBytes;
    char     whiteName[24];
    char     blackName[24];
    uint16_t whiteRating;
    uint16_t blackRating;
};

struct GameIndex {
    uint32_t       magic;
    uint16_t       version;
    uint16_t       count;
    int64_t        lastSyncEpochSec;
    GameIndexEntry entries[INDEX_MAX_GAMES];
};

inline bool isWhitePiece(uint8_t p) { return p >= PIECE_WP && p <= PIECE_WK; }
inline bool isBlackPiece(uint8_t p) { return p >= PIECE_BP && p <= PIECE_BK; }

// Lichess official centipawn -> White win percentage [0..100]
inline float evalToWhiteWinPct(int16_t evalCp, int8_t mateIn) {
    if (mateIn > 0) return 100.0f;
    if (mateIn < 0) return 0.0f;
    if (evalCp == EVAL_NONE) return 50.0f;
    float cp = (float)evalCp;
    if (cp > 2000.0f) cp = 2000.0f;
    if (cp < -2000.0f) cp = -2000.0f;
    float pct = 50.0f + 50.0f * (2.0f / (1.0f + expf(-0.00368208f * cp)) - 1.0f);
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;
    return pct;
}
