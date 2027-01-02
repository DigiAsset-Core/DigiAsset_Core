// StallingTransactionTest.cpp - transactions that stopped a node for good.  Each threw while being
// decoded or stored, the chain analyzer retried the block, and it threw again, restart or not.  Each
// must now go through without an exception, and be read the same way by every node:
//  - an issuance that sends to its last output and leaves change: a valid issuance
//  - a first input spending an output with no address, or a bare multisig: an issuance is valid, with
//    an empty issuer or the first key; an exchange rate or KYC record from it is not one
//  - a coinbase: never an issuance, exchange rate or KYC record
//  - more than 65,536 outputs: each output keeps its own number

#include "AppMain.h"
#include "Database.h"
#include "DigiAsset.h"
#include "DigiAssetConstants.h"
#include "DigiByteTransaction.h"
#include "FakeDigiByteCore.h"
#include "IPFS.h"
#include "PermanentStoragePool/PermanentStoragePoolList.h"
#include "RPC/Cache.h"
#include "gtest/gtest.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>

namespace {
    const std::string DB_PATH = "../tests/testFiles/_stalling_test.db";
    const std::string CONFIG = "_stallingTest.cfg";
    const std::string CORE_CONFIG = "_stallingCore.cfg";
    const std::string TXID = std::string(64, 'a');
    const std::string SPENT = std::string(64, 'b'); //stored: 0 sender, 1 KYC verifier, 2 exchange rate address
    const std::string ODD = std::string(64, 'c');   //0 nonstandard, 1 bare multisig
    const std::string FIRST_KEY = "02" + std::string(64, '1');
    const std::string SECOND_KEY = "03" + std::string(64, '2');
    const std::string SENDER = "dgb1qsender";
    const std::string VERIFIER = "dgb1qm3wmsga7tmwlxnphjue2569z05dcj8uxjx69p6";
    const std::string RATES = "dgb1qrates";
    const unsigned int HEIGHTS[] = {24000000, DigiAssetConstants::ASSET_SAFETY_RULES_HEIGHT + 1};
    const uint8_t UNLOCKED = 0x00; //aggregable, divisibility 0
    const uint8_t LOCKED = 0x10;

    std::string opReturn(BitIO data) {
        data.movePositionToBeginning();
        std::string body = data.getHexString(data.getLength() / 4);
        char length[3];
        snprintf(length, sizeof(length), "%02x", static_cast<unsigned int>(body.size() / 2));
        return "6a" + std::string(length) + body;
    }

    struct Send {
        unsigned int output;
        uint64_t amount;
    };

    //an issuance with no metadata, then a plain instruction per send
    std::string issuance(uint64_t count, const std::vector<Send>& sends, uint8_t flags = UNLOCKED) {
        BitIO data;
        data.appendBits(0x4441, 16); //DA
        data.appendBits(3, 8);       //version
        data.appendBits(5, 8);       //issuance without metadata
        BitIO amount = BitIO::makeFixedPrecision(count);
        data.appendBits(amount);
        for (const Send& send: sends) {
            data.appendBits(0, 3); //no skip, not a range, not a percentage
            data.appendBits(send.output, 5);
            BitIO each = BitIO::makeFixedPrecision(send.amount);
            data.appendBits(each);
        }
        data.appendBits(flags, 8);
        return opReturn(data);
    }

    std::string exchangeRate() {
        BitIO data;
        data.appendBits(0x3ff0000000000000, 64); //1.0
        return opReturn(data);
    }

    std::string kycVerify() {
        BitIO data = BitIO::make3B40String("kyc");
        BitIO country = BitIO::make3B40String("usa");
        data.appendBits(country);
        BitIO length = BitIO::makeFixedPrecision(5);
        data.appendBits(length);
        for (char c: std::string("alice")) data.appendBits(static_cast<unsigned char>(c), 8);
        return opReturn(data);
    }

    void addCoinbase(Json::Value& tx) {
        Json::Value in = Json::objectValue;
        in["coinbase"] = "03c0c0c0";
        in["sequence"] = 4294967295u;
        tx["vin"].append(in);
    }

    void addScript(Json::Value& tx, const std::string& type) {
        Json::Value out = Json::objectValue;
        out["n"] = tx["vout"].size();
        out["value"] = 1.0;
        out["scriptPubKey"]["type"] = type;
        out["scriptPubKey"]["hex"] = "51";
        if (type == "multisig") out["scriptPubKey"]["asm"] = "1 " + FIRST_KEY + " " + SECOND_KEY + " 2 OP_CHECKMULTISIG";
        tx["vout"].append(out);
    }
} // namespace

class StallingTransaction : public ::testing::Test {
protected:
    std::unique_ptr<FakeDigiByteCore> fake;
    std::unique_ptr<DigiByteCore> core;
    std::unique_ptr<RPC::Cache> cache;
    std::unique_ptr<Database> db;
    std::unique_ptr<IPFS> ipfs;
    std::unique_ptr<PermanentStoragePoolList> pools;

    static void removeDatabase() {
        for (const char* end: {"", "-wal", "-shm"}) std::remove((DB_PATH + end).c_str());
    }

    void SetUp() override {
        std::ofstream(CONFIG) << "psp0subscribe=0\npsp1subscribe=0\npsp2subscribe=0\npsp3subscribe=0\n";
        fake.reset(new FakeDigiByteCore(CORE_CONFIG));
        core = fake->connect();
        cache.reset(new RPC::Cache());

        Json::Value odd = FakeDigiByteCore::transaction(ODD);
        FakeDigiByteCore::addInput(odd, SPENT, 9);
        addScript(odd, "nonstandard");
        addScript(odd, "multisig");
        fake->addTransaction(odd);
    }

    void TearDown() override {
        closeDatabase();
        cache.reset();
        core.reset();
        fake.reset();
        std::remove(CONFIG.c_str());
    }

    void closeDatabase() {
        AppMain::GetInstance()->reset();
        pools.reset();
        ipfs.reset();
        db.reset();
        removeDatabase();
    }

    ///a new database, as a node that keeps non-asset history or one that prunes it (the default)
    void freshDatabase(bool prunesNonAssetHistory) {
        closeDatabase();
        db.reset(new Database(DB_PATH));
        AppMain* main = AppMain::GetInstance();
        main->setDatabase(db.get());
        main->setDigiByteCore(core.get());
        main->setRpcCache(cache.get());
        ipfs.reset(new IPFS(CONFIG, false));
        main->setIPFS(ipfs.get());
        pools.reset(new PermanentStoragePoolList(CONFIG));
        main->setPermanentStoragePoolList(pools.get());

        db->addWatchAddress(RATES);
        const std::string owners[] = {SENDER, VERIFIER, RATES};
        for (unsigned int i = 0; i < 3; i++) {
            AssetUTXO coin;
            coin.txid = SPENT;
            coin.vout = i;
            coin.address = owners[i];
            coin.digibyte = 100000;
            coin.assets.clear();
            db->createUTXO(coin, 1000, false);
        }
        db->setBeenPrunedNonAssetUTXOHistory(prunesNonAssetHistory);

        //as syncing leaves it: only a node keeping non-asset history has a row for the bare multisig,
        //under its first key
        if (!prunesNonAssetHistory) {
            AssetUTXO coin;
            coin.txid = ODD;
            coin.vout = 1;
            coin.address = FIRST_KEY;
            coin.digibyte = 100000000;
            coin.assets.clear();
            db->createUTXO(coin, 1000, false);
        }
    }

    ///decodes and stores TXID as the chain analyzer does.  Nothing may throw: a throw stalls the node
    std::unique_ptr<DigiByteTransaction> process(const Json::Value& tx, unsigned int height) {
        fake->addTransaction(tx);
        std::unique_ptr<DigiByteTransaction> decoded;
        try {
            decoded.reset(new DigiByteTransaction(TXID, height));
            decoded->addToDatabase();
        } catch (const std::exception& e) {
            ADD_FAILURE() << "would stall the node: " << e.what();
            decoded.reset();
        }
        return decoded;
    }

    //every combination the node can be in when it meets one of these
    template <typename F>
    void everyNode(F test) {
        for (unsigned int height: HEIGHTS) {
            for (bool pruned: {true, false}) {
                SCOPED_TRACE("height " + std::to_string(height) + (pruned ? ", pruned" : ", keeps history"));
                freshDatabase(pruned);
                test(height);
            }
        }
    }

    std::map<std::string, uint64_t> holders(uint64_t assetIndex) {
        std::map<std::string, uint64_t> result;
        for (const AssetHolder& holder: db->getAssetHolders(assetIndex)) result[holder.address] = holder.count;
        return result;
    }
};

///////////////////////////////////////////////////////////////////////////////
// 1. An issuance that sends to its last output and leaves change
///////////////////////////////////////////////////////////////////////////////

TEST_F(StallingTransaction, IssuanceWithChangeAfterSendingToTheLastOutput) {
    everyNode([&](unsigned int height) {
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        FakeDigiByteCore::addInput(tx, SPENT, 0);
        FakeDigiByteCore::addOutput(tx, "dgb1qfirst", 0.0001);
        FakeDigiByteCore::addOpReturn(tx, issuance(10, {{2, 3}}));
        FakeDigiByteCore::addOutput(tx, "dgb1qlast", 0.0001);

        auto decoded = process(tx, height);
        ASSERT_TRUE(decoded);
        EXPECT_TRUE(decoded->isIssuance());
        ASSERT_EQ(decoded->getOutput(2).assets.size(), 1u); //the 3 sent and the 7 change in one entry
        EXPECT_EQ(decoded->getOutput(2).assets[0].getCount(), 10u);
        EXPECT_EQ(holders(decoded->getIssuedAsset().getAssetIndex()),
                  (std::map<std::string, uint64_t>{{"dgb1qlast", 10}}));
    });
}

TEST_F(StallingTransaction, IssuanceSplitWithChangeOnTheLastOutput) {
    everyNode([&](unsigned int height) {
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        FakeDigiByteCore::addInput(tx, SPENT, 0);
        FakeDigiByteCore::addOutput(tx, "dgb1qfirst", 0.0001);
        FakeDigiByteCore::addOpReturn(tx, issuance(10, {{0, 3}, {2, 4}}));
        FakeDigiByteCore::addOutput(tx, "dgb1qlast", 0.0001);

        auto decoded = process(tx, height);
        ASSERT_TRUE(decoded);
        EXPECT_TRUE(decoded->isIssuance());
        EXPECT_EQ(holders(decoded->getIssuedAsset().getAssetIndex()),
                  (std::map<std::string, uint64_t>{{"dgb1qfirst", 3}, {"dgb1qlast", 7}}));
    });
}

///////////////////////////////////////////////////////////////////////////////
// 2. A first input spending an output without exactly one address
///////////////////////////////////////////////////////////////////////////////

TEST_F(StallingTransaction, IssuanceFromAnOutputWithNoAddressHasNoIssuer) {
    for (unsigned int odd: {0u, 1u}) { //nonstandard, bare multisig
        for (uint8_t flags: {UNLOCKED, LOCKED}) {
            SCOPED_TRACE("input " + std::to_string(odd) + " flags " + std::to_string(flags));
            everyNode([&](unsigned int height) {
                Json::Value tx = FakeDigiByteCore::transaction(TXID);
                FakeDigiByteCore::addInput(tx, ODD, odd);
                FakeDigiByteCore::addOutput(tx, "dgb1qfirst", 0.0001);
                FakeDigiByteCore::addOpReturn(tx, issuance(10, {}, flags));
                FakeDigiByteCore::addOutput(tx, "dgb1qlast", 0.0001);

                auto decoded = process(tx, height);
                ASSERT_TRUE(decoded);
                EXPECT_TRUE(decoded->isIssuance());
                EXPECT_EQ(decoded->getIssuedAsset().getIssuer().getAddress(), (odd == 0) ? "" : FIRST_KEY);
                EXPECT_EQ(holders(decoded->getIssuedAsset().getAssetIndex()),
                          (std::map<std::string, uint64_t>{{"dgb1qlast", 10}}));
            });
        }
    }
}

//the control: from an ordinary output the issuer is that output's address
TEST_F(StallingTransaction, IssuanceFromAnOrdinaryOutputStillHasItsIssuer) {
    everyNode([&](unsigned int height) {
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        FakeDigiByteCore::addInput(tx, SPENT, 0);
        FakeDigiByteCore::addOutput(tx, "dgb1qfirst", 0.0001);
        FakeDigiByteCore::addOpReturn(tx, issuance(10, {}));
        FakeDigiByteCore::addOutput(tx, "dgb1qlast", 0.0001);

        auto decoded = process(tx, height);
        ASSERT_TRUE(decoded);
        EXPECT_TRUE(decoded->isIssuance());
        EXPECT_EQ(decoded->getIssuedAsset().getIssuer().getAddress(), SENDER);
    });
}

TEST_F(StallingTransaction, ExchangeRateFromAnOutputWithNoAddressIsIgnored) {
    for (unsigned int odd: {0u, 1u}) {
        SCOPED_TRACE("input " + std::to_string(odd));
        everyNode([&](unsigned int height) {
            Json::Value tx = FakeDigiByteCore::transaction(TXID);
            FakeDigiByteCore::addInput(tx, ODD, odd);
            FakeDigiByteCore::addOpReturn(tx, exchangeRate());
            FakeDigiByteCore::addOutput(tx, RATES, 0.0001);

            auto decoded = process(tx, height);
            ASSERT_TRUE(decoded);
            EXPECT_FALSE(decoded->isExchangeTransaction());
        });
    }
}

TEST_F(StallingTransaction, ExchangeRateFromItsOwnAddressStillCounts) {
    everyNode([&](unsigned int height) {
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        FakeDigiByteCore::addInput(tx, SPENT, 2);
        FakeDigiByteCore::addOpReturn(tx, exchangeRate());
        FakeDigiByteCore::addOutput(tx, RATES, 0.0001);

        auto decoded = process(tx, height);
        ASSERT_TRUE(decoded);
        EXPECT_TRUE(decoded->isExchangeTransaction());
    });
}

TEST_F(StallingTransaction, KycFromAnOutputWithNoAddressIsIgnored) {
    for (unsigned int odd: {0u, 1u}) {
        SCOPED_TRACE("input " + std::to_string(odd));
        everyNode([&](unsigned int height) {
            Json::Value tx = FakeDigiByteCore::transaction(TXID);
            FakeDigiByteCore::addInput(tx, ODD, odd);
            FakeDigiByteCore::addOutput(tx, "dgb1qcustomer", 0.000006);
            FakeDigiByteCore::addOpReturn(tx, kycVerify());
            FakeDigiByteCore::addOutput(tx, "dgb1qchange", 0.0001);

            auto decoded = process(tx, height);
            ASSERT_TRUE(decoded);
            EXPECT_FALSE(decoded->isKYCTransaction());
        });
    }
}

TEST_F(StallingTransaction, KycFromTheVerifierStillCounts) {
    everyNode([&](unsigned int height) {
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        FakeDigiByteCore::addInput(tx, SPENT, 1);
        FakeDigiByteCore::addOutput(tx, "dgb1qcustomer", 0.000006);
        FakeDigiByteCore::addOpReturn(tx, kycVerify());
        FakeDigiByteCore::addOutput(tx, "dgb1qchange", 0.0001);

        auto decoded = process(tx, height);
        ASSERT_TRUE(decoded);
        EXPECT_TRUE(decoded->isKYCIssuance());
        EXPECT_EQ(decoded->getKYC().getAddress(), "dgb1qcustomer");
    });
}

//Any transaction that spends such an output and carries an OP_RETURN, on a node that keeps non-asset
//history: the input lookup threw before any decoder ran.
TEST_F(StallingTransaction, SpendingAnOutputWithNoAddressIsAnOrdinarySpend) {
    for (unsigned int odd: {0u, 1u}) {
        SCOPED_TRACE("input " + std::to_string(odd));
        everyNode([&](unsigned int height) {
            Json::Value tx = FakeDigiByteCore::transaction(TXID);
            FakeDigiByteCore::addInput(tx, ODD, odd);
            FakeDigiByteCore::addOutput(tx, "dgb1qfirst", 0.0001);
            FakeDigiByteCore::addOpReturn(tx, "6a0401020304");

            auto decoded = process(tx, height);
            ASSERT_TRUE(decoded);
            EXPECT_TRUE(decoded->isStandardTransaction());
        });
    }
}

//The keys of a bare multisig are read from the asm DigiByte Core sends.  Short or unreadable, it read
//past the end and crashed the node
TEST_F(StallingTransaction, IncompleteMultisigAsmIsRead) {
    const std::vector<std::pair<std::string, std::vector<std::string>>> cases = {
            {"", {}},
            {"1", {}},
            {"1 OP_CHECKMULTISIG", {}},
            {"one " + FIRST_KEY + " two OP_CHECKMULTISIG", {}},
            {"1 " + FIRST_KEY + " 9 OP_CHECKMULTISIG", {FIRST_KEY}}, //claims more keys than it has
            {"1 " + FIRST_KEY + " " + SECOND_KEY + " 2 OP_CHECKMULTISIG", {FIRST_KEY, SECOND_KEY}}};
    for (size_t i = 0; i < cases.size(); i++) {
        SCOPED_TRACE("asm \"" + cases[i].first + "\"");
        const std::string txid = std::string(63, 'd') + std::to_string(i);
        Json::Value tx = FakeDigiByteCore::transaction(txid);
        FakeDigiByteCore::addInput(tx, SPENT, 0);
        addScript(tx, "multisig");
        tx["vout"][0]["scriptPubKey"]["asm"] = cases[i].first;
        fake->addTransaction(tx);

        getrawtransaction_t read = core->getRawTransaction(txid);
        ASSERT_EQ(read.vout.size(), 1u);
        EXPECT_EQ(read.vout[0].scriptPubKey.addresses, cases[i].second);
    }
}

///////////////////////////////////////////////////////////////////////////////
// 3. A coinbase shaped like an issuance, an exchange rate or a KYC record
///////////////////////////////////////////////////////////////////////////////

TEST_F(StallingTransaction, CoinbaseIsNeverAnIssuance) {
    for (uint8_t flags: {UNLOCKED, LOCKED}) {
        SCOPED_TRACE("flags " + std::to_string(flags));
        everyNode([&](unsigned int height) {
            Json::Value tx = FakeDigiByteCore::transaction(TXID);
            addCoinbase(tx);
            FakeDigiByteCore::addOutput(tx, "dgb1qminer", 72.0);
            FakeDigiByteCore::addOpReturn(tx, issuance(10, {}, flags));
            FakeDigiByteCore::addOutput(tx, "dgb1qlast", 0.0001);

            auto decoded = process(tx, height);
            ASSERT_TRUE(decoded);
            EXPECT_FALSE(decoded->isIssuance());
            for (unsigned int i = 0; i < decoded->getOutputCount(); i++) {
                EXPECT_TRUE(decoded->getOutput(i).assets.empty()) << "output " << i;
            }
        });
    }
}

TEST_F(StallingTransaction, CoinbaseIsNeverAnExchangeRate) {
    everyNode([&](unsigned int height) {
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        addCoinbase(tx);
        FakeDigiByteCore::addOpReturn(tx, exchangeRate());
        FakeDigiByteCore::addOutput(tx, RATES, 72.0);

        auto decoded = process(tx, height);
        ASSERT_TRUE(decoded);
        EXPECT_FALSE(decoded->isExchangeTransaction());
    });
}

TEST_F(StallingTransaction, CoinbaseIsNeverAKycRecord) {
    everyNode([&](unsigned int height) {
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        addCoinbase(tx);
        FakeDigiByteCore::addOutput(tx, "dgb1qcustomer", 0.000006);
        FakeDigiByteCore::addOpReturn(tx, kycVerify());
        FakeDigiByteCore::addOutput(tx, "dgb1qminer", 72.0);

        auto decoded = process(tx, height);
        ASSERT_TRUE(decoded);
        EXPECT_FALSE(decoded->isKYCTransaction());
    });
}

///////////////////////////////////////////////////////////////////////////////
// 4. More than 65,536 outputs
///////////////////////////////////////////////////////////////////////////////

//The change lands on output 65,539.  Its number was kept in 16 bits, so it was stored as output 3.
TEST_F(StallingTransaction, OutputsPast65535KeepTheirOwnNumber) {
    const unsigned int outputs = 65540;
    const unsigned int last = outputs - 1;
    for (bool pruned: {true, false}) {
        SCOPED_TRACE(pruned ? "pruned" : "keeps history");
        freshDatabase(pruned);
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        FakeDigiByteCore::addInput(tx, SPENT, 0);
        FakeDigiByteCore::addOutput(tx, "dgb1qfirst", 0.0001);
        FakeDigiByteCore::addOpReturn(tx, issuance(10, {{0, 3}}));
        for (unsigned int i = 2; i < outputs; i++) FakeDigiByteCore::addOutput(tx, "dgb1qmany", 0.00001);

        auto decoded = process(tx, HEIGHTS[1]);
        ASSERT_TRUE(decoded);
        EXPECT_TRUE(decoded->isIssuance());
        EXPECT_EQ(decoded->getOutput(last).vout, last);

        AssetUTXO change = db->getAssetUTXO(TXID, last);
        ASSERT_EQ(change.assets.size(), 1u);
        EXPECT_EQ(change.assets[0].getCount(), 7u);
        EXPECT_TRUE(db->getAssetUTXO(TXID, last - 65536).assets.empty()); //where the wrapped number pointed
    }
}

///////////////////////////////////////////////////////////////////////////////
// 5. Servers that do not answer
///////////////////////////////////////////////////////////////////////////////

//Every issuance asks the pool for its bad asset list.  A server that can't be reached must not fail the block.
TEST_F(StallingTransaction, IssuanceWhileThePoolServerIsUnreachable) {
#ifdef _WIN32
    _putenv_s("https_proxy", "http://127.0.0.1:9");
#else
    setenv("https_proxy", "http://127.0.0.1:9", 1);
#endif
    freshDatabase(true);
    Json::Value tx = FakeDigiByteCore::transaction(TXID);
    FakeDigiByteCore::addInput(tx, SPENT, 0);
    FakeDigiByteCore::addOutput(tx, "dgb1qfirst", 0.0001);
    FakeDigiByteCore::addOpReturn(tx, issuance(10, {}));
    FakeDigiByteCore::addOutput(tx, "dgb1qlast", 0.0001);
    auto decoded = process(tx, HEIGHTS[1]);
#ifdef _WIN32
    _putenv_s("https_proxy", "");
#else
    unsetenv("https_proxy");
#endif
    ASSERT_TRUE(decoded);
    EXPECT_TRUE(decoded->isIssuance());
}

//The fake answers getnetworkinfo with an error, as a node that is starting does.
TEST_F(StallingTransaction, NodeVersionIsUnknownWhenTheNodeAnswersWithAnError) {
    int version = -1;
    EXPECT_NO_THROW(version = core->getNodeVersion());
    EXPECT_EQ(version, 0);
}
