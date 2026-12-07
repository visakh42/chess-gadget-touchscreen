#pragma once

#include "game_types.h"
#include "chess_engine.h"
#include "storage_manager.h"
#include <memory>

enum DirtyFlag : uint8_t {
    DIRTY_NONE  = 0,
    DIRTY_CLOCK = 1 << 0,
    DIRTY_BOARD = 1 << 1,
    DIRTY_ALL   = 1 << 2
};

class PlaybackController {
public:
    PlaybackController();

    bool initFromStorage(StorageManager* storage);
    void loadStandaloneGame(const StoredGame& game);

    uint8_t tick(uint32_t dtMs);

    bool nextMove();
    bool prevMove();
    void togglePlay();
    bool nextGame();
    bool prevGame();
    bool selectGame(uint16_t idx);

    bool isDailySyncDue(int64_t nowEpochSec, uint32_t uptimeSec, uint32_t syncIntervalSec) const;

    // Accessors for UI
    bool hasGame() const { return hasLoadedGame_; }
    bool isPlaying() const { return playing_; }
    bool isAtEnd() const { return hasLoadedGame_ && currentPly_ >= game_->meta.plyCount; }
    uint16_t gameCount() const { return index_.count; }
    uint16_t currentGameIndex() const { return currentGameIdx_; }
    uint16_t currentPly() const { return currentPly_; }
    uint16_t totalPlies() const { return hasLoadedGame_ ? game_->meta.plyCount : 0; }
    const GameIndex& index() const { return index_; }
    const StoredGame& currentGame() const { return *game_; }
    const BoardState& board() const { return engine_.state; }
    int materialBalance() const { return engine_.materialBalance(); }

    // Last played ply (nullptr when at ply 0)
    const PackedPly* lastPly() const;
    // Upcoming ply (nullptr when at end)
    const PackedPly* upcomingPly() const;

    // Live clocks in centiseconds (including real-time countdown during active think)
    int32_t whiteClockCs() const;
    int32_t blackClockCs() const;
    uint32_t activeThinkElapsedMs() const { return elapsedThinkMs_; }
    uint32_t activeThinkTargetMs() const;

    void setEndGameHoldMs(uint32_t ms) { endHoldTargetMs_ = ms; }

private:
    StorageManager* storage_;
    GameIndex index_;
    std::unique_ptr<StoredGame> game_;
    ChessEngine engine_;

    bool     hasLoadedGame_;
    bool     playing_;
    uint16_t currentGameIdx_;
    uint16_t currentPly_;
    uint32_t elapsedThinkMs_;
    uint32_t endGameHoldMs_;
    uint32_t endHoldTargetMs_;
    int32_t  lastDisplayedWClockSec_;
    int32_t  lastDisplayedBClockSec_;

    bool loadGameAtIndex(uint16_t idx);
    int32_t baseClockCsForSide(bool white) const;
};
