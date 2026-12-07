#pragma once

// Leave WIFI_SSID empty to use the on-device "ChessTV-Setup" SoftAP web portal
// (192.168.4.1), or fill in your credentials here before building.
#define WIFI_SSID           ""
#define WIFI_PASS           ""

// Optional Lichess Personal Access Token (leave empty for public API access)
#define LICHESS_TOKEN       ""

// Daily sync interval and rolling window
#define SYNC_INTERVAL_SEC   86400UL
#define GAME_LOOKBACK_SEC   86400UL
#define FALLBACK_LOOKBACK_SEC (36UL * 3600UL)

// Memory & storage budget (LittleFS cache)
#define MAX_GAMES_STORED    20
#define MAX_CACHE_BYTES     (512UL * 1024UL)
#define SYNC_CANDIDATE_LIMIT 30
#define TOP_PLAYERS_TO_FETCH 80
#define MAX_USERS_TO_SCAN    45

// Battery conservation & display brightness
#define DEFAULT_BRIGHTNESS_PCT 60
#define DIM_BRIGHTNESS_PCT     25
#define INACTIVITY_DIM_MS      (5UL * 60UL * 1000UL)
#define LOOP_IDLE_DELAY_MS     35

// Playback & network settings
#define END_OF_GAME_HOLD_MS    15000UL
#define NTP_SERVER_1           "pool.ntp.org"
#define NTP_SERVER_2           "time.nist.gov"
#define LICHESS_TLS_INSECURE   0
