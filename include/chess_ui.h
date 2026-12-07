#pragma once

#include "playback_controller.h"
#include "storage_manager.h"

enum UiAction : uint8_t {
    UI_ACT_NONE = 0,
    UI_ACT_PREV_GAME,
    UI_ACT_PREV_MOVE,
    UI_ACT_TOGGLE_PLAY,
    UI_ACT_NEXT_MOVE,
    UI_ACT_NEXT_GAME,
    UI_ACT_CYCLE_BRIGHTNESS,
    UI_ACT_SYNC_NOW,
    UI_ACT_WATCH_DEMO,
    UI_ACT_TOGGLE_ARROW
};

#ifdef ARDUINO
#include "display_driver.h"

class ChessUI {
public:
    ChessUI();

    void toggleArrow() { showArrow_ = !showArrow_; }
    bool showArrow() const { return showArrow_; }

    void drawFullScreen(DisplayDriver& drv, const PlaybackController& pb,
                        const StorageStats& stats, bool wifiActive);

    // Fast partial 1Hz update for live clocks and active think timer
    void drawLiveClocksUpdate(DisplayDriver& drv, const PlaybackController& pb);

    void drawSyncProgress(DisplayDriver& drv, const char* title,
                          const char* detail, int pct);

    void drawSetupScreen(DisplayDriver& drv, const char* apSsid,
                         const char* apIp, bool hasCachedGames);

    UiAction hitTest(int16_t x, int16_t y, bool inSetupScreen) const;

private:
    bool showArrow_;
    uint16_t whiteSpriteLut_[16];
    uint16_t blackSpriteLut_[16];

    void initSpriteLuts();
    void drawTopBar(Arduino_GFX* g, const PlaybackController& pb,
                    const StorageStats& stats, bool wifiActive, uint8_t brtPct);
    void drawPlayerBar(Arduino_GFX* g, int16_t y, const PlayerInfo& p,
                       int32_t clockCs, bool isWhite, bool isActiveTurn, bool showTurn);
    void drawEvalBar(Arduino_GFX* g, const PackedPly* lastPly);
    void drawBoard(Arduino_GFX* g, uint16_t* fb, const PlaybackController& pb);
    void drawPieceSprite(uint16_t* fb, int16_t dstX, int16_t dstY, uint8_t piece);
    void drawArrow(Arduino_GFX* g, uint8_t fromSq, uint8_t toSq, uint16_t color);
    void drawSidebar(Arduino_GFX* g, const PlaybackController& pb);
    void drawThinkProgress(Arduino_GFX* g, const PlaybackController& pb);
    void drawControls(Arduino_GFX* g, bool playing);

    static void formatClock(int32_t cs, char* out, size_t outSize);
    static void formatEval(int16_t evalCp, int8_t mateIn, char* out, size_t outSize);
    static uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t a4);
};
#endif
