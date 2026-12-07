#ifdef ARDUINO

#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <esp_heap_caps.h>

#include "board_config.h"
#include "config.h"
#include "demo_game.h"
#include "game_types.h"
#include "lichess_parser.h"
#include "storage_manager.h"
#include "playback_controller.h"
#include "display_driver.h"
#include "chess_ui.h"
#include "wifi_portal.h"
#include "lichess_client.h"

static DisplayDriver       g_display;
static LittleFSStore       g_fs;
static StorageManager      g_storage(g_fs);
static PlaybackController* g_playback = nullptr;
static ChessUI*            g_ui       = nullptr;
static WifiPortal          g_portal;
static LichessClient       g_client;
static WifiCredentials     g_creds;
static StorageStats        g_stats;

static bool     g_inSetupPortal    = false;
static bool     g_hasCachedGames   = false;
static uint32_t g_lastTickMs       = 0;
static uint32_t g_lastSyncCheckMs  = 0;
static uint64_t g_lastSyncUptimeMs = 0;

static void onSyncProgress(const char* title, const char* detail, int pct) {
    if (g_ui) {
        g_ui->drawSyncProgress(g_display, title, detail, pct);
    }
}

static void loadDemoFallback() {
    StoredGame* demo = nullptr;
#ifdef BOARD_HAS_PSRAM
    demo = (StoredGame*)heap_caps_malloc(sizeof(StoredGame), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
    if (!demo) demo = (StoredGame*)malloc(sizeof(StoredGame));
    if (!demo) return;

    if (parseGameNdjsonLine(DEMO_GAME_NDJSON, *demo)) {
        g_playback->loadStandaloneGame(*demo);
        Serial.printf("[Boot] Loaded embedded demo game %s (%u plies)\n",
                      demo->meta.id, (unsigned)demo->meta.plyCount);
    }
    free(demo);
}

static void performSync() {
    if (!g_creds.isConfigured()) return;

    g_display.setDimmed(false);
    SyncResult res = g_client.syncDailyGames(g_storage, g_creds, onSyncProgress);
    delay(800);

    g_stats = g_storage.getStats();
    g_lastSyncUptimeMs = millis();

    if (res.success && g_playback->initFromStorage(&g_storage)) {
        g_hasCachedGames = true;
    } else if (!g_playback->hasGame()) {
        loadDemoFallback();
    }

    g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
    g_lastTickMs = millis();
}

void setup() {
    Serial.begin(115200);
    delay(100);
    Serial.println("\n=== ESP32-4848S040 Classical Chess TV ===");

    // Guarantee Wi-Fi starts OFF until explicitly needed
    WiFi.mode(WIFI_OFF);

    // 1. Initialize display & 1 kHz PWM backlight FIRST
    if (!g_display.init()) {
        Serial.println("[Boot] Display init failed!");
        while (true) { delay(1000); }
    }

    // 2. Mount LittleFS and initialize game cache
    g_fs.begin();
    g_storage.init();
    g_stats = g_storage.getStats();

    g_playback = new PlaybackController();
    g_playback->setEndGameHoldMs(END_OF_GAME_HOLD_MS);
    g_ui = new ChessUI();

    if (g_playback->initFromStorage(&g_storage)) {
        g_hasCachedGames = true;
        Serial.printf("[Boot] Loaded %u cached games (%u KB)\n",
                      (unsigned)g_stats.gameCount, (unsigned)(g_stats.cacheBytes / 1024U));
    } else {
        g_hasCachedGames = false;
        loadDemoFallback();
    }

    // Draw board immediately on boot
    g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);

    // 3. Check Wi-Fi credentials & 24h daily sync schedule
    WifiPortal::loadCredentials(g_creds);
    time_t nowSec = time(nullptr);
    uint32_t upSec = millis() / 1000UL;

    if (g_creds.isConfigured()) {
        if (!g_hasCachedGames || g_playback->isDailySyncDue((int64_t)nowSec, upSec, SYNC_INTERVAL_SEC)) {
            performSync();
        }
    } else if (!g_hasCachedGames) {
        g_portal.startPortal();
        g_inSetupPortal = true;
        g_ui->drawSetupScreen(g_display, g_portal.apSsid(), g_portal.apIp(), g_hasCachedGames);
    }

    g_lastTickMs = millis();
    g_lastSyncCheckMs = g_lastTickMs;
}

void loop() {
    uint32_t nowMs = millis();
    uint32_t dtMs = nowMs - g_lastTickMs;
    g_lastTickMs = nowMs;

    if (g_inSetupPortal) {
        if (g_portal.pollPortal()) {
            delay(1000);
            g_portal.stopPortal();
            g_inSetupPortal = false;
            WifiPortal::loadCredentials(g_creds);
            performSync();
            return;
        }
        int16_t tx = 0, ty = 0;
        if (g_display.pollTap(tx, ty, nowMs)) {
            if (g_ui->hitTest(tx, ty, true) == UI_ACT_WATCH_DEMO) {
                g_portal.stopPortal();
                g_inSetupPortal = false;
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
            }
        }
        delay(LOOP_IDLE_DELAY_MS);
        return;
    }

    // Auto-dim backlight after inactivity to conserve battery
    if (!g_display.isDimmed() && (nowMs - g_display.lastTouchMs()) >= INACTIVITY_DIM_MS) {
        g_display.setDimmed(true);
    }

    // Handle capacitive touch actions
    int16_t tx = 0, ty = 0;
    if (g_display.pollTap(tx, ty, nowMs)) {
        UiAction act = g_ui->hitTest(tx, ty, false);
        switch (act) {
            case UI_ACT_PREV_GAME:
                g_playback->prevGame();
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
                break;
            case UI_ACT_PREV_MOVE:
                g_playback->prevMove();
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
                break;
            case UI_ACT_TOGGLE_PLAY:
                g_playback->togglePlay();
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
                break;
            case UI_ACT_NEXT_MOVE:
                g_playback->nextMove();
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
                break;
            case UI_ACT_NEXT_GAME:
                g_playback->nextGame();
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
                break;
            case UI_ACT_CYCLE_BRIGHTNESS:
                g_display.cycleBrightness();
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
                break;
            case UI_ACT_TOGGLE_ARROW:
                g_ui->toggleArrow();
                g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
                break;
            case UI_ACT_SYNC_NOW:
                WifiPortal::loadCredentials(g_creds);
                if (g_creds.isConfigured()) {
                    performSync();
                } else {
                    g_portal.startPortal();
                    g_inSetupPortal = true;
                    g_ui->drawSetupScreen(g_display, g_portal.apSsid(), g_portal.apIp(), g_hasCachedGames);
                }
                break;
            default:
                break;
        }
        g_lastTickMs = millis();
        delay(LOOP_IDLE_DELAY_MS);
        return;
    }

    // Real-time game playback tick
    uint8_t dirty = g_playback->tick(dtMs);
    if (dirty & (DIRTY_BOARD | DIRTY_ALL)) {
        g_ui->drawFullScreen(g_display, *g_playback, g_stats, false);
    } else if (dirty & DIRTY_CLOCK) {
        g_ui->drawLiveClocksUpdate(g_display, *g_playback);
    }

    // Check daily 24h refresh every 10s
    if ((nowMs - g_lastSyncCheckMs) >= 10000UL) {
        g_lastSyncCheckMs = nowMs;
        if (g_creds.isConfigured()) {
            time_t nowSec = time(nullptr);
            uint32_t elapsedSinceSyncSec = (uint32_t)((nowMs - g_lastSyncUptimeMs) / 1000ULL);
            if (g_playback->isDailySyncDue((int64_t)nowSec, elapsedSinceSyncSec, SYNC_INTERVAL_SEC)) {
                performSync();
            }
        }
    }

    delay(LOOP_IDLE_DELAY_MS);
}

#endif // ARDUINO
