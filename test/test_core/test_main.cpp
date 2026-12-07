#ifdef NATIVE_TEST

#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <string>

#include "game_types.h"
#include "chess_engine.h"
#include "lichess_parser.h"
#include "storage_manager.h"
#include "playback_controller.h"

void setUp(void) {}
void tearDown(void) {}

void test_eval_win_pct(void) {
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 50.0f, evalToWhiteWinPct(0, 0));
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 63.6f, evalToWhiteWinPct(150, 0));
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 24.9f, evalToWhiteWinPct(-300, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, evalToWhiteWinPct(10000, 3));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, evalToWhiteWinPct(-10000, -2));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, evalToWhiteWinPct(EVAL_NONE, 0));
}

void test_san_castling_ep_promo_and_pin(void) {
    ChessEngine eng;
    PackedPly ply;

    // Classic sequence with castling + en passant
    const char* seq1[] = {"e4", "c5", "Nf3", "Nc6", "Bb5", "e6", "O-O", "a6", "Ba4", "b5", "Bb3", "c4", "d4", "cxd3"};
    for (size_t i = 0; i < sizeof(seq1) / sizeof(seq1[0]); i++) {
        TEST_ASSERT_TRUE_MESSAGE(eng.parseAndApplySan(seq1[i], ply), seq1[i]);
    }
    // cxd3 must be en passant removing White pawn on d4 (sq 27) and landing on d3 (sq 19)
    TEST_ASSERT_TRUE((ply.flags & FLAG_EP) != 0);
    TEST_ASSERT_EQUAL_UINT8(ChessEngine::uciToSq("d3"), ply.toSq);
    TEST_ASSERT_EQUAL_UINT8(PIECE_EMPTY, eng.state.squares[ChessEngine::uciToSq("d4")]);

    // Test pin disambiguation: White Ke1, Nf3, Bd2; Black Qa5 pins something? Let's test pinned knight on c3:
    // Setup custom board: White Ke1, Nc3, Nf3; Black Bb4 (pins Nc3 to Ke1), Qd8, Ke8. White to move "Nd5" -> MUST pick Nf3->d4? Wait Nd5: Nc3->d5 is illegal (pinned), Nf3->e5 or Ng1->e2.
    // Let's make both knights able to reach d4: White Ke1, Nc2? No: White Ke1, Nb3 (b3->d4), Nf3 (f3->d4). Black Qa4? No, Black Ba5 pins Nb3? No, a5-e1 diagonal is a5-b4-c3-d2-e1!
    // Put White Nc3 (pinned by Black Ba5 to Ke1) and White Nf3. Both Nc3 and Nf3 can reach d5? No, Nc3->d5 and Nf3->d5? f3-d5 is (-2,+2), not knight!
    // Knights reaching e4: Nc3 (+2,+1) and Nf2 (-1,+2)! Put White Ke1, Nc3, Nf2; Black Ba5 (pins Nc3 on a5-b4-c3-d2-e1 diagonal), Black Ke8.
    eng.reset();
    memset(eng.state.squares, PIECE_EMPTY, 64);
    eng.state.squares[ChessEngine::uciToSq("e1")] = PIECE_WK;
    eng.state.squares[ChessEngine::uciToSq("c3")] = PIECE_WN;
    eng.state.squares[ChessEngine::uciToSq("f2")] = PIECE_WN;
    eng.state.squares[ChessEngine::uciToSq("a5")] = PIECE_BB; // pins Nc3 to Ke1!
    eng.state.squares[ChessEngine::uciToSq("e8")] = PIECE_BK;
    eng.state.whiteToMove = true;
    TEST_ASSERT_TRUE(eng.parseAndApplySan("Ne4", ply));
    TEST_ASSERT_EQUAL_UINT8(ChessEngine::uciToSq("f2"), ply.fromSq);
    TEST_ASSERT_EQUAL_UINT8(ChessEngine::uciToSq("e4"), ply.toSq);

    // Promotion test
    eng.reset();
    memset(eng.state.squares, PIECE_EMPTY, 64);
    eng.state.squares[ChessEngine::uciToSq("e1")] = PIECE_WK;
    eng.state.squares[ChessEngine::uciToSq("a7")] = PIECE_WP;
    eng.state.squares[ChessEngine::uciToSq("h8")] = PIECE_BK;
    eng.state.whiteToMove = true;
    TEST_ASSERT_TRUE(eng.parseAndApplySan("a8=Q+", ply));
    TEST_ASSERT_TRUE((ply.flags & FLAG_PROMO) != 0);
    TEST_ASSERT_TRUE((ply.flags & FLAG_CHECK) != 0);
    TEST_ASSERT_EQUAL_UINT8(PIECE_WQ, eng.state.squares[ChessEngine::uciToSq("a8")]);
}

void test_user_list_parsers(void) {
    const char* topJson = R"({"users":[{"id":"alice","username":"Alice"},{"id":"bob","username":"Bob"}]})";
    std::vector<std::string> ids;
    TEST_ASSERT_TRUE(parseTopClassicalUsers(topJson, ids));
    TEST_ASSERT_EQUAL_UINT32(2, ids.size());
    TEST_ASSERT_EQUAL_STRING("alice", ids[0].c_str());
    TEST_ASSERT_EQUAL_STRING("bob", ids[1].c_str());

    const char* usersJson = R"([
        {"id":"alice","seenAt":1000,"perfs":{"classical":{"rating":2400}}},
        {"id":"bob","seenAt":5000,"perfs":{"classical":{"rating":2500}}},
        {"id":"carol","seenAt":4000,"perfs":{"classical":{"rating":2600}}}
    ])";
    std::vector<ActivePlayer> active;
    TEST_ASSERT_TRUE(parseActiveUsers(usersJson, 3000, active));
    TEST_ASSERT_EQUAL_UINT32(2, active.size());
    TEST_ASSERT_EQUAL_STRING("carol", active[0].id.c_str()); // sorted descending by rating
    TEST_ASSERT_EQUAL_STRING("bob", active[1].id.c_str());
}

void test_real_ndjson_fixtures_and_think_time(void) {
    // Unit test exact thinkTime calculation with increment
    const char* synth = R"({"id":"test0001","rated":true,"variant":"standard","speed":"classical","createdAt":1770000000000,"status":"resign","winner":"white","players":{"white":{"user":{"name":"WhitePlayer","title":"GM"},"rating":2600,"ratingDiff":5,"analysis":{"inaccuracy":1,"mistake":0,"blunder":0,"acpl":12,"accuracy":97}},"black":{"user":{"name":"BlackPlayer"},"rating":2500,"ratingDiff":-5}},"opening":{"eco":"C65","name":"Ruy Lopez: Berlin Defense","ply":6},"clock":{"initial":900,"increment":15,"totalTime":1500},"moves":"e4 e5 Nf3 Nc6","clocks":[90000,90000,88500,89000],"analysis":[{"eval":20},{"eval":25},{"eval":15,"best":"f1b5","variation":"Bb5 Nf6 O-O","judgment":{"name":"Inaccuracy","comment":"Inaccuracy."}},{"mate":-3,"best":"g8f6","variation":"Nf6 d3","judgment":{"name":"Blunder","comment":"Blunder."}}]})";

    StoredGame* g = new StoredGame();
    TEST_ASSERT_TRUE(parseGameNdjsonLine(synth, *g));
    TEST_ASSERT_EQUAL_STRING("test0001", g->meta.id);
    TEST_ASSERT_EQUAL_UINT16(4, g->meta.plyCount);
    TEST_ASSERT_EQUAL_UINT16(2550, g->meta.avgRating);
    TEST_ASSERT_EQUAL_UINT8(1, g->meta.hasAnalysis);
    TEST_ASSERT_EQUAL_UINT8(97, g->meta.white.accuracy);
    TEST_ASSERT_EQUAL_STRING("GM", g->meta.white.title);
    // Ply 0, 1: 1500ms default
    TEST_ASSERT_EQUAL_UINT32(1500, g->plies[0].thinkTimeMs);
    TEST_ASSERT_EQUAL_UINT32(1500, g->plies[1].thinkTimeMs);
    // Ply 2 (White's 2nd move): prev=90000, cur=88500, inc=1500cs => spent=90000-88500+1500=3000cs => 30000ms
    TEST_ASSERT_EQUAL_UINT32(30000, g->plies[2].thinkTimeMs);
    TEST_ASSERT_EQUAL_UINT8(JUDGMENT_INACCURACY, g->plies[2].judgment);
    TEST_ASSERT_EQUAL_UINT8(ChessEngine::uciToSq("f1"), g->plies[2].bestFromSq);
    TEST_ASSERT_EQUAL_UINT8(ChessEngine::uciToSq("b5"), g->plies[2].bestToSq);
    TEST_ASSERT_EQUAL_STRING("Bb5 Nf6 O-O", g->plies[2].bestSan);
    // Ply 3 (Black's 2nd move): prev=90000, cur=89000, inc=1500 => spent=2500cs => 25000ms, mate=-3
    TEST_ASSERT_EQUAL_UINT32(25000, g->plies[3].thinkTimeMs);
    TEST_ASSERT_EQUAL_INT8(-3, g->plies[3].mateIn);
    TEST_ASSERT_EQUAL_UINT8(JUDGMENT_BLUNDER, g->plies[3].judgment);

    // Now test ALL real Lichess fixtures from test/fixtures/sample_games.ndjson
    FILE* f = fopen("test/fixtures/sample_games.ndjson", "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "Could not open test/fixtures/sample_games.ndjson");

    char buf[32768];
    int count = 0;
    while (fgets(buf, sizeof(buf), f)) {
        size_t len = strlen(buf);
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
        if (len == 0) continue;
        TEST_ASSERT_TRUE(parseGameNdjsonLine(buf, *g));
        TEST_ASSERT_TRUE(g->meta.plyCount >= 16);
        TEST_ASSERT_EQUAL_UINT8(1, g->meta.hasAnalysis);

        ChessEngine replay;
        TEST_ASSERT_TRUE(replay.rebuildToPly(*g, g->meta.plyCount));
        count++;
    }
    fclose(f);
    TEST_ASSERT_TRUE(count >= 3);
    delete g;
}

static void rmTree(const std::string& p) {
    std::string cmd = "rm -rf " + p;
    system(cmd.c_str());
}

void test_storage_ranking_cap_and_purge(void) {
    const std::string tmpDir = "/tmp/chess_tv_test_store";
    rmTree(tmpDir);
    PosixFileStore fs(tmpDir, 2 * 1024 * 1024);
    StorageManager mgr(fs);
    TEST_ASSERT_TRUE(mgr.init());

    // Load real fixtures and stage them
    FILE* f = fopen("test/fixtures/sample_games.ndjson", "rb");
    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_TRUE(mgr.beginStaging());

    char buf[32768];
    StoredGame* g = new StoredGame();
    std::vector<StoredGame> loaded;
    while (fgets(buf, sizeof(buf), f)) {
        size_t len = strlen(buf);
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
        if (len == 0) continue;
        if (parseGameNdjsonLine(buf, *g)) {
            loaded.push_back(*g);
            TEST_ASSERT_TRUE(mgr.stageGame(*g));
        }
    }
    fclose(f);
    TEST_ASSERT_TRUE(loaded.size() >= 4);

    // Stage one OLD game (created 48h ago) with higher rating so we can also test purgeExpired
    int64_t nowSec = 1796600000LL;
    StoredGame oldGame = loaded[0];
    strcpy(oldGame.meta.id, "OLDGAME1");
    oldGame.meta.avgRating = 2999;
    oldGame.meta.createdAtMs = (nowSec - 48 * 3600) * 1000LL;
    TEST_ASSERT_TRUE(mgr.stageGame(oldGame));

    // Commit with maxGames=3, generous bytes
    TEST_ASSERT_TRUE(mgr.commitStaging(nowSec, 3, 256 * 1024));

    GameIndex idx;
    TEST_ASSERT_TRUE(mgr.loadIndex(idx));
    TEST_ASSERT_EQUAL_UINT16(3, idx.count);
    TEST_ASSERT_EQUAL_STRING("OLDGAME1", idx.entries[0].id);
    // Remaining entries sorted descending by avgRating
    TEST_ASSERT_TRUE(idx.entries[0].avgRating >= idx.entries[1].avgRating);
    TEST_ASSERT_TRUE(idx.entries[1].avgRating >= idx.entries[2].avgRating);

    // Purge expired (>24h old): OLDGAME1 must be deleted
    uint16_t purged = mgr.purgeExpired(nowSec, 86400);
    TEST_ASSERT_EQUAL_UINT16(1, purged);
    TEST_ASSERT_TRUE(mgr.loadIndex(idx));
    TEST_ASSERT_EQUAL_UINT16(2, idx.count);

    // Now test byte cap: pick a budget that fits only 1 game
    uint32_t singleSize = StorageManager::serializedSizeFor(loaded[0]);
    TEST_ASSERT_TRUE(mgr.beginStaging());
    for (auto& item : loaded) {
        mgr.stageGame(item);
    }
    TEST_ASSERT_TRUE(mgr.commitStaging(nowSec + 100, 10, singleSize + 100));
    TEST_ASSERT_TRUE(mgr.loadIndex(idx));
    TEST_ASSERT_EQUAL_UINT16(1, idx.count);

    // Verify staging folder was cleaned
    std::vector<std::string> stagedFiles;
    fs.listDir("/staging", stagedFiles);
    int realStaged = 0;
    for (const auto& s : stagedFiles) {
        if (s != "." && s != "..") realStaged++;
    }
    TEST_ASSERT_EQUAL_INT(0, realStaged);

    delete g;
    rmTree(tmpDir);
}

void test_playback_controller(void) {
    const std::string tmpDir = "/tmp/chess_tv_test_pb";
    rmTree(tmpDir);
    PosixFileStore fs(tmpDir);
    StorageManager mgr(fs);
    mgr.init();
    mgr.beginStaging();

    FILE* f = fopen("test/fixtures/sample_games.ndjson", "rb");
    TEST_ASSERT_NOT_NULL(f);
    char buf[32768];
    StoredGame* g = new StoredGame();
    int staged = 0;
    while (fgets(buf, sizeof(buf), f) && staged < 2) {
        size_t len = strlen(buf);
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
        if (len == 0) continue;
        if (parseGameNdjsonLine(buf, *g)) {
            mgr.stageGame(*g);
            staged++;
        }
    }
    fclose(f);
    delete g;

    int64_t syncEpoch = 1796600000LL;
    TEST_ASSERT_TRUE(mgr.commitStaging(syncEpoch, 5, 512 * 1024));

    PlaybackController pb;
    TEST_ASSERT_TRUE(pb.initFromStorage(&mgr));
    TEST_ASSERT_TRUE(pb.hasGame());
    TEST_ASSERT_EQUAL_UINT16(2, pb.gameCount());
    TEST_ASSERT_EQUAL_UINT16(0, pb.currentPly());

    // Advance 1st move via real-time tick
    uint32_t t0 = pb.upcomingPly()->thinkTimeMs;
    pb.tick(t0 - 10);
    TEST_ASSERT_EQUAL_UINT16(0, pb.currentPly());
    uint8_t dirty = pb.tick(15);
    TEST_ASSERT_TRUE((dirty & DIRTY_BOARD) != 0);
    TEST_ASSERT_EQUAL_UINT16(1, pb.currentPly());

    // Manual controls: nextMove, prevMove, togglePlay, nextGame, prevGame
    TEST_ASSERT_TRUE(pb.nextMove());
    TEST_ASSERT_EQUAL_UINT16(2, pb.currentPly());

    // During ply 2, tick 2000ms and ensure active clock decreases!
    int32_t beforeW = pb.whiteClockCs();
    pb.tick(2000);
    int32_t afterW = pb.whiteClockCs();
    TEST_ASSERT_TRUE(afterW < beforeW);

    TEST_ASSERT_TRUE(pb.prevMove());
    TEST_ASSERT_EQUAL_UINT16(1, pb.currentPly());

    pb.togglePlay();
    TEST_ASSERT_FALSE(pb.isPlaying());
    pb.tick(60000); // paused: should not advance
    TEST_ASSERT_EQUAL_UINT16(1, pb.currentPly());
    pb.togglePlay();
    TEST_ASSERT_TRUE(pb.isPlaying());

    TEST_ASSERT_TRUE(pb.nextGame());
    TEST_ASSERT_EQUAL_UINT16(1, pb.currentGameIndex());
    TEST_ASSERT_EQUAL_UINT16(0, pb.currentPly());

    TEST_ASSERT_TRUE(pb.prevGame());
    TEST_ASSERT_EQUAL_UINT16(0, pb.currentGameIndex());

    // Daily sync due check
    TEST_ASSERT_FALSE(pb.isDailySyncDue(syncEpoch + 3600, 3600, 86400));
    TEST_ASSERT_TRUE(pb.isDailySyncDue(syncEpoch + 86400, 100, 86400));

    rmTree(tmpDir);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_eval_win_pct);
    RUN_TEST(test_san_castling_ep_promo_and_pin);
    RUN_TEST(test_user_list_parsers);
    RUN_TEST(test_real_ndjson_fixtures_and_think_time);
    RUN_TEST(test_storage_ranking_cap_and_purge);
    RUN_TEST(test_playback_controller);
    return UNITY_END();
}

#endif // NATIVE_TEST
