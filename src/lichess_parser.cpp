#include "lichess_parser.h"
#include "chess_engine.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <string.h>

#if defined(ARDUINO) && defined(BOARD_HAS_PSRAM)
#include <esp_heap_caps.h>
struct PsramJsonAllocator : ArduinoJson::Allocator {
    void* allocate(size_t size) override {
        void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return p ? p : malloc(size);
    }
    void deallocate(void* pointer) override {
        free(pointer);
    }
    void* reallocate(void* ptr, size_t new_size) override {
        void* p = heap_caps_realloc(ptr, new_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return p ? p : realloc(ptr, new_size);
    }
};
static PsramJsonAllocator g_jsonAllocator;
#define MAKE_JSON_DOC(name) JsonDocument name(&g_jsonAllocator)
#else
#define MAKE_JSON_DOC(name) JsonDocument name
#endif

static void copyStr(char* dst, size_t dstSize, const char* src) {
    if (dstSize == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

bool parseTopClassicalUsers(const char* json, std::vector<std::string>& outIds) {
    outIds.clear();
    if (!json || !json[0]) return false;

    JsonDocument filter;
    filter["users"][0]["id"] = true;

    MAKE_JSON_DOC(doc);
    DeserializationError err = deserializeJson(doc, json, DeserializationOption::Filter(filter));
    if (err) return false;

    JsonArray users = doc["users"].as<JsonArray>();
    if (users.isNull()) return false;

    for (JsonObject u : users) {
        const char* id = u["id"];
        if (id && id[0]) {
            outIds.emplace_back(id);
        }
    }
    return !outIds.empty();
}

bool parseActiveUsers(const char* json, int64_t sinceMs, std::vector<ActivePlayer>& outPlayers) {
    outPlayers.clear();
    if (!json || !json[0]) return false;

    JsonDocument filter;
    filter[0]["id"] = true;
    filter[0]["seenAt"] = true;
    filter[0]["perfs"]["classical"]["rating"] = true;

    MAKE_JSON_DOC(doc);
    DeserializationError err = deserializeJson(doc, json, DeserializationOption::Filter(filter));
    if (err) return false;

    JsonArray arr = doc.as<JsonArray>();
    if (arr.isNull()) return false;

    for (JsonObject u : arr) {
        const char* id = u["id"];
        int64_t seenAt = u["seenAt"] | (int64_t)0;
        uint16_t rating = u["perfs"]["classical"]["rating"] | (uint16_t)0;
        if (id && id[0] && seenAt >= sinceMs) {
            outPlayers.push_back(ActivePlayer{std::string(id), rating, seenAt});
        }
    }

    std::sort(outPlayers.begin(), outPlayers.end(), [](const ActivePlayer& a, const ActivePlayer& b) {
        return a.classicalRating > b.classicalRating;
    });

    return true;
}

static void parsePlayer(JsonObject src, PlayerInfo& dst) {
    memset(&dst, 0, sizeof(dst));
    dst.accuracy = 255;

    const char* name = src["user"]["name"];
    if (!name) name = src["name"];
    if (!name) name = "Anonymous";
    copyStr(dst.name, sizeof(dst.name), name);

    const char* title = src["user"]["title"];
    copyStr(dst.title, sizeof(dst.title), title ? title : "");

    dst.rating = src["rating"] | (uint16_t)0;
    dst.ratingDiff = src["ratingDiff"] | (int16_t)0;

    JsonObject ana = src["analysis"];
    if (!ana.isNull()) {
        dst.hasAnalysis = 1;
        dst.inaccuracy = ana["inaccuracy"] | (uint16_t)0;
        dst.mistake    = ana["mistake"]    | (uint16_t)0;
        dst.blunder    = ana["blunder"]    | (uint16_t)0;
        dst.acpl       = ana["acpl"]       | (uint16_t)0;
        if (!ana["accuracy"].isNull()) {
            int acc = ana["accuracy"] | 255;
            dst.accuracy = (acc >= 0 && acc <= 100) ? (uint8_t)acc : 255;
        }
    }
}

static void copyFirstVariationTokens(const char* var, char* dst, size_t dstSize) {
    if (dstSize == 0) return;
    dst[0] = '\0';
    if (!var || !var[0]) return;

    size_t outIdx = 0;
    int tokens = 0;
    const char* p = var;
    while (*p == ' ') p++;

    while (*p && outIdx < dstSize - 1) {
        if (*p == ' ') {
            tokens++;
            if (tokens >= 3) break;
            while (*p == ' ') p++;
            if (!*p) break;
            if (outIdx < dstSize - 1) dst[outIdx++] = ' ';
        } else {
            dst[outIdx++] = *p++;
        }
    }
    dst[outIdx] = '\0';
}

bool parseGameNdjsonLine(const char* line, StoredGame& outGame) {
    if (!line || !line[0]) return false;

    memset(&outGame, 0, sizeof(outGame));

    JsonDocument filter;
    filter["id"] = true;
    filter["createdAt"] = true;
    filter["status"] = true;
    filter["winner"] = true;
    filter["variant"] = true;
    filter["moves"] = true;
    filter["clocks"] = true;
    filter["clock"] = true;
    filter["opening"] = true;
    filter["players"] = true;
    filter["analysis"] = true;

    MAKE_JSON_DOC(doc);
    DeserializationError err = deserializeJson(doc, line, DeserializationOption::Filter(filter));
    if (err) return false;

    const char* id = doc["id"];
    if (!id || !id[0]) return false;

    const char* variant = doc["variant"] | "standard";
    if (strcmp(variant, "standard") != 0) return false;

    const char* movesStr = doc["moves"];
    if (!movesStr || !movesStr[0]) return false;

    copyStr(outGame.meta.id, sizeof(outGame.meta.id), id);
    outGame.meta.createdAtMs = doc["createdAt"] | (int64_t)0;

    const char* status = doc["status"] | "finished";
    copyStr(outGame.meta.status, sizeof(outGame.meta.status), status);

    const char* winner = doc["winner"];
    if (winner && strcmp(winner, "white") == 0) {
        outGame.meta.winner = WINNER_WHITE;
    } else if (winner && strcmp(winner, "black") == 0) {
        outGame.meta.winner = WINNER_BLACK;
    } else if (strcmp(status, "draw") == 0 || strcmp(status, "stalemate") == 0 ||
               strcmp(status, "insufficientMaterialClaim") == 0) {
        outGame.meta.winner = WINNER_DRAW;
    } else {
        outGame.meta.winner = WINNER_NONE;
    }

    parsePlayer(doc["players"]["white"], outGame.meta.white);
    parsePlayer(doc["players"]["black"], outGame.meta.black);
    outGame.meta.avgRating = (uint16_t)(((uint32_t)outGame.meta.white.rating + (uint32_t)outGame.meta.black.rating) / 2U);

    outGame.meta.clockInitialSec   = doc["clock"]["initial"]   | (uint16_t)0;
    outGame.meta.clockIncrementSec = doc["clock"]["increment"] | (uint16_t)0;

    copyStr(outGame.meta.openingEco, sizeof(outGame.meta.openingEco), doc["opening"]["eco"] | "");
    copyStr(outGame.meta.openingName, sizeof(outGame.meta.openingName), doc["opening"]["name"] | "");
    outGame.meta.openingPly = doc["opening"]["ply"] | (uint8_t)0;

    JsonArray clocksArr   = doc["clocks"].as<JsonArray>();
    JsonArray analysisArr = doc["analysis"].as<JsonArray>();
    outGame.meta.hasAnalysis = (!analysisArr.isNull() && analysisArr.size() > 0) ? 1 : 0;

    ChessEngine engine;
    uint16_t plyIdx = 0;

    // Parse space-separated SAN tokens
    const char* p = movesStr;
    while (*p && plyIdx < MAX_PLIES) {
        while (*p == ' ') p++;
        if (!*p) break;

        char token[16];
        size_t tlen = 0;
        while (*p && *p != ' ' && tlen < sizeof(token) - 1) {
            token[tlen++] = *p++;
        }
        token[tlen] = '\0';
        while (*p && *p != ' ') p++; // skip remainder if abnormally long

        PackedPly& ply = outGame.plies[plyIdx];
        if (!engine.parseAndApplySan(token, ply)) {
            return false;
        }

        // Clock & think time calculation
        if (!clocksArr.isNull() && plyIdx < clocksArr.size()) {
            int32_t curCs = clocksArr[plyIdx] | (int32_t)-1;
            ply.clockAfterCs = curCs;
            if (plyIdx < 2) {
                ply.thinkTimeMs = 1500;
            } else {
                int32_t prevCs = outGame.plies[plyIdx - 2].clockAfterCs;
                if (prevCs < 0) prevCs = (int32_t)outGame.meta.clockInitialSec * 100;
                int32_t spentCs = prevCs - curCs + (int32_t)outGame.meta.clockIncrementSec * 100;
                if (spentCs < 50) spentCs = 50;
                if (spentCs > 180000) spentCs = 180000;
                ply.thinkTimeMs = (uint32_t)spentCs * 10U;
            }
        } else {
            ply.clockAfterCs = -1;
            ply.thinkTimeMs  = 4000;
        }

        // Per-move analysis
        if (!analysisArr.isNull() && plyIdx < analysisArr.size()) {
            JsonObject a = analysisArr[plyIdx];
            if (!a["mate"].isNull()) {
                int m = a["mate"] | 0;
                if (m > 127) m = 127;
                if (m < -127) m = -127;
                ply.mateIn = (int8_t)m;
                ply.evalCp = (m > 0) ? 10000 : -10000;
            } else if (!a["eval"].isNull()) {
                int ev = a["eval"] | 0;
                if (ev > 30000) ev = 30000;
                if (ev < -30000) ev = -30000;
                ply.evalCp = (int16_t)ev;
                ply.mateIn = 0;
            }

            const char* jname = a["judgment"]["name"];
            if (jname) {
                if (strcmp(jname, "Inaccuracy") == 0)      ply.judgment = JUDGMENT_INACCURACY;
                else if (strcmp(jname, "Mistake") == 0)  ply.judgment = JUDGMENT_MISTAKE;
                else if (strcmp(jname, "Blunder") == 0)  ply.judgment = JUDGMENT_BLUNDER;
            }

            const char* bestUci = a["best"];
            if (bestUci && strlen(bestUci) >= 4) {
                ply.bestFromSq = ChessEngine::uciToSq(bestUci);
                ply.bestToSq   = ChessEngine::uciToSq(bestUci + 2);
            }

            const char* var = a["variation"];
            if (var) {
                copyFirstVariationTokens(var, ply.bestSan, sizeof(ply.bestSan));
            }
        }

        plyIdx++;
    }

    outGame.meta.plyCount = plyIdx;
    return plyIdx > 0;
}
