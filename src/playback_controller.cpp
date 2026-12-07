#include "playback_controller.h"
#include <string.h>

PlaybackController::PlaybackController()
    : storage_(nullptr),
      hasLoadedGame_(false),
      playing_(true),
      currentGameIdx_(0),
      currentPly_(0),
      elapsedThinkMs_(0),
      endGameHoldMs_(0),
      endHoldTargetMs_(15000),
      lastDisplayedWClockSec_(-1),
      lastDisplayedBClockSec_(-1) {
    memset(&index_, 0, sizeof(index_));
    game_.reset(new StoredGame());
    memset(game_.get(), 0, sizeof(StoredGame));
}

bool PlaybackController::initFromStorage(StorageManager* storage) {
    storage_ = storage;
    memset(&index_, 0, sizeof(index_));
    hasLoadedGame_ = false;
    currentGameIdx_ = 0;
    currentPly_ = 0;
    elapsedThinkMs_ = 0;
    endGameHoldMs_ = 0;

    if (!storage_ || !storage_->loadIndex(index_) || index_.count == 0) {
        return false;
    }
    return loadGameAtIndex(0);
}

void PlaybackController::loadStandaloneGame(const StoredGame& game) {
    *game_ = game;
    hasLoadedGame_ = (game_->meta.plyCount > 0);
    currentPly_ = 0;
    elapsedThinkMs_ = 0;
    endGameHoldMs_ = 0;
    engine_.reset();

    if (index_.count == 0 && hasLoadedGame_) {
        index_.magic = INDEX_MAGIC;
        index_.version = INDEX_VERSION;
        index_.count = 1;
        index_.lastSyncEpochSec = 0;
        memset(&index_.entries[0], 0, sizeof(GameIndexEntry));
        strncpy(index_.entries[0].id, game_->meta.id, sizeof(index_.entries[0].id) - 1);
        index_.entries[0].avgRating = game_->meta.avgRating;
        index_.entries[0].plyCount = game_->meta.plyCount;
        index_.entries[0].hasAnalysis = game_->meta.hasAnalysis;
        currentGameIdx_ = 0;
    }
    lastDisplayedWClockSec_ = whiteClockCs() / 100;
    lastDisplayedBClockSec_ = blackClockCs() / 100;
}

bool PlaybackController::loadGameAtIndex(uint16_t idx) {
    if (!storage_ || index_.count == 0) return false;
    if (idx >= index_.count) idx = 0;

    if (!storage_->loadGameById(index_.entries[idx].id, *game_)) {
        return false;
    }
    currentGameIdx_ = idx;
    currentPly_ = 0;
    elapsedThinkMs_ = 0;
    endGameHoldMs_ = 0;
    hasLoadedGame_ = true;
    engine_.reset();
    lastDisplayedWClockSec_ = whiteClockCs() / 100;
    lastDisplayedBClockSec_ = blackClockCs() / 100;
    return true;
}

const PackedPly* PlaybackController::lastPly() const {
    if (!hasLoadedGame_ || currentPly_ == 0 || currentPly_ > game_->meta.plyCount) return nullptr;
    return &game_->plies[currentPly_ - 1];
}

const PackedPly* PlaybackController::upcomingPly() const {
    if (!hasLoadedGame_ || currentPly_ >= game_->meta.plyCount) return nullptr;
    return &game_->plies[currentPly_];
}

uint32_t PlaybackController::activeThinkTargetMs() const {
    const PackedPly* p = upcomingPly();
    return p ? p->thinkTimeMs : 0;
}

int32_t PlaybackController::baseClockCsForSide(bool white) const {
    if (!hasLoadedGame_) return 0;
    int32_t initCs = (int32_t)game_->meta.clockInitialSec * 100;
    if (currentPly_ == 0) return initCs;

    // White plies are even indices (0, 2, 4...), Black plies are odd indices (1, 3, 5...)
    for (int i = (int)currentPly_ - 1; i >= 0; i--) {
        bool isWhitePly = ((i % 2) == 0);
        if (isWhitePly == white) {
            int32_t c = game_->plies[i].clockAfterCs;
            return (c >= 0) ? c : initCs;
        }
    }
    return initCs;
}

int32_t PlaybackController::whiteClockCs() const {
    int32_t base = baseClockCsForSide(true);
    if (hasLoadedGame_ && currentPly_ >= 2 && currentPly_ < game_->meta.plyCount && (currentPly_ % 2 == 0)) {
        int32_t spent = (int32_t)(elapsedThinkMs_ / 10U);
        int32_t rem = base - spent;
        return (rem > 0) ? rem : 0;
    }
    return base;
}

int32_t PlaybackController::blackClockCs() const {
    int32_t base = baseClockCsForSide(false);
    if (hasLoadedGame_ && currentPly_ >= 2 && currentPly_ < game_->meta.plyCount && (currentPly_ % 2 == 1)) {
        int32_t spent = (int32_t)(elapsedThinkMs_ / 10U);
        int32_t rem = base - spent;
        return (rem > 0) ? rem : 0;
    }
    return base;
}

uint8_t PlaybackController::tick(uint32_t dtMs) {
    if (!hasLoadedGame_ || !playing_) return DIRTY_NONE;

    uint8_t dirty = DIRTY_NONE;

    if (currentPly_ < game_->meta.plyCount) {
        elapsedThinkMs_ += dtMs;
        uint32_t target = game_->plies[currentPly_].thinkTimeMs;
        if (target < 250) target = 250;

        if (elapsedThinkMs_ >= target) {
            engine_.applyPackedPly(game_->plies[currentPly_]);
            currentPly_++;
            elapsedThinkMs_ = 0;
            dirty |= (DIRTY_BOARD | DIRTY_CLOCK);
        } else {
            int32_t wSec = whiteClockCs() / 100;
            int32_t bSec = blackClockCs() / 100;
            if (wSec != lastDisplayedWClockSec_ || bSec != lastDisplayedBClockSec_) {
                lastDisplayedWClockSec_ = wSec;
                lastDisplayedBClockSec_ = bSec;
                dirty |= DIRTY_CLOCK;
            }
        }
    } else {
        // Holding at end of game before auto-advancing
        endGameHoldMs_ += dtMs;
        if (endGameHoldMs_ >= endHoldTargetMs_) {
            endGameHoldMs_ = 0;
            if (index_.count > 1 && storage_) {
                nextGame();
            } else {
                // Single-game fallback loop
                currentPly_ = 0;
                elapsedThinkMs_ = 0;
                engine_.reset();
            }
            dirty |= DIRTY_ALL;
        }
    }

    return dirty;
}

bool PlaybackController::nextMove() {
    if (!hasLoadedGame_) return false;
    if (currentPly_ >= game_->meta.plyCount) return false;
    bool ok = engine_.applyPackedPly(game_->plies[currentPly_]);
    if (ok) {
        currentPly_++;
        elapsedThinkMs_ = 0;
        endGameHoldMs_ = 0;
        lastDisplayedWClockSec_ = whiteClockCs() / 100;
        lastDisplayedBClockSec_ = blackClockCs() / 100;
    }
    return ok;
}

bool PlaybackController::prevMove() {
    if (!hasLoadedGame_ || currentPly_ == 0) return false;
    currentPly_--;
    elapsedThinkMs_ = 0;
    endGameHoldMs_ = 0;
    bool ok = engine_.rebuildToPly(*game_, currentPly_);
    lastDisplayedWClockSec_ = whiteClockCs() / 100;
    lastDisplayedBClockSec_ = blackClockCs() / 100;
    return ok;
}

void PlaybackController::togglePlay() {
    playing_ = !playing_;
}

bool PlaybackController::nextGame() {
    if (index_.count == 0) return false;
    if (!storage_ || index_.count == 1) {
        currentPly_ = 0;
        elapsedThinkMs_ = 0;
        endGameHoldMs_ = 0;
        engine_.reset();
        return true;
    }
    uint16_t nextIdx = (uint16_t)((currentGameIdx_ + 1) % index_.count);
    return loadGameAtIndex(nextIdx);
}

bool PlaybackController::prevGame() {
    if (index_.count == 0) return false;
    if (!storage_ || index_.count == 1) {
        currentPly_ = 0;
        elapsedThinkMs_ = 0;
        endGameHoldMs_ = 0;
        engine_.reset();
        return true;
    }
    uint16_t prevIdx = (currentGameIdx_ == 0) ? (uint16_t)(index_.count - 1) : (uint16_t)(currentGameIdx_ - 1);
    return loadGameAtIndex(prevIdx);
}

bool PlaybackController::selectGame(uint16_t idx) {
    if (idx >= index_.count) return false;
    return loadGameAtIndex(idx);
}

bool PlaybackController::isDailySyncDue(int64_t nowEpochSec, uint32_t uptimeSec, uint32_t syncIntervalSec) const {
    if (index_.count == 0 || index_.lastSyncEpochSec == 0) {
        return true;
    }
    if (nowEpochSec > 1700000000LL) {
        return (nowEpochSec - index_.lastSyncEpochSec) >= (int64_t)syncIntervalSec;
    }
    return uptimeSec >= syncIntervalSec;
}
