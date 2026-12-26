//
// The December 2026 range transfer overflow(GHSA-4j46-hmc6-g4qf), replayed end to end.
//
// Four mainnet transactions each paid 2 units of an asset in and had every node credit 1,026
// outputs with 17,979,282,722,913,793 units each: 1,026 x that is 2^64 + 2, which 64 bit
// arithmetic read as 2.  AssetSafetyRulesTest covers the arithmetic on its own.  Here the real
// transactions go down the path a node takes them - RPC reply, decoder, database - and then the
// one time repair is run against a database that already holds the created units.
//

#include "AppMain.h"
#include "ChainAnalyzer.h"
#include "Database.h"
#include "DigiAsset.h"
#include "DigiAssetConstants.h"
#include "DigiByteTransaction.h"
#include "FakeDigiByteCore.h"
#include "RPC/Cache.h"
#include "gtest/gtest.h"
#include <cstdio>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace std;

//Reaches into ChainAnalyzer(friend) to run the start up and one transaction without the sync thread.
class RangeOverflowRepairHarness {
    ChainAnalyzer _analyzer;

public:
    explicit RangeOverflowRepairHarness(const string& configFile = "") {
        if (!configFile.empty()) _analyzer.setFileName(configFile);
        _analyzer.setStoreNonAssetUTXO(true);
    }
    void start() {
        _analyzer.startupFunction();
        _analyzer.watchdogStop();
    }
    void processTX(const string& txid, unsigned int height) { _analyzer.processTX(txid, height); }
    unsigned int height() const { return _analyzer.getSyncHeight(); }
};

namespace {
    const uint64_t CREATED_PER_OUTPUT = 17979282722913793ULL;
    const unsigned int RECIPIENTS = 1026;
    const unsigned int REPAIR_FROM = DigiAssetConstants::RANGE_OVERFLOW_REPAIR_HEIGHT;
    const string ATTACKER = "dgb1qattacker";
    const string DB_PATH = "../tests/testFiles/_range_overflow_test.db";
    const string CORE_CONFIG = "_rangeOverflowCore.cfg";
    const string ANALYZER_CONFIG = "_rangeOverflowAnalyzer.cfg";

    //As on chain: txid, block, inputs, OP_RETURN and its position.  All four send to outputs 0-1025.
    //The recipients are bystanders, so their addresses are numbered stand ins.
    struct Exploit {
        unsigned int height;
        const char* txid;
        const char* opReturn;
        unsigned int opReturnIndex;
        vector<pair<string, unsigned int>> inputs;
    };
    const vector<Exploit>& exploits() {
        static const vector<Exploit> list = {
                {24782330, "3b57f6bd430be307a6ceec5f20b4ea23ab5ef7e7f657c232a35b63c674372214",
                 "6a0d444102154401ffe00ff803fe01", 1026, //the only one using asset protocol version 2
                 {{"46042439791400d35fc1566a8496842bde0aa2aa463e143e7d9a01f5d99981cd", 1},
                  {"efa70129299e26b6db1d4cb5b408738c7c8edaf7da7052ff7c02b689a757870e", 1},
                  {"7193228f98d14788ad466b0650d9e427be9d4eb3532eb91686265f5e8cd0576f", 1}}},
                {24782421, "974073951c77f63d846dca37f6c9f1e7818237527c94fbf8d968ebd695931a2a",
                 "6a0d444103154401ffe00ff803fe01", 1026,
                 {{"dec4eaf21e09f65167e1954c86922419180b5ab00111490215ee1f0bbe057cb7", 1},
                  {"dec4eaf21e09f65167e1954c86922419180b5ab00111490215ee1f0bbe057cb7", 2}}},
                {24782544, "a58f2e994b1749963d7e5e58713ff80ee652e6b14414690df1221b6543a7734c",
                 "6a0d444103154401ffe00ff803fe01", 0,
                 {{"c7fa8ff50440bf7b70df0b1517f51613d067b7b329134eb70626ea794eca4eae", 1},
                  {"c7fa8ff50440bf7b70df0b1517f51613d067b7b329134eb70626ea794eca4eae", 2}}},
                {24782708, "03df06a97170dd9c19fbef88bd6737a5d480801a615dc4d0ffd4bcd1f3a49ac3",
                 "6a0d444103154401ffe00ff803fe01", 0,
                 {{"fd664ca70df8d3b0441b2af99ad8598a4e4f775d8b3b5fc1aad6a4922cb25c99", 1},
                  {"08d2c699bab4d74d72e702c9543d613f8f7b840655ee46097f726b0b5ed8e236", 1},
                  {"d7b4ae72eeeacebfae3b811bc34bdc54901e79735c6f2c4a4778880b4b18ad96", 1}}}};
        return list;
    }

    string recipient(unsigned int i) { return "dgb1qrecipient" + to_string(i); }

    ///outputs of the transaction before the attacker's change, OP_RETURN included
    unsigned int changeIndex(const Exploit& exploit) {
        return (exploit.opReturnIndex < RECIPIENTS) ? RECIPIENTS : RECIPIENTS + 1;
    }

    Json::Value coreReply(const Exploit& exploit, const string& opReturn) {
        Json::Value tx = FakeDigiByteCore::transaction(exploit.txid);
        for (const auto& input: exploit.inputs) FakeDigiByteCore::addInput(tx, input.first, input.second);
        for (unsigned int i = 0; i < changeIndex(exploit); i++) {
            if (i == exploit.opReturnIndex) FakeDigiByteCore::addOpReturn(tx, opReturn);
            else FakeDigiByteCore::addOutput(tx, recipient(i), 0.001);
        }
        FakeDigiByteCore::addOutput(tx, ATTACKER, 160.0);
        return tx;
    }
} // namespace

class RangeOverflowReplay : public ::testing::Test {
protected:
    unique_ptr<FakeDigiByteCore> fake;
    unique_ptr<DigiByteCore> core;
    unique_ptr<RPC::Cache> cache;
    unique_ptr<Database> db;
    uint64_t assetIndex = 0;

    static void removeDatabase() {
        for (const char* end: {"", "-wal", "-shm"}) remove((DB_PATH + end).c_str());
    }

    void SetUp() override {
        removeDatabase();
        fake.reset(new FakeDigiByteCore(CORE_CONFIG));
        core = fake->connect();
        cache.reset(new RPC::Cache());
        db.reset(new Database(DB_PATH));
        AppMain* main = AppMain::GetInstance();
        main->reset();
        main->setDatabase(db.get());
        main->setDigiByteCore(core.get());
        main->setRpcCache(cache.get());

        //one of the four exploited assets
        DigiAsset asset(1, "La6ChqjmkfymGbEGoga85Gfb3Rwh62RE14rLbr", "", KYC(), DigiAssetRules(), 1000, 1000, 1);
        assetIndex = db->addAsset(asset);
    }

    void TearDown() override {
        AppMain::GetInstance()->reset();
        db.reset();
        cache.reset();
        core.reset();
        fake.reset();
        removeDatabase();
        remove(ANALYZER_CONFIG.c_str());
    }

    DigiAsset units(uint64_t count) { return db->getAsset(assetIndex, count); }

    ///stores the coins the transaction spends, the first of them holding the units
    void storeInputs(const Exploit& exploit, uint64_t held) {
        for (size_t i = 0; i < exploit.inputs.size(); i++) {
            AssetUTXO coin;
            coin.txid = exploit.inputs[i].first;
            coin.vout = exploit.inputs[i].second;
            coin.address = ATTACKER;
            coin.digibyte = 100000;
            if (i == 0) coin.assets = {units(held)};
            db->createUTXO(coin, REPAIR_FROM - 1000, false);
        }
    }

    ///holders of the asset.  The sum over an unfixed node's outputs does not fit in 64 bits, which
    ///SQLite reports as an error, so count per address and never the total
    map<string, uint64_t> holdings() {
        map<string, uint64_t> result;
        for (const AssetHolder& holder: db->getAssetHolders(assetIndex)) result[holder.address] = holder.count;
        return result;
    }

    ///leaves the database as a node running the old code had it: the exploit in, and synced past it
    unsigned int storeUnrepairedNode() {
        const Exploit& exploit = exploits()[0];
        const unsigned int tip = REPAIR_FROM + 500;
        db->startTransaction();
        storeInputs(exploit, 2);
        for (const auto& input: exploit.inputs) db->spendUTXO(input.first, input.second, exploit.height, exploit.txid);
        for (unsigned int i = 0; i < RECIPIENTS; i++) {
            AssetUTXO out;
            out.txid = exploit.txid;
            out.vout = i;
            out.address = recipient(i);
            out.digibyte = 100000;
            out.assets = {units(CREATED_PER_OUTPUT)};
            db->createUTXO(out, exploit.height, false);
        }
        for (unsigned int height: {REPAIR_FROM - 1, REPAIR_FROM, tip}) {
            db->insertBlock(height, FakeDigiByteCore::blockHash(height), 1797963309, 0, 1.0);
        }
        db->endTransaction();
        return tip;
    }

    const map<string, uint64_t> onlyTheRealUnits{{ATTACKER, 2}};
};

///////////////////////////////////////////////////////////////////////////////
// The transactions themselves
///////////////////////////////////////////////////////////////////////////////

TEST_F(RangeOverflowReplay, mainnetTransactionsCreateNothing) {
    for (const Exploit& exploit: exploits()) {
        SCOPED_TRACE(exploit.txid);
        fake->addTransaction(coreReply(exploit, exploit.opReturn));
        storeInputs(exploit, 2);

        DigiByteTransaction tx(exploit.txid, exploit.height);
        ASSERT_EQ(tx.getOutputCount(), changeIndex(exploit) + 1);
        for (unsigned int i = 0; i < changeIndex(exploit); i++) {
            ASSERT_TRUE(tx.getOutput(i).assets.empty()) << "output " << i << " was credited";
        }
        tx.addToDatabase();
        EXPECT_EQ(holdings(), onlyTheRealUnits);

        //hand the units back so the next transaction starts from the same place
        db->spendUTXO(exploit.txid, changeIndex(exploit), exploit.height, exploit.txid);
        ASSERT_TRUE(holdings().empty());
    }
}

///whatever the input held comes back whole, not just the 2 units the old arithmetic took
TEST_F(RangeOverflowReplay, senderKeepsEverythingTheyHeld) {
    const Exploit& exploit = exploits()[1];
    fake->addTransaction(coreReply(exploit, exploit.opReturn));
    storeInputs(exploit, 19);
    DigiByteTransaction(exploit.txid, exploit.height).addToDatabase();
    EXPECT_EQ(holdings(), (map<string, uint64_t>{{ATTACKER, 19}}));
}

///the same transaction asking for an amount that fits is an ordinary transfer and must still work
TEST_F(RangeOverflowReplay, sameShapeWithARealAmountStillTransfers) {
    const Exploit& exploit = exploits()[1];
    fake->addTransaction(coreReply(exploit, "6a0744410315440103")); //3 to each of outputs 0-1025
    storeInputs(exploit, 5000);
    DigiByteTransaction tx(exploit.txid, exploit.height);
    EXPECT_TRUE(tx.isTransfer());
    for (unsigned int i = 0; i < RECIPIENTS; i++) {
        ASSERT_EQ(tx.getOutput(i).assets.size(), 1u) << "output " << i;
        ASSERT_EQ(tx.getOutput(i).assets[0].getCount(), 3u) << "output " << i;
    }
    tx.addToDatabase();
    map<string, uint64_t> held = holdings();
    EXPECT_EQ(held.size(), RECIPIENTS + 1);
    EXPECT_EQ(held[ATTACKER], 5000u - 3u * RECIPIENTS);
}

///////////////////////////////////////////////////////////////////////////////
// The one time repair(ChainAnalyzer::phaseRangeOverflowRepair)
///////////////////////////////////////////////////////////////////////////////

TEST_F(RangeOverflowReplay, repairRemovesTheCreatedUnits) {
    storeUnrepairedNode();
    ASSERT_EQ(holdings().size(), RECIPIENTS);

    RangeOverflowRepairHarness analyzer;
    analyzer.start();
    EXPECT_EQ(analyzer.height(), REPAIR_FROM - 1);
    EXPECT_EQ(db->getBlockHeight(), REPAIR_FROM - 1);
    EXPECT_EQ(db->getRangeOverflowRepairFrom(), static_cast<int>(REPAIR_FROM));
    EXPECT_EQ(holdings(), onlyTheRealUnits) << "the spent coin should be unspent again";

    //the normal sync then reads the block again
    const Exploit& exploit = exploits()[0];
    fake->addTransaction(coreReply(exploit, exploit.opReturn));
    analyzer.processTX(exploit.txid, exploit.height);
    EXPECT_EQ(holdings(), onlyTheRealUnits);
}

TEST_F(RangeOverflowReplay, repairRunsOnlyOnce) {
    unsigned int tip = storeUnrepairedNode();
    RangeOverflowRepairHarness().start();
    db->insertBlock(tip, FakeDigiByteCore::blockHash(tip), 1797963309, 0, 1.0); //synced again

    RangeOverflowRepairHarness analyzer;
    analyzer.start();
    EXPECT_EQ(analyzer.height(), tip);
    EXPECT_EQ(db->getBlockHeight(), tip);
}

TEST_F(RangeOverflowReplay, repairRunsAgainFromALowerHeight) {
    unsigned int tip = storeUnrepairedNode();
    db->setRangeOverflowRepairFrom(REPAIR_FROM);
    ofstream(ANALYZER_CONFIG) << "rangeoverflowrepairfrom=" << REPAIR_FROM - 100 << "\n";

    RangeOverflowRepairHarness analyzer(ANALYZER_CONFIG);
    analyzer.start();
    EXPECT_LT(analyzer.height(), tip);
    EXPECT_EQ(analyzer.height(), REPAIR_FROM - 101);
    EXPECT_EQ(db->getRangeOverflowRepairFrom(), static_cast<int>(REPAIR_FROM - 100));
}

TEST_F(RangeOverflowReplay, repairCanBeTurnedOff) {
    unsigned int tip = storeUnrepairedNode();
    ofstream(ANALYZER_CONFIG) << "rangeoverflowrepairfrom=0\n";

    RangeOverflowRepairHarness analyzer(ANALYZER_CONFIG);
    analyzer.start();
    EXPECT_EQ(analyzer.height(), tip);
    EXPECT_EQ(db->getRangeOverflowRepairFrom(), 0);
}

TEST_F(RangeOverflowReplay, nodeBelowTheExploitHasNothingToRepair) {
    unsigned int below = REPAIR_FROM - 1;
    db->insertBlock(below, FakeDigiByteCore::blockHash(below), 1797963309, 0, 1.0);

    RangeOverflowRepairHarness analyzer;
    analyzer.start();
    EXPECT_EQ(analyzer.height(), below);
    EXPECT_EQ(db->getRangeOverflowRepairFrom(), static_cast<int>(REPAIR_FROM)) << "must not rewind later on";
}

///a rewind that fails part way must be done again, not recorded as finished
TEST_F(RangeOverflowReplay, failedRepairIsRetriedOnTheNextStart) {
    storeUnrepairedNode();
    //this block is not in the database, so the repair has to ask DigiByte Core for it
    ofstream(ANALYZER_CONFIG) << "rangeoverflowrepairfrom=" << REPAIR_FROM - 100 << "\n";
    fake->failBlockHash(REPAIR_FROM - 101, true);
    EXPECT_ANY_THROW(RangeOverflowRepairHarness(ANALYZER_CONFIG).start());
    EXPECT_EQ(db->getRangeOverflowRepairFrom(), 0);

    fake->failBlockHash(REPAIR_FROM - 101, false);
    db->insertBlock(REPAIR_FROM, FakeDigiByteCore::blockHash(REPAIR_FROM), 1797963309, 0, 1.0); //the failed try cleared it
    RangeOverflowRepairHarness(ANALYZER_CONFIG).start();
    EXPECT_EQ(holdings(), onlyTheRealUnits);
}

///Rewinding needs the history a pruned node threw away.  It must leave the database alone and stay
///unmarked, so it keeps telling the operator to resync.
TEST_F(RangeOverflowReplay, prunedNodeIsNotRewound) {
    unsigned int tip = storeUnrepairedNode();
    const int from = static_cast<int>(REPAIR_FROM);
    const int rates = from - static_cast<int>(DigiAsset::EXCHANGE_RATE_LENIENCY);

    auto expectUntouched = [&](const char* what) {
        SCOPED_TRACE(what);
        RangeOverflowRepairHarness analyzer;
        analyzer.start();
        EXPECT_EQ(analyzer.height(), tip);
        EXPECT_EQ(db->getRangeOverflowRepairFrom(), 0);
        EXPECT_EQ(holdings().size(), RECIPIENTS);
    };
    db->setBeenPrunedUTXOHistory(from);
    expectUntouched("coins");
    db->setBeenPrunedUTXOHistory(-1);
    db->setBeenPrunedVoteHistory(from - 1);
    expectUntouched("votes");
    db->setBeenPrunedVoteHistory(-1);
    db->setBeenPrunedExchangeHistory(rates);
    expectUntouched("exchange rates");

    //pruned just short of what the rewind needs is fine
    db->setBeenPrunedUTXOHistory(from - 1);
    db->setBeenPrunedVoteHistory(from - 2);
    db->setBeenPrunedExchangeHistory(rates - 1);
    RangeOverflowRepairHarness analyzer;
    analyzer.start();
    EXPECT_EQ(analyzer.height(), REPAIR_FROM - 1);
    EXPECT_EQ(holdings(), onlyTheRealUnits);
}
