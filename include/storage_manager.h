#pragma once

#include "game_types.h"
#include <string>
#include <vector>

class IFileStore {
public:
    virtual ~IFileStore() {}
    virtual bool exists(const char* path) = 0;
    virtual bool mkdir(const char* path) = 0;
    virtual bool remove(const char* path) = 0;
    virtual bool rename(const char* fromPath, const char* toPath) = 0;
    virtual bool readAll(const char* path, uint8_t* buf, size_t maxLen, size_t& outLen) = 0;
    virtual bool writeAll(const char* path, const uint8_t* buf, size_t len) = 0;
    virtual bool listDir(const char* dirPath, std::vector<std::string>& outNames) = 0;
    virtual uint64_t totalBytes() const = 0;
    virtual uint64_t usedBytes() const = 0;
};

struct StorageStats {
    uint32_t gameCount;
    uint32_t cacheBytes;
    uint64_t fsUsedBytes;
    uint64_t fsTotalBytes;
};

class StorageManager {
public:
    explicit StorageManager(IFileStore& store);

    bool init();
    bool loadIndex(GameIndex& outIndex);
    bool saveIndex(const GameIndex& index);
    bool loadGameById(const char* id, StoredGame& outGame);

    // Staging workflow for daily update
    bool beginStaging();
    bool stageGame(const StoredGame& game);
    bool commitStaging(int64_t nowEpochSec, uint32_t maxGames, uint32_t maxCacheBytes);
    void abortStaging();

    // Remove games older than maxAgeSec based on createdAtMs
    uint16_t purgeExpired(int64_t nowEpochSec, int64_t maxAgeSec);

    StorageStats getStats();

    static uint32_t serializedSizeFor(const StoredGame& game);

private:
    IFileStore& store_;
    std::vector<GameIndexEntry> staged_;
    std::vector<uint8_t> ioBuf_;

    void clearDir(const char* dirPath);
    bool writeGameFile(const char* path, const StoredGame& game, uint32_t& outBytes);
    bool readGameFile(const char* path, StoredGame& outGame);
};

#ifndef ARDUINO
// POSIX directory-backed file store for native host unit tests
class PosixFileStore : public IFileStore {
public:
    explicit PosixFileStore(const std::string& rootDir, uint64_t fakeTotalBytes = 9 * 1024 * 1024);
    bool exists(const char* path) override;
    bool mkdir(const char* path) override;
    bool remove(const char* path) override;
    bool rename(const char* fromPath, const char* toPath) override;
    bool readAll(const char* path, uint8_t* buf, size_t maxLen, size_t& outLen) override;
    bool writeAll(const char* path, const uint8_t* buf, size_t len) override;
    bool listDir(const char* dirPath, std::vector<std::string>& outNames) override;
    uint64_t totalBytes() const override { return fakeTotal_; }
    uint64_t usedBytes() const override;

private:
    std::string root_;
    uint64_t fakeTotal_;
    std::string fullPath(const char* path) const;
};
#else
class LittleFSStore : public IFileStore {
public:
    bool begin();
    bool exists(const char* path) override;
    bool mkdir(const char* path) override;
    bool remove(const char* path) override;
    bool rename(const char* fromPath, const char* toPath) override;
    bool readAll(const char* path, uint8_t* buf, size_t maxLen, size_t& outLen) override;
    bool writeAll(const char* path, const uint8_t* buf, size_t len) override;
    bool listDir(const char* dirPath, std::vector<std::string>& outNames) override;
    uint64_t totalBytes() const override;
    uint64_t usedBytes() const override;

private:
    bool mounted_ = false;
};
#endif
