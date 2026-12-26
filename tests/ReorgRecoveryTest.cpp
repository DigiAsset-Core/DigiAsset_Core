//
// What happens when the chain this node indexed is not the chain DigiByte Core is on any more, and
// when DigiByte Core stops answering part way through a sync.
//

#include "AppMain.h"
#include "ChainAnalyzer.h"
#include "Database.h"
#include "DigiAsset.h"
#include "FakeDigiByteCore.h"
#include "RPC/Cache.h"
#include "gtest/gtest.h"
#include <cstdio>
#include <memory>
#include <string>

using namespace std;

//Reaches into ChainAnalyzer(friend) to run the start up and the rewind without the sync thread.
class ReorgHarness {
    ChainAnalyzer _analyzer;

public:
    explicit ReorgHarness(bool storeNonAssetUTXO = true) { _analyzer.setStoreNonAssetUTXO(storeNonAssetUTXO); }
    void start() {
        _analyzer.startupFunction();
        _analyzer.watchdogStop();
    }
    void rewind() { _analyzer.phaseRewind(); }
    ///One pass, which has to end in an error or it would carry on to the tip
    void pass() {
        _analyzer.mainFunction();
        _analyzer.watchdogStop();
    }
    unsigned int errorsInARow() const { return _analyzer._repeatErrorCount; }
    const string& lastError() const { return _analyzer._lastErrorMessage; }
    unsigned int height() const { return _analyzer.getSyncHeight(); }
};

class ReorgRecovery : public ::testing::Test {
protected:
    const string DB_PATH = "../tests/testFiles/_reorg_test.db";
    const string TXID = string(63, '0') + "a";
    unique_ptr<FakeDigiByteCore> fake;
    unique_ptr<DigiByteCore> core;
    unique_ptr<RPC::Cache> cache;
    unique_ptr<Database> db;

    void removeDatabase() {
        for (const char* end: {"", "-wal", "-shm"}) remove((DB_PATH + end).c_str());
    }

    void SetUp() override {
        removeDatabase();
        fake.reset(new FakeDigiByteCore("reorgTest.cfg"));
        core = fake->connect();
        cache.reset(new RPC::Cache());
        db.reset(new Database(DB_PATH));
        AppMain* main = AppMain::GetInstance();
        main->reset();
        main->setDatabase(db.get());
        main->setDigiByteCore(core.get());
        main->setRpcCache(cache.get());
    }

    void TearDown() override {
        AppMain::GetInstance()->reset();
        db.reset();
        cache.reset();
        core.reset();
        fake.reset();
        removeDatabase();
    }

    void storeBlocks(unsigned int from, unsigned int to, bool abandoned = false) {
        for (unsigned int height = from; height <= to; height++) {
            string hash = FakeDigiByteCore::blockHash(height);
            if (abandoned) hash[0] = 'f';
            db->insertBlock(height, hash, 1797963309, 1, 1.0);
        }
    }

    uint64_t addAsset(unsigned int height) {
        return db->addAsset(DigiAsset(1, "La6ChqjmkfymGbEGoga85Gfb3Rwh62RE14rLbr", "", KYC(), DigiAssetRules(), height, height, 1));
    }

    void expectEmpty() {
        EXPECT_EQ(db->getBlockHeight(), 1u);
        EXPECT_EQ(db->getBeenPrunedUTXOHistory(), -1);
        EXPECT_EQ(db->getBeenPrunedExchangeHistory(), -1);
        EXPECT_EQ(db->getBeenPrunedVoteHistory(), -1);
        EXPECT_TRUE(db->isActiveMasterDomainAssetId("Ua7Bd7UVtrzavSHhpHxHZ2nzS2hGaHXRMT9sqy"));
    }

    void storePruned() {
        db->setBeenPrunedUTXOHistory(100);
        db->setBeenPrunedExchangeHistory(100);
        db->setBeenPrunedVoteHistory(100);
    }
};

//issue 28: the start up took the hash from the node, so it compared the node with itself
TEST_F(ReorgRecovery, reorgWhileStoppedIsRewound) {
    storeBlocks(100, 105);
    storeBlocks(106, 110, true);
    addAsset(108);

    ReorgHarness analyzer;
    analyzer.start();
    EXPECT_EQ(analyzer.height(), 110u);
    analyzer.rewind();
    EXPECT_EQ(analyzer.height(), 105u);
    EXPECT_EQ(db->getBlockHeight(), 105u);
    EXPECT_EQ(db->getBlockHash(105), FakeDigiByteCore::blockHash(105));
}

TEST_F(ReorgRecovery, sameChainIsLeftAlone) {
    storeBlocks(100, 110);
    ReorgHarness analyzer;
    analyzer.start();
    analyzer.rewind();
    EXPECT_EQ(analyzer.height(), 110u);
    EXPECT_EQ(db->getBlockHeight(), 110u);
}

//pull request 27: the reset named a table that does not exist, so it always failed
TEST_F(ReorgRecovery, resetStartsAgainFromTheFirstBlock) {
    storeBlocks(100, 110);
    storePruned();
    const uint64_t index = addAsset(105);
    ASSERT_NO_THROW(db->reset());
    expectEmpty();
    EXPECT_EQ(addAsset(105), index) << "an asset has to get the same index as on every other node";
}

TEST_F(ReorgRecovery, reorgPastTheOldestBlockStartsAgain) {
    storeBlocks(110, 110, true);
    storePruned();
    ReorgHarness analyzer(false);
    analyzer.start();
    ASSERT_NO_THROW(analyzer.rewind());
    EXPECT_EQ(analyzer.height(), 1u);
    expectEmpty();
    EXPECT_TRUE(db->getBeenPrunedNonAssetUTXOHistory()) << "this node still does not store plain coins";

    //coins it does not store have to be looked up again, however low the block is
    Json::Value tx = FakeDigiByteCore::transaction(TXID);
    FakeDigiByteCore::addOutput(tx, "dgb1qsomebody", 1.5);
    fake->addTransaction(tx);
    EXPECT_EQ(db->getAssetUTXO(TXID, 0, 50).address, "dgb1qsomebody");
}

//a nonstandard output has no address, and reading its first one crashed
TEST_F(ReorgRecovery, coinWithNoAddressCanBeLookedUp) {
    Json::Value tx = FakeDigiByteCore::transaction(TXID);
    FakeDigiByteCore::addOutput(tx, "unused", 1.5);
    tx["vout"][0]["scriptPubKey"].removeMember("address");
    tx["vout"][0]["scriptPubKey"]["type"] = "nonstandard";
    fake->addTransaction(tx);

    AssetUTXO coin = db->getAssetUTXO(TXID, 0, 50);
    EXPECT_EQ(coin.address, "");
    EXPECT_EQ(coin.digibyte, 150000000u);
    EXPECT_TRUE(coin.assets.empty());
    EXPECT_ANY_THROW(db->getAssetUTXO(TXID, 1, 50)) << "there is no output 1";
}

//One unanswered call left the batch of 100 blocks open.  Every later save then only closed an inner
//level, so the node looked fine for days and lost all of it when it stopped.  The next block was skipped too
TEST_F(ReorgRecovery, syncKeepsSavingAfterCoreStopsAnswering) {
    storeBlocks(200, 200);
    ReorgHarness analyzer;
    analyzer.start();

    fake->failBlockHash(350, true);
    analyzer.pass(); //saves 200 to 299, then fails part way through the next batch
    EXPECT_EQ(db->getBlockHeight(), 300u) << "the unfinished batch has to be undone";
    EXPECT_NE(analyzer.lastError().find("not known to the fake"), string::npos) << analyzer.lastError();

    fake->failBlockHash(350, false);
    fake->failBlockHash(550, true);
    analyzer.pass();
    EXPECT_EQ(analyzer.errorsInARow(), 1u) << "a failure further along the chain is a new one";

    //what a restart would find
    db.reset();
    db.reset(new Database(DB_PATH));
    AppMain::GetInstance()->setDatabase(db.get());
    EXPECT_EQ(db->getBlockHeight(), 500u);
    for (unsigned int height = 200; height <= 500; height++) {
        ASSERT_NO_THROW(db->getBlockHash(height)) << "block " << height << " was skipped";
    }
}

//near the tip every block is saved on its own
TEST_F(ReorgRecovery, blockThatFailedPartWayIsRedoneFromItsStart) {
    fake->setTip(210);
    storeBlocks(200, 200);
    Json::Value tx = FakeDigiByteCore::transaction(TXID);
    FakeDigiByteCore::addOutput(tx, "dgb1qsomebody", 1.5);
    fake->addTransaction(tx);
    const string missing = string(63, '0') + "b";
    fake->addToBlock(205, TXID);
    fake->addToBlock(205, missing);

    ReorgHarness analyzer;
    analyzer.start();
    analyzer.pass(); //the first transaction of block 205 works, the second does not
    EXPECT_EQ(db->getBlockHeight(), 205u);
    EXPECT_TRUE(db->getAddressUTXOs("dgb1qsomebody").empty()) << "half a block must not be left behind";
    analyzer.pass();
    EXPECT_EQ(analyzer.errorsInARow(), 2u) << "the same block failing again is the same failure";

    tx["txid"] = missing;
    tx["vout"][0]["scriptPubKey"]["address"] = "dgb1qother";
    fake->addTransaction(tx);
    fake->failBlockHash(208, true);
    analyzer.pass();
    db.reset();
    db.reset(new Database(DB_PATH));
    AppMain::GetInstance()->setDatabase(db.get());
    EXPECT_EQ(db->getBlockHeight(), 207u);
    EXPECT_EQ(db->getAddressUTXOs("dgb1qsomebody").size(), 1u);
    EXPECT_EQ(db->getAddressUTXOs("dgb1qother").size(), 1u);
}
