#ifdef ARDUINO

#include "chess_ui.h"
#include "board_config.h"
#include "piece_sprites.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

// RGB565 Palette
static constexpr uint16_t COL_BG          = 0x10A2; // #121418
static constexpr uint16_t COL_BAR_BG      = 0x18E3; // #191C22
static constexpr uint16_t COL_CARD_BG     = 0x1904; // #1A1E26
static constexpr uint16_t COL_BORDER      = 0x31A7; // #32363E
static constexpr uint16_t COL_TEXT        = 0xF7BE; // #F3F4F6
static constexpr uint16_t COL_MUTED       = 0x9CF3; // #9CA3AF
static constexpr uint16_t COL_ACCENT      = 0x3652; // #34C894 (emerald)
static constexpr uint16_t COL_BLUE        = 0x233D; // #2563EB
static constexpr uint16_t COL_AMBER       = 0xFD02; // #F59E0B
static constexpr uint16_t COL_ORANGE      = 0xF322; // #EA580C
static constexpr uint16_t COL_RED         = 0xD965; // #DC2626
static constexpr uint16_t COL_SKY         = 0x0419; // #0284C7
static constexpr uint16_t COL_SQ_LIGHT    = 0xEF19; // #EEE0C8
static constexpr uint16_t COL_SQ_DARK     = 0x9B48; // #9A6B44
static constexpr uint16_t COL_SQ_HL_L     = 0xDE8D; // #DDD26E
static constexpr uint16_t COL_SQ_HL_D     = 0xAC87; // #ABA03C
static constexpr uint16_t COL_SQ_CHECK    = 0xD269; // #D44D4D
static constexpr uint16_t COL_CLK_ACTIVE  = 0x1C88; // #1E4D3B
static constexpr uint16_t COL_CLK_IDLE    = 0x2124; // #20242A
static constexpr uint16_t COL_BTN_BG      = 0x2966; // #2A2E36

// Geometry constants (480x480)
static constexpr int16_t TOP_H      = 24;
static constexpr int16_t BLK_BAR_Y  = 24;
static constexpr int16_t PBAR_H     = 34;
static constexpr int16_t MAIN_Y     = 58;
static constexpr int16_t MAIN_H     = 352;
static constexpr int16_t EVAL_X     = 4;
static constexpr int16_t EVAL_W     = 28;
static constexpr int16_t BOARD_X    = 36;
static constexpr int16_t BOARD_Y    = 58;
static constexpr int16_t SQ_SZ      = 44; // 8 * 44 = 352
static constexpr int16_t SIDE_X     = 392;
static constexpr int16_t SIDE_W     = 84;
static constexpr int16_t WHT_BAR_Y  = 410;
static constexpr int16_t CTRL_Y     = 444;
static constexpr int16_t CTRL_H     = 36;

static inline uint16_t rgb888To565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

ChessUI::ChessUI() : showArrow_(true) {
    initSpriteLuts();
}

void ChessUI::initSpriteLuts() {
    for (int i = 0; i < 16; i++) {
        uint8_t lum = (uint8_t)(i * 17);
        // White piece: warm ivory with crisp dark charcoal outline
        uint8_t wr = (uint8_t)((lum > 248) ? 255 : (lum + 6 > 255 ? 255 : lum + 6));
        uint8_t wg = (uint8_t)((lum + 3 > 255) ? 255 : lum + 3);
        uint8_t wb = (uint8_t)((lum * 94) / 100);
        whiteSpriteLut_[i] = rgb888To565(wr, wg, wb);

        // Black piece: deep obsidian with warm silver-ivory outline/details
        uint8_t br = lum;
        uint8_t bg = lum;
        uint8_t bb = (uint8_t)((lum + 6 > 255) ? 255 : lum + 6);
        blackSpriteLut_[i] = rgb888To565(br, bg, bb);
    }
}

uint16_t ChessUI::blend565(uint16_t bg, uint16_t fg, uint8_t a4) {
    if (a4 == 0) return bg;
    if (a4 == 15) return fg;
    uint32_t bgR = (bg >> 11) & 0x1F;
    uint32_t bgG = (bg >> 5)  & 0x3F;
    uint32_t bgB = bg & 0x1F;
    uint32_t fgR = (fg >> 11) & 0x1F;
    uint32_t fgG = (fg >> 5)  & 0x3F;
    uint32_t fgB = fg & 0x1F;
    uint32_t inv = 15U - a4;
    uint32_t r = (bgR * inv + fgR * a4 + 7U) / 15U;
    uint32_t g = (bgG * inv + fgG * a4 + 7U) / 15U;
    uint32_t b = (bgB * inv + fgB * a4 + 7U) / 15U;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

void ChessUI::formatClock(int32_t cs, char* out, size_t outSize) {
    if (cs < 0) {
        snprintf(out, outSize, "--:--");
        return;
    }
    int32_t totalSec = (cs + 99) / 100;
    if (totalSec < 0) totalSec = 0;
    int32_t hrs  = totalSec / 3600;
    int32_t mins = (totalSec % 3600) / 60;
    int32_t secs = totalSec % 60;
    if (hrs > 0) {
        snprintf(out, outSize, "%d:%02d:%02d", (int)hrs, (int)mins, (int)secs);
    } else {
        snprintf(out, outSize, "%02d:%02d", (int)mins, (int)secs);
    }
}

void ChessUI::formatEval(int16_t evalCp, int8_t mateIn, char* out, size_t outSize) {
    if (mateIn > 0) {
        snprintf(out, outSize, "+M%d", (int)mateIn);
    } else if (mateIn < 0) {
        snprintf(out, outSize, "-M%d", (int)(-mateIn));
    } else if (evalCp == EVAL_NONE) {
        snprintf(out, outSize, "--");
    } else {
        float pawns = (float)evalCp / 100.0f;
        if (fabsf(pawns) >= 10.0f) {
            snprintf(out, outSize, "%+.0f", (double)pawns);
        } else {
            snprintf(out, outSize, "%+.1f", (double)pawns);
        }
    }
}

void ChessUI::drawTopBar(Arduino_GFX* g, const PlaybackController& pb,
                         const StorageStats& stats, bool wifiActive, uint8_t brtPct) {
    g->fillRect(0, 0, SCREEN_WIDTH, TOP_H, COL_BAR_BG);
    g->drawFastHLine(0, TOP_H - 1, SCREEN_WIDTH, COL_BORDER);

    char leftBuf[64];
    if (pb.hasGame()) {
        const GameMeta& m = pb.currentGame().meta;
        int minInit = m.clockInitialSec / 60;
        char openingShort[22];
        strncpy(openingShort, m.openingName, sizeof(openingShort) - 1);
        openingShort[sizeof(openingShort) - 1] = '\0';
        snprintf(leftBuf, sizeof(leftBuf), "G%u/%u %d+%u %s %s",
                 (unsigned)(pb.currentGameIndex() + 1),
                 (unsigned)(pb.gameCount() > 0 ? pb.gameCount() : 1),
                 minInit,
                 (unsigned)m.clockIncrementSec,
                 m.openingEco,
                 openingShort);
    } else {
        snprintf(leftBuf, sizeof(leftBuf), "ESP32 Chess TV (%u cached)", (unsigned)stats.gameCount);
    }

    // Truncate cleanly before right-hand buttons (x=342 => ~55 chars at 6px)
    leftBuf[54] = '\0';
    g->setTextSize(1);
    g->setTextColor(COL_TEXT);
    g->setCursor(6, 8);
    g->print(leftBuf);

    // Wi-Fi status badge (battery indicator)
    g->fillRoundRect(340, 3, 46, 18, 3, wifiActive ? COL_BLUE : COL_CARD_BG);
    g->drawRoundRect(340, 3, 46, 18, 3, wifiActive ? COL_BLUE : COL_BORDER);
    g->setTextColor(wifiActive ? COL_TEXT : COL_ACCENT);
    g->setCursor(345, 8);
    g->print(wifiActive ? "NET:ON" : "LOWPWR");

    // [BRT] button
    g->fillRoundRect(390, 2, 42, 19, 4, COL_BTN_BG);
    g->drawRoundRect(390, 2, 42, 19, 4, COL_BORDER);
    g->setTextColor(COL_TEXT);
    g->setCursor(394, 8);
    char bBuf[8];
    snprintf(bBuf, sizeof(bBuf), "%u%%", (unsigned)brtPct);
    g->print(bBuf);

    // [SYNC] button
    g->fillRoundRect(436, 2, 40, 19, 4, COL_BTN_BG);
    g->drawRoundRect(436, 2, 40, 19, 4, COL_BORDER);
    g->setTextColor(COL_SKY);
    g->setCursor(444, 8);
    g->print("SYNC");
}

void ChessUI::drawPlayerBar(Arduino_GFX* g, int16_t y, const PlayerInfo& p,
                            int32_t clockCs, bool isWhite, bool isActiveTurn, bool showTurn) {
    g->fillRect(0, y, SCREEN_WIDTH, PBAR_H, COL_BAR_BG);
    g->drawFastHLine(0, y + PBAR_H - 1, SCREEN_WIDTH, COL_BORDER);

    // Turn indicator stripe on far left
    uint16_t stripeCol = (showTurn && isActiveTurn) ? COL_ACCENT : COL_BORDER;
    g->fillRect(0, y + 2, 4, PBAR_H - 4, stripeCol);

    // Color square icon (white/black)
    g->fillRect(8, y + 6, 8, 8, isWhite ? 0xFFFF : 0x2104);
    g->drawRect(8, y + 6, 8, 8, COL_MUTED);

    int16_t curX = 20;
    g->setTextSize(1);

    // Title pill if titled
    if (p.title[0]) {
        int16_t tw = (int16_t)(strlen(p.title) * 6 + 6);
        g->fillRoundRect(curX, y + 4, tw, 12, 2, COL_AMBER);
        g->setTextColor(0x0000);
        g->setCursor(curX + 3, y + 6);
        g->print(p.title);
        curX += tw + 4;
    }

    // Username + rating
    char nameBuf[36];
    if (p.ratingDiff != 0) {
        snprintf(nameBuf, sizeof(nameBuf), "%.18s (%u %+d)", p.name, (unsigned)p.rating, (int)p.ratingDiff);
    } else {
        snprintf(nameBuf, sizeof(nameBuf), "%.18s (%u)", p.name, (unsigned)p.rating);
    }
    g->setTextColor(COL_TEXT);
    g->setCursor(curX, y + 6);
    g->print(nameBuf);

    // Second line: Accuracy + mistake counts
    g->setCursor(20, y + 20);
    if (p.hasAnalysis && p.accuracy <= 100) {
        char accBuf[20];
        snprintf(accBuf, sizeof(accBuf), "Acc %u%%  ", (unsigned)p.accuracy);
        g->setTextColor(COL_ACCENT);
        g->print(accBuf);

        char errBuf[28];
        g->setTextColor(COL_AMBER);
        snprintf(errBuf, sizeof(errBuf), "?!%u ", (unsigned)p.inaccuracy);
        g->print(errBuf);

        g->setTextColor(COL_ORANGE);
        snprintf(errBuf, sizeof(errBuf), "?%u ", (unsigned)p.mistake);
        g->print(errBuf);

        g->setTextColor(COL_RED);
        snprintf(errBuf, sizeof(errBuf), "??%u", (unsigned)p.blunder);
        g->print(errBuf);
    } else {
        g->setTextColor(COL_MUTED);
        g->print(isWhite ? "White • Classical Rated" : "Black • Classical Rated");
    }

    // Clock Pill on right (x=364..474, w=110)
    char clkStr[16];
    formatClock(clockCs, clkStr, sizeof(clkStr));
    uint16_t clkBg = (showTurn && isActiveTurn) ? COL_CLK_ACTIVE : COL_CLK_IDLE;
    uint16_t clkBd = (showTurn && isActiveTurn) ? COL_ACCENT : COL_BORDER;
    g->fillRoundRect(364, y + 3, 110, PBAR_H - 6, 5, clkBg);
    g->drawRoundRect(364, y + 3, 110, PBAR_H - 6, 5, clkBd);

    g->setTextSize(2);
    g->setTextColor((showTurn && isActiveTurn) ? 0xFFFF : COL_TEXT);
    int16_t strW = (int16_t)strlen(clkStr) * 12;
    g->setCursor(364 + (110 - strW) / 2, y + 9);
    g->print(clkStr);
}

void ChessUI::drawEvalBar(Arduino_GFX* g, const PackedPly* lastPly) {
    int16_t evalCp = lastPly ? lastPly->evalCp : 15;
    int8_t mateIn  = lastPly ? lastPly->mateIn : 0;
    float whitePct = evalToWhiteWinPct(evalCp, mateIn);

    int16_t innerH = MAIN_H - 2;
    int16_t whiteH = (int16_t)roundf((float)innerH * whitePct / 100.0f);
    if (whiteH < 2) whiteH = 2;
    if (whiteH > innerH - 2) whiteH = innerH - 2;
    int16_t blackH = innerH - whiteH;

    g->drawRect(EVAL_X, MAIN_Y, EVAL_W, MAIN_H, COL_BORDER);
    // Top = Black side
    g->fillRect(EVAL_X + 1, MAIN_Y + 1, EVAL_W - 2, blackH, 0x18E3);
    // Bottom = White side
    g->fillRect(EVAL_X + 1, MAIN_Y + 1 + blackH, EVAL_W - 2, whiteH, 0xF79E);
    // Midline 0.0 marker
    g->drawFastHLine(EVAL_X + 1, MAIN_Y + MAIN_H / 2, EVAL_W - 2, COL_RED);

    char evStr[10];
    formatEval(evalCp, mateIn, evStr, sizeof(evStr));
    g->setTextSize(1);
    int16_t evX = EVAL_X + (EVAL_W - (int16_t)strlen(evStr) * 6) / 2;
    if (evX < EVAL_X + 1) evX = EVAL_X + 1;
    if (whitePct >= 50.0f) {
        g->setTextColor(0x0000);
        g->setCursor(evX, MAIN_Y + MAIN_H - 12);
    } else {
        g->setTextColor(0xFFFF);
        g->setCursor(evX, MAIN_Y + 4);
    }
    g->print(evStr);
}

void ChessUI::drawPieceSprite(uint16_t* fb, int16_t dstX, int16_t dstY, uint8_t piece) {
    if (!fb || piece < PIECE_WP || piece > PIECE_BK) return;
    uint8_t spriteIdx = piece - 1;
    const uint8_t* src = PIECE_SPRITES[spriteIdx];
    const uint16_t* lut = (piece <= PIECE_WK) ? whiteSpriteLut_ : blackSpriteLut_;

    for (int r = 0; r < SQ_SZ; r++) {
        uint16_t* rowPtr = fb + (int32_t)(dstY + r) * SCREEN_WIDTH + dstX;
        const uint8_t* sRow = src + r * SQ_SZ;
        for (int c = 0; c < SQ_SZ; c++) {
            uint8_t packed = pgm_read_byte(sRow + c);
            uint8_t a4 = packed >> 4;
            if (a4 == 0) continue;
            uint16_t fg = lut[packed & 0x0F];
            if (a4 == 15) {
                rowPtr[c] = fg;
            } else {
                rowPtr[c] = blend565(rowPtr[c], fg, a4);
            }
        }
    }
}

void ChessUI::drawArrow(Arduino_GFX* g, uint8_t fromSq, uint8_t toSq, uint16_t color) {
    if (fromSq >= 64 || toSq >= 64 || fromSq == toSq) return;
    int ff = fromSq & 7, fr = fromSq >> 3;
    int tf = toSq & 7,   tr = toSq >> 3;

    float x1 = (float)(BOARD_X + ff * SQ_SZ + SQ_SZ / 2);
    float y1 = (float)(BOARD_Y + (7 - fr) * SQ_SZ + SQ_SZ / 2);
    float x2 = (float)(BOARD_X + tf * SQ_SZ + SQ_SZ / 2);
    float y2 = (float)(BOARD_Y + (7 - tr) * SQ_SZ + SQ_SZ / 2);

    float dx = x2 - x1;
    float dy = y2 - y1;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 4.0f) return;
    float ux = dx / len;
    float uy = dy / len;
    float px = -uy;
    float py = ux;

    // Shorten tip slightly so arrowhead sits cleanly inside target square
    float ex = x2 - ux * 5.0f;
    float ey = y2 - uy * 5.0f;
    float sx = x1 + ux * 6.0f;
    float sy = y1 + uy * 6.0f;

    // Draw thick 3px shaft
    for (int o = -1; o <= 1; o++) {
        g->drawLine((int16_t)(sx + px * o), (int16_t)(sy + py * o),
                    (int16_t)(ex - ux * 7.0f + px * o), (int16_t)(ey - uy * 7.0f + py * o), color);
    }

    // Arrowhead triangle
    int16_t tipX = (int16_t)ex;
    int16_t tipY = (int16_t)ey;
    int16_t b1X  = (int16_t)(ex - ux * 11.0f + px * 6.0f);
    int16_t b1Y  = (int16_t)(ey - uy * 11.0f + py * 6.0f);
    int16_t b2X  = (int16_t)(ex - ux * 11.0f - px * 6.0f);
    int16_t b2Y  = (int16_t)(ey - uy * 11.0f - py * 6.0f);
    g->fillTriangle(tipX, tipY, b1X, b1Y, b2X, b2Y, color);
}

void ChessUI::drawBoard(Arduino_GFX* g, uint16_t* fb, const PlaybackController& pb) {
    const BoardState& b = pb.board();

    for (int rank = 7; rank >= 0; rank--) {
        for (int file = 0; file < 8; file++) {
            uint8_t sq = (uint8_t)(rank * 8 + file);
            int16_t x = BOARD_X + file * SQ_SZ;
            int16_t y = BOARD_Y + (7 - rank) * SQ_SZ;

            bool isLight = ((rank + file) & 1) != 0;
            uint16_t sqCol = isLight ? COL_SQ_LIGHT : COL_SQ_DARK;
            if (sq == b.lastFromSq || sq == b.lastToSq) {
                sqCol = isLight ? COL_SQ_HL_L : COL_SQ_HL_D;
            }
            if (sq == b.inCheckSq) {
                sqCol = COL_SQ_CHECK;
            }

            g->fillRect(x, y, SQ_SZ, SQ_SZ, sqCol);

            // Subtle board coordinates
            if (file == 0) {
                g->setTextSize(1);
                g->setTextColor(isLight ? COL_SQ_DARK : COL_SQ_LIGHT);
                g->setCursor(x + 2, y + 2);
                g->print((char)('1' + rank));
            }
            if (rank == 0) {
                g->setTextSize(1);
                g->setTextColor(isLight ? COL_SQ_DARK : COL_SQ_LIGHT);
                g->setCursor(x + SQ_SZ - 7, y + SQ_SZ - 9);
                g->print((char)('a' + file));
            }

            uint8_t piece = b.squares[sq];
            if (piece != PIECE_EMPTY) {
                drawPieceSprite(fb, x, y, piece);
            }
        }
    }

    // Draw Stockfish best-move arrow if enabled and last move was inaccurate/mistake/blunder
    const PackedPly* last = pb.lastPly();
    if (showArrow_ && last && last->judgment >= JUDGMENT_INACCURACY &&
        last->bestFromSq < 64 && last->bestToSq < 64) {
        drawArrow(g, last->bestFromSq, last->bestToSq, COL_ACCENT);
    }
}

void ChessUI::drawThinkProgress(Arduino_GFX* g, const PlaybackController& pb) {
    int16_t y = 196;
    g->fillRect(SIDE_X + 1, y, SIDE_W - 2, 34, COL_CARD_BG);
    g->drawFastHLine(SIDE_X + 2, y, SIDE_W - 4, COL_BORDER);

    uint32_t el = pb.activeThinkElapsedMs();
    uint32_t tg = pb.activeThinkTargetMs();
    if (el > tg && tg > 0) el = tg;

    g->setTextSize(1);
    g->setTextColor(COL_MUTED);
    g->setCursor(SIDE_X + 4, y + 4);
    g->print("THINK");

    char tBuf[18];
    if (tg > 0) {
        snprintf(tBuf, sizeof(tBuf), "%u:%02u/%u:%02u",
                 (unsigned)(el / 60000U), (unsigned)((el / 1000U) % 60U),
                 (unsigned)(tg / 60000U), (unsigned)((tg / 1000U) % 60U));
    } else {
        snprintf(tBuf, sizeof(tBuf), "FINAL");
    }
    g->setTextColor(COL_TEXT);
    g->setCursor(SIDE_X + 4, y + 14);
    g->print(tBuf);

    // Progress bar
    int16_t barW = SIDE_W - 8;
    g->fillRect(SIDE_X + 4, y + 25, barW, 5, COL_BG);
    if (tg > 0) {
        int16_t fillW = (int16_t)(((uint64_t)el * (uint64_t)barW) / tg);
        if (fillW > barW) fillW = barW;
        g->fillRect(SIDE_X + 4, y + 25, fillW, 5, pb.isPlaying() ? COL_ACCENT : COL_AMBER);
    }
}

void ChessUI::drawSidebar(Arduino_GFX* g, const PlaybackController& pb) {
    g->fillRect(SIDE_X, MAIN_Y, SIDE_W, MAIN_H, COL_CARD_BG);
    g->drawRect(SIDE_X, MAIN_Y, SIDE_W, MAIN_H, COL_BORDER);

    const PackedPly* last = pb.lastPly();
    const GameMeta& meta = pb.currentGame().meta;

    // 1. Eval Badge (y = 62..94)
    char evStr[10];
    formatEval(last ? last->evalCp : 15, last ? last->mateIn : 0, evStr, sizeof(evStr));
    uint16_t evCol = COL_TEXT;
    if (last) {
        if (last->mateIn > 0 || last->evalCp >= 100) evCol = COL_ACCENT;
        else if (last->mateIn < 0 || last->evalCp <= -100) evCol = COL_RED;
    }
    g->setTextSize(2);
    g->setTextColor(evCol);
    int16_t evW = (int16_t)strlen(evStr) * 12;
    g->setCursor(SIDE_X + (SIDE_W - evW) / 2, MAIN_Y + 8);
    g->print(evStr);
    g->drawFastHLine(SIDE_X + 2, MAIN_Y + 32, SIDE_W - 4, COL_BORDER);

    // 2. Last Move & Judgment (y = 94..194)
    g->setTextSize(1);
    if (last) {
        uint16_t plyIdx = pb.currentPly() - 1;
        int moveNum = (int)(plyIdx / 2) + 1;
        bool isW = (plyIdx % 2) == 0;
        char mvBuf[18];
        snprintf(mvBuf, sizeof(mvBuf), "%d%s%.8s", moveNum, isW ? "." : "..", last->san);
        g->setTextColor(COL_TEXT);
        g->setCursor(SIDE_X + 4, MAIN_Y + 38);
        g->print(mvBuf);

        const char* jLabel = "GOOD";
        uint16_t jBg = COL_ACCENT;
        uint16_t jFg = 0x0000;
        if (last->judgment == JUDGMENT_BLUNDER) {
            jLabel = "BLUNDER"; jBg = COL_RED; jFg = 0xFFFF;
        } else if (last->judgment == JUDGMENT_MISTAKE) {
            jLabel = "MISTAKE"; jBg = COL_ORANGE; jFg = 0xFFFF;
        } else if (last->judgment == JUDGMENT_INACCURACY) {
            jLabel = "INACC"; jBg = COL_AMBER; jFg = 0x0000;
        } else if (!meta.hasAnalysis) {
            jLabel = "PLAYED"; jBg = COL_BORDER; jFg = COL_TEXT;
        } else if (pb.currentPly() <= meta.openingPly) {
            jLabel = "BOOK"; jBg = COL_SKY; jFg = 0xFFFF;
        }

        g->fillRoundRect(SIDE_X + 4, MAIN_Y + 52, SIDE_W - 8, 15, 3, jBg);
        g->setTextColor(jFg);
        int16_t jW = (int16_t)strlen(jLabel) * 6;
        g->setCursor(SIDE_X + (SIDE_W - jW) / 2, MAIN_Y + 56);
        g->print(jLabel);

        // Best move suggestion line
        if (last->bestSan[0]) {
            g->setTextColor(COL_MUTED);
            g->setCursor(SIDE_X + 4, MAIN_Y + 74);
            g->print("Best:");

            // Wrap up to 3 lines of 12 chars
            char lineBuf[13];
            const char* p = last->bestSan;
            for (int row = 0; row < 3 && *p; row++) {
                size_t n = 0;
                while (p[n] && n < 12) n++;
                memcpy(lineBuf, p, n);
                lineBuf[n] = '\0';
                p += n;
                while (*p == ' ') p++;
                g->setTextColor(COL_ACCENT);
                g->setCursor(SIDE_X + 4, MAIN_Y + 86 + row * 11);
                g->print(lineBuf);
            }
        } else if (meta.hasAnalysis) {
            g->setTextColor(COL_MUTED);
            g->setCursor(SIDE_X + 4, MAIN_Y + 78);
            g->print("Top engine");
            g->setCursor(SIDE_X + 4, MAIN_Y + 89);
            g->print("choice");
        }
    } else {
        g->setTextColor(COL_MUTED);
        g->setCursor(SIDE_X + 4, MAIN_Y + 42);
        g->print("Start pos");
        g->setCursor(SIDE_X + 4, MAIN_Y + 56);
        g->print("Ready 1x");
    }

    // 3. Think time bar (y = 196..230)
    drawThinkProgress(g, pb);

    // 4. Recent moves list (y = 232..348)
    g->drawFastHLine(SIDE_X + 2, 232, SIDE_W - 4, COL_BORDER);
    g->setTextColor(COL_MUTED);
    g->setCursor(SIDE_X + 4, 236);
    g->print("RECENT");

    uint16_t curPly = pb.currentPly();
    int startIdx = (curPly > 6) ? (int)(curPly - 6) : 0;
    for (int i = 0; i < 6; i++) {
        int idx = startIdx + i;
        if (idx >= (int)pb.totalPlies()) break;
        const PackedPly& pl = pb.currentGame().plies[idx];
        int mv = idx / 2 + 1;
        bool isW = (idx % 2) == 0;
        const char* nag = "";
        if (pl.judgment == JUDGMENT_INACCURACY) nag = "?!";
        else if (pl.judgment == JUDGMENT_MISTAKE) nag = "?";
        else if (pl.judgment == JUDGMENT_BLUNDER) nag = "??";

        char rowStr[16];
        snprintf(rowStr, sizeof(rowStr), "%d%s%.7s%s", mv, isW ? "." : "..", pl.san, nag);
        rowStr[12] = '\0';

        int16_t ry = 250 + i * 15;
        bool isCur = (idx == (int)curPly - 1);
        if (isCur) {
            g->fillRect(SIDE_X + 2, ry - 2, SIDE_W - 4, 13, COL_BLUE);
            g->setTextColor(0xFFFF);
        } else {
            g->setTextColor((pl.judgment >= JUDGMENT_MISTAKE) ? COL_ORANGE : COL_TEXT);
        }
        g->setCursor(SIDE_X + 4, ry);
        g->print(rowStr);
    }

    // 5. Ply progress, Material & Status (y = 350..408)
    g->drawFastHLine(SIDE_X + 2, 346, SIDE_W - 4, COL_BORDER);

    char plyBuf[16];
    snprintf(plyBuf, sizeof(plyBuf), "Ply %u/%u", (unsigned)curPly, (unsigned)pb.totalPlies());
    g->setTextColor(COL_MUTED);
    g->setCursor(SIDE_X + 4, 352);
    g->print(plyBuf);

    // Ply bar
    int16_t pBarW = SIDE_W - 8;
    g->fillRect(SIDE_X + 4, 363, pBarW, 4, COL_BG);
    if (pb.totalPlies() > 0) {
        int16_t fw = (int16_t)(((uint32_t)curPly * (uint32_t)pBarW) / pb.totalPlies());
        g->fillRect(SIDE_X + 4, 363, fw, 4, COL_SKY);
    }

    // Material balance
    int mat = pb.materialBalance();
    char matBuf[16];
    if (mat > 0) snprintf(matBuf, sizeof(matBuf), "Mat +%d W", mat);
    else if (mat < 0) snprintf(matBuf, sizeof(matBuf), "Mat +%d B", -mat);
    else snprintf(matBuf, sizeof(matBuf), "Mat Even");
    g->setTextColor(COL_TEXT);
    g->setCursor(SIDE_X + 4, 372);
    g->print(matBuf);

    // Live / Paused / Result badge
    const char* stStr = pb.isPlaying() ? "LIVE 1x" : "PAUSED";
    uint16_t stCol = pb.isPlaying() ? COL_ACCENT : COL_AMBER;
    if (pb.isAtEnd()) {
        if (meta.winner == WINNER_WHITE)      stStr = "1-0 WIN";
        else if (meta.winner == WINNER_BLACK) stStr = "0-1 WIN";
        else                                  stStr = "1/2 DRAW";
        stCol = COL_SKY;
    }
    g->fillRoundRect(SIDE_X + 4, 386, SIDE_W - 8, 17, 3, stCol);
    g->setTextColor(0x0000);
    int16_t sw = (int16_t)strlen(stStr) * 6;
    g->setCursor(SIDE_X + (SIDE_W - sw) / 2, 391);
    g->print(stStr);
}

void ChessUI::drawControls(Arduino_GFX* g, bool playing) {
    g->fillRect(0, CTRL_Y, SCREEN_WIDTH, CTRL_H, COL_BG);

    struct Btn {
        int16_t x, w;
        const char* label;
        uint16_t bg;
    };
    const Btn btns[5] = {
        {4,   90, "|<< PREV", COL_BTN_BG},
        {98,  90, "< MOVE",   COL_BTN_BG},
        {192, 96, playing ? "|| PAUSE" : "> PLAY", playing ? COL_BLUE : COL_AMBER},
        {292, 90, "MOVE >",   COL_BTN_BG},
        {386, 90, "NEXT >>|", COL_BTN_BG}
    };

    g->setTextSize(1);
    for (int i = 0; i < 5; i++) {
        g->fillRoundRect(btns[i].x, CTRL_Y + 3, btns[i].w, CTRL_H - 6, 6, btns[i].bg);
        g->drawRoundRect(btns[i].x, CTRL_Y + 3, btns[i].w, CTRL_H - 6, 6, COL_BORDER);
        g->setTextColor((i == 2 && !playing) ? 0x0000 : COL_TEXT);
        int16_t lw = (int16_t)strlen(btns[i].label) * 6;
        g->setCursor(btns[i].x + (btns[i].w - lw) / 2, CTRL_Y + 14);
        g->print(btns[i].label);
    }
}

void ChessUI::drawFullScreen(DisplayDriver& drv, const PlaybackController& pb,
                             const StorageStats& stats, bool wifiActive) {
    Arduino_GFX* g = drv.gfx();
    uint16_t* fb = ((Arduino_Canvas*)g)->getFramebuffer();
    if (!g || !fb) return;

    g->fillScreen(COL_BG);
    drawTopBar(g, pb, stats, wifiActive, drv.brightnessPct());

    if (pb.hasGame()) {
        const GameMeta& m = pb.currentGame().meta;
        bool wTurn = pb.board().whiteToMove;
        bool showTurn = !pb.isAtEnd();

        drawPlayerBar(g, BLK_BAR_Y, m.black, pb.blackClockCs(), false, !wTurn, showTurn);
        drawEvalBar(g, pb.lastPly());
        drawBoard(g, fb, pb);
        drawSidebar(g, pb);
        drawPlayerBar(g, WHT_BAR_Y, m.white, pb.whiteClockCs(), true, wTurn, showTurn);
    } else {
        g->setTextSize(2);
        g->setTextColor(COL_MUTED);
        g->setCursor(110, 220);
        g->print("No games loaded");
    }

    drawControls(g, pb.isPlaying());
    drv.flush();
}

void ChessUI::drawLiveClocksUpdate(DisplayDriver& drv, const PlaybackController& pb) {
    if (!pb.hasGame()) return;
    Arduino_GFX* g = drv.gfx();
    const GameMeta& m = pb.currentGame().meta;
    bool wTurn = pb.board().whiteToMove;
    bool showTurn = !pb.isAtEnd();

    drawPlayerBar(g, BLK_BAR_Y, m.black, pb.blackClockCs(), false, !wTurn, showTurn);
    drawThinkProgress(g, pb);
    drawPlayerBar(g, WHT_BAR_Y, m.white, pb.whiteClockCs(), true, wTurn, showTurn);

    // Flush only the 3 updated horizontal bands to minimize PSRAM traffic
    drv.flushBand(BLK_BAR_Y, PBAR_H);
    drv.flushBand(196, 34);
    drv.flushBand(WHT_BAR_Y, PBAR_H);
}

void ChessUI::drawSyncProgress(DisplayDriver& drv, const char* title,
                               const char* detail, int pct) {
    Arduino_GFX* g = drv.gfx();
    if (!g) return;

    int16_t bx = 48, by = 160, bw = 384, bh = 150;
    g->fillRoundRect(bx, by, bw, bh, 10, COL_CARD_BG);
    g->drawRoundRect(bx, by, bw, bh, 10, COL_SKY);

    g->setTextSize(2);
    g->setTextColor(COL_TEXT);
    g->setCursor(bx + 20, by + 20);
    g->print(title ? title : "Syncing Lichess...");

    g->setTextSize(1);
    g->setTextColor(COL_MUTED);
    g->setCursor(bx + 20, by + 56);
    g->print(detail ? detail : "");

    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int16_t pbW = bw - 40;
    g->fillRoundRect(bx + 20, by + 88, pbW, 14, 4, COL_BG);
    int16_t fillW = (int16_t)((pbW * pct) / 100);
    if (fillW > 0) {
        g->fillRoundRect(bx + 20, by + 88, fillW, 14, 4, COL_ACCENT);
    }

    char pStr[16];
    snprintf(pStr, sizeof(pStr), "%d%%", pct);
    g->setTextColor(COL_TEXT);
    g->setCursor(bx + 20, by + 114);
    g->print(pStr);

    drv.flush();
}

void ChessUI::drawSetupScreen(DisplayDriver& drv, const char* apSsid,
                              const char* apIp, bool hasCachedGames) {
    Arduino_GFX* g = drv.gfx();
    if (!g) return;

    g->fillScreen(COL_BG);
    g->fillRoundRect(24, 28, 432, 424, 12, COL_CARD_BG);
    g->drawRoundRect(24, 28, 432, 424, 12, COL_BORDER);

    g->setTextSize(2);
    g->setTextColor(COL_ACCENT);
    g->setCursor(52, 54);
    g->print("ESP32 Classical Chess TV");

    g->setTextSize(1);
    g->setTextColor(COL_MUTED);
    g->setCursor(52, 92);
    g->print("Wi-Fi not configured yet. Connect from your phone/PC:");

    g->setTextSize(2);
    g->setTextColor(COL_TEXT);
    g->setCursor(52, 130);
    g->print("Wi-Fi AP:");
    g->setTextColor(COL_SKY);
    g->setCursor(170, 130);
    g->print(apSsid ? apSsid : "ChessTV-Setup");

    g->setTextColor(COL_TEXT);
    g->setCursor(52, 168);
    g->print("Open URL:");
    g->setTextColor(COL_SKY);
    g->setCursor(170, 168);
    g->print(apIp ? apIp : "192.168.4.1");

    g->setTextSize(1);
    g->setTextColor(COL_MUTED);
    g->setCursor(52, 224);
    g->print("1. Join the Wi-Fi network above.");
    g->setCursor(52, 244);
    g->print("2. Enter your home Wi-Fi credentials in the portal.");
    g->setCursor(52, 264);
    g->print("3. Device fetches top classical games once every 24h");
    g->setCursor(52, 280);
    g->print("   and shuts down Wi-Fi to maximize battery life.");

    // Big Watch Demo / Return button at bottom
    g->fillRoundRect(60, 360, 360, 56, 8, COL_BLUE);
    g->drawRoundRect(60, 360, 360, 56, 8, COL_TEXT);
    g->setTextSize(2);
    g->setTextColor(0xFFFF);
    g->setCursor(96, 380);
    g->print(hasCachedGames ? "RESUME CHESS TV" : "WATCH DEMO GAME");

    drv.flush();
}

UiAction ChessUI::hitTest(int16_t x, int16_t y, bool inSetupScreen) const {
    if (inSetupScreen) {
        if (x >= 40 && x <= 440 && y >= 340 && y <= 440) {
            return UI_ACT_WATCH_DEMO;
        }
        return UI_ACT_NONE;
    }

    // Top bar controls (slightly generous hit height y <= 30)
    if (y <= 30) {
        if (x >= 385 && x < 434) return UI_ACT_CYCLE_BRIGHTNESS;
        if (x >= 434) return UI_ACT_SYNC_NOW;
    }

    // Bottom navigation controls (generous hit height y >= 440)
    if (y >= 440) {
        if (x < 96)  return UI_ACT_PREV_GAME;
        if (x < 190) return UI_ACT_PREV_MOVE;
        if (x < 290) return UI_ACT_TOGGLE_PLAY;
        if (x < 384) return UI_ACT_NEXT_MOVE;
        return UI_ACT_NEXT_GAME;
    }

    // Board tap toggles Stockfish best-move arrow
    if (x >= BOARD_X && x < (BOARD_X + 8 * SQ_SZ) &&
        y >= BOARD_Y && y < (BOARD_Y + 8 * SQ_SZ)) {
        return UI_ACT_TOGGLE_ARROW;
    }

    return UI_ACT_NONE;
}

#endif // ARDUINO
