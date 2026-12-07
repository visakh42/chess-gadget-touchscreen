#ifdef ARDUINO

#include "lichess_client.h"
#include "lichess_parser.h"
#include "lichess_certs.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <time.h>
#include <esp_heap_caps.h>
#include <set>
#include <stdio.h>

static void* psramAlloc(size_t sz) {
#ifdef BOARD_HAS_PSRAM
    void* p = heap_caps_malloc(sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
#endif
    return malloc(sz);
}

static void configureTls(WiFiClientSecure& client) {
#if LICHESS_TLS_INSECURE
    client.setInsecure();
#else
    client.setCACert(LICHESS_ROOT_CA_BUNDLE);
#endif
    client.setTimeout(15);
}

static void addAuthHeader(HTTPClient& http, const WifiCredentials& creds) {
    http.addHeader("User-Agent", "ESP32-S3-ChessTV/1.0");
    if (!creds.lichessToken.empty()) {
        std::string auth = "Bearer " + creds.lichessToken;
        http.addHeader("Authorization", auth.c_str());
    }
}

static bool httpGetString(WiFiClientSecure& tls, const char* url, const char* accept,
                          const WifiCredentials& creds, std::string& outBody, int& outCode) {
    outBody.clear();
    outCode = -1;
    HTTPClient http;
    http.useHTTP10(true);
    http.setTimeout(15000);
    if (!http.begin(tls, url)) return false;
    http.addHeader("Accept", accept);
    addAuthHeader(http, creds);
    outCode = http.GET();
    if (outCode == 200) {
        String payload = http.getString();
        outBody.assign(payload.c_str(), payload.length());
    }
    http.end();
    return outCode == 200;
}

static bool httpPostString(WiFiClientSecure& tls, const char* url, const std::string& body,
                           const WifiCredentials& creds, std::string& outBody, int& outCode) {
    outBody.clear();
    outCode = -1;
    HTTPClient http;
    http.useHTTP10(true);
    http.setTimeout(15000);
    if (!http.begin(tls, url)) return false;
    http.addHeader("Accept", "application/json");
    http.addHeader("Content-Type", "text/plain");
    addAuthHeader(http, creds);
    outCode = http.POST((uint8_t*)body.data(), body.size());
    if (outCode == 200) {
        String payload = http.getString();
        outBody.assign(payload.c_str(), payload.length());
    }
    http.end();
    return outCode == 200;
}

// Stream NDJSON lines directly from WiFiClientSecure into a PSRAM line buffer
static int fetchUserGamesStream(WiFiClientSecure& tls,
                                const char* url,
                                const WifiCredentials& creds,
                                StorageManager& storage,
                                std::set<std::string>& seenIds,
                                char* lineBuf,
                                size_t lineBufCap,
                                StoredGame* scratchGame,
                                int& outHttpCode,
                                uint16_t maxCandidates) {
    outHttpCode = -1;
    HTTPClient http;
    http.useHTTP10(true);
    http.setTimeout(20000);
    if (!http.begin(tls, url)) return 0;
    http.addHeader("Accept", "application/x-ndjson");
    addAuthHeader(http, creds);

    outHttpCode = http.GET();
    if (outHttpCode != 200) {
        http.end();
        return 0;
    }

    WiFiClient* stream = http.getStreamPtr();
    int added = 0;
    size_t pos = 0;
    uint32_t lastByteMs = millis();

    while (http.connected() || stream->available()) {
        if ((int)seenIds.size() >= (int)maxCandidates) break;

        if (stream->available()) {
            int ch = stream->read();
            if (ch < 0) continue;
            lastByteMs = millis();
            if (ch == '\r') continue;
            if (ch == '\n') {
                lineBuf[pos] = '\0';
                if (pos > 0 && lineBuf[0] == '{') {
                    if (parseGameNdjsonLine(lineBuf, *scratchGame)) {
                        std::string gid(scratchGame->meta.id);
                        if (scratchGame->meta.plyCount >= 16 && seenIds.find(gid) == seenIds.end()) {
                            if (storage.stageGame(*scratchGame)) {
                                seenIds.insert(gid);
                                added++;
                            }
                        }
                    }
                }
                pos = 0;
            } else if (pos < lineBufCap - 1) {
                lineBuf[pos++] = (char)ch;
            }
        } else {
            if ((millis() - lastByteMs) > 6000) break;
            delay(5);
        }
    }

    // Flush trailing line if stream ended without final newline
    if (pos > 0 && lineBuf[0] == '{' && (int)seenIds.size() < (int)maxCandidates) {
        lineBuf[pos] = '\0';
        if (parseGameNdjsonLine(lineBuf, *scratchGame)) {
            std::string gid(scratchGame->meta.id);
            if (scratchGame->meta.plyCount >= 16 && seenIds.find(gid) == seenIds.end()) {
                if (storage.stageGame(*scratchGame)) {
                    seenIds.insert(gid);
                    added++;
                }
            }
        }
    }

    http.end();
    return added;
}

SyncResult LichessClient::syncDailyGames(StorageManager& storage,
                                         const WifiCredentials& creds,
                                         SyncProgressCb progressCb) {
    SyncResult res;
    memset(&res, 0, sizeof(res));

    auto report = [&](const char* title, const char* detail, int pct) {
        if (progressCb) progressCb(title, detail, pct);
    };

    if (!creds.isConfigured()) {
        snprintf(res.message, sizeof(res.message), "Wi-Fi not configured");
        return res;
    }

    report("Connecting Wi-Fi...", creds.ssid.c_str(), 5);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(creds.ssid.c_str(), creds.password.c_str());

    uint32_t startWait = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startWait) < 20000UL) {
        delay(250);
    }

    if (WiFi.status() != WL_CONNECTED) {
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        snprintf(res.message, sizeof(res.message), "Wi-Fi connection failed");
        return res;
    }

    // Sync UTC time via NTP (required for TLS & 24h window calculation)
    report("Syncing NTP Time...", "pool.ntp.org", 12);
    configTime(0, 0, NTP_SERVER_1, NTP_SERVER_2);
    time_t nowSec = time(nullptr);
    uint32_t ntpWait = millis();
    while (nowSec < 1700000000L && (millis() - ntpWait) < 10000UL) {
        delay(250);
        nowSec = time(nullptr);
    }

    if (nowSec < 1700000000L) {
        Serial.println("[Sync] Warning: NTP did not sync in 10s");
    }
    res.syncEpochSec = (int64_t)nowSec;

    WiFiClientSecure tls;
    configureTls(tls);

    // Step 1: Top classical players
    report("Fetching Top Players", "lichess.org/api/player/top", 20);
    std::string topBody;
    int httpCode = -1;
    char topUrl[96];
    snprintf(topUrl, sizeof(topUrl), "https://lichess.org/api/player/top/%u/classical", (unsigned)TOP_PLAYERS_TO_FETCH);
    if (!httpGetString(tls, topUrl, "application/json", creds, topBody, httpCode)) {
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        snprintf(res.message, sizeof(res.message), "Top players HTTP %d", httpCode);
        return res;
    }

    std::vector<std::string> topIds;
    if (!parseTopClassicalUsers(topBody.c_str(), topIds)) {
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        snprintf(res.message, sizeof(res.message), "Failed to parse top users");
        return res;
    }
    topBody.clear();

    // Step 2: Batch check seenAt in last 24h
    report("Checking Active GM/IMs", "Filtering last 24h", 30);
    std::string idList;
    for (size_t i = 0; i < topIds.size(); i++) {
        if (i > 0) idList.push_back(',');
        idList += topIds[i];
    }

    std::string usersBody;
    if (!httpPostString(tls, "https://lichess.org/api/users", idList, creds, usersBody, httpCode)) {
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        snprintf(res.message, sizeof(res.message), "Users batch HTTP %d", httpCode);
        return res;
    }

    int64_t sinceMs = ((int64_t)nowSec - (int64_t)GAME_LOOKBACK_SEC) * 1000LL;
    if (nowSec < 1700000000L) sinceMs = 0;

    std::vector<ActivePlayer> activePlayers;
    parseActiveUsers(usersBody.c_str(), sinceMs, activePlayers);
    usersBody.clear();

    if (activePlayers.empty()) {
        for (const auto& id : topIds) {
            activePlayers.push_back(ActivePlayer{id, 2400, 0});
        }
    }

    // Allocate reusable PSRAM buffers for streaming NDJSON
    static constexpr size_t LINE_BUF_CAP = 32768;
    char* lineBuf = (char*)psramAlloc(LINE_BUF_CAP);
    StoredGame* scratchGame = (StoredGame*)psramAlloc(sizeof(StoredGame));
    if (!lineBuf || !scratchGame) {
        if (lineBuf) free(lineBuf);
        if (scratchGame) free(scratchGame);
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        snprintf(res.message, sizeof(res.message), "PSRAM alloc failed");
        return res;
    }

    storage.beginStaging();
    std::set<std::string> seenIds;
    uint32_t politeDelayMs = creds.lichessToken.empty() ? 1100UL : 250UL;

    size_t scanLimit = activePlayers.size();
    if (scanLimit > MAX_USERS_TO_SCAN) scanLimit = MAX_USERS_TO_SCAN;

    // Step 3: Fetch analysed classical games from active top players
    bool hit429Stop = false;
    for (size_t i = 0; i < scanLimit && seenIds.size() < SYNC_CANDIDATE_LIMIT; i++) {
        char detail[64];
        snprintf(detail, sizeof(detail), "Player %u/%u (got %u games)",
                 (unsigned)(i + 1), (unsigned)scanLimit, (unsigned)seenIds.size());
        int pct = 35 + (int)((i * 45) / scanLimit);
        report("Downloading Games...", detail, pct);

        char gUrl[256];
        snprintf(gUrl, sizeof(gUrl),
                 "https://lichess.org/api/games/user/%s?since=%lld&perfType=classical&rated=true"
                 "&analysed=true&evals=true&clocks=true&opening=true&accuracy=true&finished=true&max=4",
                 activePlayers[i].id.c_str(), (long long)sinceMs);

        int code = 0;
        fetchUserGamesStream(tls, gUrl, creds, storage, seenIds, lineBuf, LINE_BUF_CAP,
                             scratchGame, code, SYNC_CANDIDATE_LIMIT);

        if (code == 429) {
            report("Rate Limited (429)", "Waiting 15s...", pct);
            delay(15000);
            fetchUserGamesStream(tls, gUrl, creds, storage, seenIds, lineBuf, LINE_BUF_CAP,
                                 scratchGame, code, SYNC_CANDIDATE_LIMIT);
            if (code == 429) {
                hit429Stop = true;
                break;
            }
        }
        delay(politeDelayMs);
    }

    // Fallback pass if < 5 analysed games were found in 24h
    if (!hit429Stop && seenIds.size() < 5 && nowSec >= 1700000000L) {
        int64_t fbSinceMs = ((int64_t)nowSec - (int64_t)FALLBACK_LOOKBACK_SEC) * 1000LL;
        size_t fbLimit = activePlayers.size() < 15 ? activePlayers.size() : 15;
        for (size_t i = 0; i < fbLimit && seenIds.size() < 10; i++) {
            char detail[64];
            snprintf(detail, sizeof(detail), "Fallback %u/%u (got %u)",
                     (unsigned)(i + 1), (unsigned)fbLimit, (unsigned)seenIds.size());
            report("Expanding Search...", detail, 82);

            char gUrl[256];
            snprintf(gUrl, sizeof(gUrl),
                     "https://lichess.org/api/games/user/%s?since=%lld&perfType=classical&rated=true"
                     "&evals=true&clocks=true&opening=true&accuracy=true&finished=true&max=3",
                     activePlayers[i].id.c_str(), (long long)fbSinceMs);

            int code = 0;
            fetchUserGamesStream(tls, gUrl, creds, storage, seenIds, lineBuf, LINE_BUF_CAP,
                                 scratchGame, code, 10);
            if (code == 429) break;
            delay(politeDelayMs);
        }
    }

    free(lineBuf);
    free(scratchGame);

    res.stagedCount = (uint16_t)seenIds.size();

    if (res.stagedCount > 0) {
        report("Saving & Cleaning...", "Purging old games", 92);
        if (storage.commitStaging((int64_t)nowSec, MAX_GAMES_STORED, MAX_CACHE_BYTES)) {
            StorageStats st = storage.getStats();
            res.savedCount = (uint16_t)st.gameCount;
            res.success = true;
            snprintf(res.message, sizeof(res.message), "Saved %u games (%u KB)",
                     (unsigned)st.gameCount, (unsigned)(st.cacheBytes / 1024U));
        } else {
            storage.abortStaging();
            snprintf(res.message, sizeof(res.message), "Commit staging failed");
        }
    } else {
        storage.abortStaging();
        snprintf(res.message, sizeof(res.message), "No new games found");
    }

    // Battery conservation: always disable Wi-Fi radio immediately after sync
    report("Wi-Fi OFF (Low Power)", res.message, 100);
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);

    return res;
}

#endif // ARDUINO
