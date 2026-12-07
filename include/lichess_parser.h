#pragma once

#include "game_types.h"
#include <string>
#include <vector>

struct ActivePlayer {
    std::string id;
    uint16_t    classicalRating;
    int64_t     seenAtMs;
};

bool parseTopClassicalUsers(const char* json, std::vector<std::string>& outIds);
bool parseActiveUsers(const char* json, int64_t sinceMs, std::vector<ActivePlayer>& outPlayers);
bool parseGameNdjsonLine(const char* line, StoredGame& outGame);
