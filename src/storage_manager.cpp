#include "storage_manager.h"
#include <algorithm>
#include <stdio.h>
#include <string.h>

#ifndef ARDUINO
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <LittleFS.h>
#endif

static constexpr uint32_t GAME_FILE_MAGIC   = 0x47414D45; // "GAME"
static constexpr uint16_t GAME_FILE_VERSION = 1;

struct GameFileHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t plyCount;
};

StorageManager::StorageManager(IFileStore& store) : store_(store) {}

uint32_t StorageManager::serializedSizeFor(const StoredGame& game) {
    uint16_t plies = game.meta.plyCount;
    if (plies > MAX_PLIES) plies = MAX_PLIES;
    return (uint32_t)(sizeof(GameFileHeader) + sizeof(GameMeta) + plies * sizeof(PackedPly));
}

bool StorageManager::init() {
    store_.mkdir("/games");
    store_.mkdir("/staging");
    return true;
}

void StorageManager::clearDir(const char* dirPath) {
    std::vector<std::string> names;
    if (!store_.listDir(dirPath, names)) return;
    for (const auto& name : names) {
        if (name == "." || name == "..") continue;
        std::string full = std::string(dirPath) + "/" + name;
        store_.remove(full.c_str());
    }
}

bool StorageManager::loadIndex(GameIndex& outIndex) {
    memset(&outIndex, 0, sizeof(outIndex));
    size_t len = 0;
    if (!store_.readAll("/games/index.bin", (uint8_t*)&outIndex, sizeof(GameIndex), len)) {
        return false;
    }
    if (len < sizeof(GameIndex) || outIndex.magic != INDEX_MAGIC || outIndex.version != INDEX_VERSION) {
        memset(&outIndex, 0, sizeof(outIndex));
        return false;
    }
    if (outIndex.count > INDEX_MAX_GAMES) {
        outIndex.count = INDEX_MAX_GAMES;
    }
    return true;
}

bool StorageManager::saveIndex(const GameIndex& index) {
    GameIndex copy = index;
    copy.magic   = INDEX_MAGIC;
    copy.version = INDEX_VERSION;
    if (copy.count > INDEX_MAX_GAMES) copy.count = INDEX_MAX_GAMES;
    return store_.writeAll("/games/index.bin", (const uint8_t*)&copy, sizeof(GameIndex));
}

bool StorageManager::writeGameFile(const char* path, const StoredGame& game, uint32_t& outBytes) {
    uint16_t plies = game.meta.plyCount;
    if (plies > MAX_PLIES) plies = MAX_PLIES;
    size_t total = sizeof(GameFileHeader) + sizeof(GameMeta) + (size_t)plies * sizeof(PackedPly);
    ioBuf_.resize(total);

    GameFileHeader hdr;
    hdr.magic    = GAME_FILE_MAGIC;
    hdr.version  = GAME_FILE_VERSION;
    hdr.plyCount = plies;

    size_t off = 0;
    memcpy(ioBuf_.data() + off, &hdr, sizeof(GameFileHeader));
    off += sizeof(GameFileHeader);
    memcpy(ioBuf_.data() + off, &game.meta, sizeof(GameMeta));
    off += sizeof(GameMeta);
    if (plies > 0) {
        memcpy(ioBuf_.data() + off, game.plies, (size_t)plies * sizeof(PackedPly));
    }

    outBytes = (uint32_t)total;
    return store_.writeAll(path, ioBuf_.data(), total);
}

bool StorageManager::readGameFile(const char* path, StoredGame& outGame) {
    memset(&outGame, 0, sizeof(outGame));
    size_t maxNeed = sizeof(GameFileHeader) + sizeof(StoredGame);
    ioBuf_.resize(maxNeed);

    size_t got = 0;
    if (!store_.readAll(path, ioBuf_.data(), maxNeed, got)) {
        return false;
    }
    if (got < sizeof(GameFileHeader) + sizeof(GameMeta)) return false;

    GameFileHeader hdr;
    memcpy(&hdr, ioBuf_.data(), sizeof(GameFileHeader));
    if (hdr.magic != GAME_FILE_MAGIC || hdr.version != GAME_FILE_VERSION) return false;
    if (hdr.plyCount > MAX_PLIES) return false;

    size_t expected = sizeof(GameFileHeader) + sizeof(GameMeta) + (size_t)hdr.plyCount * sizeof(PackedPly);
    if (got < expected) return false;

    memcpy(&outGame.meta, ioBuf_.data() + sizeof(GameFileHeader), sizeof(GameMeta));
    outGame.meta.plyCount = hdr.plyCount;
    if (hdr.plyCount > 0) {
        memcpy(outGame.plies, ioBuf_.data() + sizeof(GameFileHeader) + sizeof(GameMeta),
               (size_t)hdr.plyCount * sizeof(PackedPly));
    }
    return true;
}

bool StorageManager::loadGameById(const char* id, StoredGame& outGame) {
    if (!id || !id[0]) return false;
    char path[64];
    snprintf(path, sizeof(path), "/games/%s.bin", id);
    return readGameFile(path, outGame);
}

bool StorageManager::beginStaging() {
    staged_.clear();
    store_.mkdir("/staging");
    clearDir("/staging");
    return true;
}

bool StorageManager::stageGame(const StoredGame& game) {
    if (!game.meta.id[0] || game.meta.plyCount == 0) return false;

    for (const auto& e : staged_) {
        if (strncmp(e.id, game.meta.id, sizeof(e.id)) == 0) {
            return true; // already staged
        }
    }

    // Leave generous headroom in filesystem
    uint64_t fsTotal = store_.totalBytes();
    uint64_t fsUsed  = store_.usedBytes();
    uint32_t need    = serializedSizeFor(game);
    if (fsTotal > 0 && (fsUsed + need) > (fsTotal * 85ULL) / 100ULL) {
        return false;
    }

    char path[64];
    snprintf(path, sizeof(path), "/staging/%s.bin", game.meta.id);
    uint32_t bytesWritten = 0;
    if (!writeGameFile(path, game, bytesWritten)) {
        return false;
    }

    GameIndexEntry entry;
    memset(&entry, 0, sizeof(entry));
    strncpy(entry.id, game.meta.id, sizeof(entry.id) - 1);
    entry.createdAtMs = game.meta.createdAtMs;
    entry.avgRating   = game.meta.avgRating;
    entry.plyCount    = game.meta.plyCount;
    entry.hasAnalysis = game.meta.hasAnalysis;
    entry.fileBytes   = bytesWritten;
    strncpy(entry.whiteName, game.meta.white.name, sizeof(entry.whiteName) - 1);
    strncpy(entry.blackName, game.meta.black.name, sizeof(entry.blackName) - 1);
    entry.whiteRating = game.meta.white.rating;
    entry.blackRating = game.meta.black.rating;

    staged_.push_back(entry);
    return true;
}

bool StorageManager::commitStaging(int64_t nowEpochSec, uint32_t maxGames, uint32_t maxCacheBytes) {
    if (staged_.empty()) {
        clearDir("/staging");
        return false;
    }

    // Rank candidates: analysed games first, then highest avg rating, then newest
    std::sort(staged_.begin(), staged_.end(), [](const GameIndexEntry& a, const GameIndexEntry& b) {
        if (a.hasAnalysis != b.hasAnalysis) return a.hasAnalysis > b.hasAnalysis;
        if (a.avgRating != b.avgRating)     return a.avgRating > b.avgRating;
        return a.createdAtMs > b.createdAtMs;
    });

    uint64_t fsTotal = store_.totalBytes();
    uint64_t fsCap   = (fsTotal > 0) ? (fsTotal * 70ULL) / 100ULL : (uint64_t)maxCacheBytes;
    uint32_t budget  = (maxCacheBytes < fsCap) ? maxCacheBytes : (uint32_t)fsCap;

    std::vector<GameIndexEntry> winners;
    uint32_t usedCache = 0;
    for (const auto& c : staged_) {
        if (winners.size() >= maxGames || winners.size() >= INDEX_MAX_GAMES) break;
        if (usedCache + c.fileBytes > budget) continue;
        winners.push_back(c);
        usedCache += c.fileBytes;
    }

    if (winners.empty()) {
        clearDir("/staging");
        staged_.clear();
        return false;
    }

    // Delete all previous/old games before moving winners in
    store_.mkdir("/games");
    clearDir("/games");

    GameIndex newIndex;
    memset(&newIndex, 0, sizeof(newIndex));
    newIndex.magic            = INDEX_MAGIC;
    newIndex.version          = INDEX_VERSION;
    newIndex.lastSyncEpochSec = nowEpochSec;

    uint16_t movedCount = 0;
    for (const auto& w : winners) {
        char srcPath[64];
        char dstPath[64];
        snprintf(srcPath, sizeof(srcPath), "/staging/%s.bin", w.id);
        snprintf(dstPath, sizeof(dstPath), "/games/%s.bin", w.id);
        if (store_.rename(srcPath, dstPath)) {
            newIndex.entries[movedCount++] = w;
        }
    }
    newIndex.count = movedCount;

    clearDir("/staging");
    staged_.clear();

    if (movedCount == 0) return false;
    return saveIndex(newIndex);
}

void StorageManager::abortStaging() {
    clearDir("/staging");
    staged_.clear();
}

uint16_t StorageManager::purgeExpired(int64_t nowEpochSec, int64_t maxAgeSec) {
    GameIndex idx;
    if (!loadIndex(idx) || idx.count == 0) return 0;

    GameIndex kept;
    memset(&kept, 0, sizeof(kept));
    kept.magic            = INDEX_MAGIC;
    kept.version          = INDEX_VERSION;
    kept.lastSyncEpochSec = idx.lastSyncEpochSec;

    uint16_t removed = 0;
    for (uint16_t i = 0; i < idx.count; i++) {
        const auto& e = idx.entries[i];
        int64_t gameSec = e.createdAtMs / 1000LL;
        bool expired = (e.createdAtMs > 0 && nowEpochSec > gameSec && (nowEpochSec - gameSec) > maxAgeSec);
        if (expired) {
            char path[64];
            snprintf(path, sizeof(path), "/games/%s.bin", e.id);
            store_.remove(path);
            removed++;
        } else {
            kept.entries[kept.count++] = e;
        }
    }

    if (removed > 0) {
        saveIndex(kept);
    }
    return removed;
}

StorageStats StorageManager::getStats() {
    StorageStats stats;
    memset(&stats, 0, sizeof(stats));
    GameIndex idx;
    if (loadIndex(idx)) {
        stats.gameCount = idx.count;
        for (uint16_t i = 0; i < idx.count; i++) {
            stats.cacheBytes += idx.entries[i].fileBytes;
        }
    }
    stats.fsUsedBytes  = store_.usedBytes();
    stats.fsTotalBytes = store_.totalBytes();
    return stats;
}

#ifndef ARDUINO
PosixFileStore::PosixFileStore(const std::string& rootDir, uint64_t fakeTotalBytes)
    : root_(rootDir), fakeTotal_(fakeTotalBytes) {
    ::mkdir(root_.c_str(), 0755);
}

std::string PosixFileStore::fullPath(const char* path) const {
    if (!path) return root_;
    if (path[0] == '/') return root_ + path;
    return root_ + "/" + path;
}

bool PosixFileStore::exists(const char* path) {
    struct stat st;
    return ::stat(fullPath(path).c_str(), &st) == 0;
}

bool PosixFileStore::mkdir(const char* path) {
    std::string p = fullPath(path);
    struct stat st;
    if (::stat(p.c_str(), &st) == 0) return true;
    return ::mkdir(p.c_str(), 0755) == 0;
}

bool PosixFileStore::remove(const char* path) {
    return ::unlink(fullPath(path).c_str()) == 0;
}

bool PosixFileStore::rename(const char* fromPath, const char* toPath) {
    return ::rename(fullPath(fromPath).c_str(), fullPath(toPath).c_str()) == 0;
}

bool PosixFileStore::readAll(const char* path, uint8_t* buf, size_t maxLen, size_t& outLen) {
    outLen = 0;
    FILE* f = ::fopen(fullPath(path).c_str(), "rb");
    if (!f) return false;
    outLen = ::fread(buf, 1, maxLen, f);
    ::fclose(f);
    return true;
}

bool PosixFileStore::writeAll(const char* path, const uint8_t* buf, size_t len) {
    FILE* f = ::fopen(fullPath(path).c_str(), "wb");
    if (!f) return false;
    size_t written = ::fwrite(buf, 1, len, f);
    ::fclose(f);
    return written == len;
}

bool PosixFileStore::listDir(const char* dirPath, std::vector<std::string>& outNames) {
    outNames.clear();
    DIR* d = ::opendir(fullPath(dirPath).c_str());
    if (!d) return false;
    struct dirent* ent;
    while ((ent = ::readdir(d)) != nullptr) {
        outNames.emplace_back(ent->d_name);
    }
    ::closedir(d);
    return true;
}

static uint64_t dirSizeBytes(const std::string& p) {
    uint64_t total = 0;
    DIR* d = ::opendir(p.c_str());
    if (!d) return 0;
    struct dirent* ent;
    while ((ent = ::readdir(d)) != nullptr) {
        std::string n = ent->d_name;
        if (n == "." || n == "..") continue;
        std::string sub = p + "/" + n;
        struct stat st;
        if (::stat(sub.c_str(), &st) == 0) {
            if (S_ISDIR(st.st_mode)) total += dirSizeBytes(sub);
            else total += (uint64_t)st.st_size;
        }
    }
    ::closedir(d);
    return total;
}

uint64_t PosixFileStore::usedBytes() const {
    return dirSizeBytes(root_);
}
#else
bool LittleFSStore::begin() {
    if (mounted_) return true;
    mounted_ = LittleFS.begin(true);
    return mounted_;
}

bool LittleFSStore::exists(const char* path) {
    if (!mounted_ && !begin()) return false;
    return LittleFS.exists(path);
}

bool LittleFSStore::mkdir(const char* path) {
    if (!mounted_ && !begin()) return false;
    if (LittleFS.exists(path)) return true;
    return LittleFS.mkdir(path);
}

bool LittleFSStore::remove(const char* path) {
    if (!mounted_ && !begin()) return false;
    if (!LittleFS.exists(path)) return false;
    return LittleFS.remove(path);
}

bool LittleFSStore::rename(const char* fromPath, const char* toPath) {
    if (!mounted_ && !begin()) return false;
    if (LittleFS.exists(toPath)) LittleFS.remove(toPath);
    return LittleFS.rename(fromPath, toPath);
}

bool LittleFSStore::readAll(const char* path, uint8_t* buf, size_t maxLen, size_t& outLen) {
    outLen = 0;
    if (!mounted_ && !begin()) return false;
    File f = LittleFS.open(path, "r");
    if (!f || f.isDirectory()) {
        if (f) f.close();
        return false;
    }
    size_t sz = f.size();
    if (sz > maxLen) sz = maxLen;
    outLen = f.read(buf, sz);
    f.close();
    return outLen == sz;
}

bool LittleFSStore::writeAll(const char* path, const uint8_t* buf, size_t len) {
    if (!mounted_ && !begin()) return false;
    File f = LittleFS.open(path, "w");
    if (!f) return false;
    size_t written = f.write(buf, len);
    f.close();
    return written == len;
}

bool LittleFSStore::listDir(const char* dirPath, std::vector<std::string>& outNames) {
    outNames.clear();
    if (!mounted_ && !begin()) return false;
    File dir = LittleFS.open(dirPath);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        return false;
    }
    File entry = dir.openNextFile();
    while (entry) {
        const char* nm = entry.name();
        if (nm && nm[0]) {
            const char* slash = strrchr(nm, '/');
            const char* base = slash ? (slash + 1) : nm;
            if (base[0]) outNames.emplace_back(base);
        }
        entry.close();
        entry = dir.openNextFile();
    }
    dir.close();
    return true;
}

uint64_t LittleFSStore::totalBytes() const {
    return mounted_ ? (uint64_t)LittleFS.totalBytes() : 0ULL;
}

uint64_t LittleFSStore::usedBytes() const {
    return mounted_ ? (uint64_t)LittleFS.usedBytes() : 0ULL;
}
#endif
