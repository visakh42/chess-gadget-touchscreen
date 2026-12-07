#pragma once

#include "storage_manager.h"
#include "wifi_portal.h"
#include <stdint.h>

typedef void (*SyncProgressCb)(const char* title, const char* detail, int pct);

struct SyncResult {
    bool     success;
    uint16_t stagedCount;
    uint16_t savedCount;
    int64_t  syncEpochSec;
    char     message[64];
};

#ifdef ARDUINO
class LichessClient {
public:
    SyncResult syncDailyGames(StorageManager& storage,
                              const WifiCredentials& creds,
                              SyncProgressCb progressCb = nullptr);
};
#endif
