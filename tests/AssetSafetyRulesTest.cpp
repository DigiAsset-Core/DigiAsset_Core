// AssetSafetyRulesTest.cpp - the transfer rules that start at ASSET_SAFETY_RULES_HEIGHT.
// Each case is run just below the height (where decoding must stay exactly as it always was,
// so already indexed history cannot change) and at the height (where the hole is closed).

#include "AppMain.h"
#include "Database.h"
#include "DigiAsset.h"
#include "DigiAssetConstants.h"
#include "DigiByteTransaction.h"
#include "gtest/gtest.h"
#include <cstdio>
#include <limits>

using namespace std;

namespace {
    const unsigned int BEFORE = DigiAssetConstants::ASSET_SAFETY_RULES_HEIGHT - 1;
    const unsigned int FROM = DigiAssetConstants::ASSET_SAFETY_RULES_HEIGHT;

    DigiAsset makeAsset(uint64_t count) {
        DigiAsset a("", count, 0, true, DigiAsset::AGGREGABLE); //no rules
        a.setAssetIndex(42);
        return a;
    }

    uint64_t countOn(const AssetUTXO& utxo) {
        uint64_t total = 0;
        for (const DigiAsset& a: utxo.assets) total += a.getCount();
        return total;
    }
}

// Reaches into DigiByteTransaction (friend) to run decodeAssetTransfer on hand-built data.
class AssetSafetyRulesHarness {
public:
    DigiByteTransaction tx;

    AssetSafetyRulesHarness(unsigned int height, uint64_t inputCount, size_t outputs) {
        AssetUTXO in;
        in.txid = "aa";
        in.vout = 0;
        in.address = "dgb1qsender";
        in.digibyte = 600;
        in.assets = {makeAsset(inputCount)};
        tx._inputs.push_back(in);
        for (size_t i = 0; i < outputs; i++) tx.addOutputForTesting("dgb1qout" + to_string(i), 600);
        tx._assetTransactionVersion = 3;
        tx.setHeightForTesting(height);
    }

    void decode(BitIO data) {
        data.movePositionToBeginning();
        tx.decodeAssetTransfer(data, tx._inputs, DigiByteTransaction::DIGIASSET_TRANSFER);
    }

    const vector<AssetUTXO>& outputs() const { return tx._outputs; }
};

namespace {
    //(1 + 1) * 9223372036860000000 wraps to 10448384, which is all the inputs had to cover.
    const uint64_t HUGE_AMOUNT = 9223372036860000000ULL;
    const uint64_t WRAPPED_TOTAL = 10448384;

    //skip(1) range(1) percent(1) output(13 if range, else 5) then a fixed precision amount
    BitIO instruction(bool range, uint16_t output, uint64_t amount) {
        BitIO data;
        data.appendBits(0, 1);
        data.appendBits(range ? 1 : 0, 1);
        data.appendBits(0, 1);
        data.appendBits(output, range ? 13 : 5);
        if (amount == HUGE_AMOUNT) {
            //makeFixedPrecision refuses anything past 2^54, but the chain can carry it: the 6 byte
            //form is a 3 bit length (5 = 6 bytes), 42 bit mantissa and 3 bit power of ten.
            data.appendBits(5, 3);
            data.appendBits(922337203686ULL, 42);
            data.appendBits(7, 3);
        } else {
            BitIO fp = BitIO::makeFixedPrecision(amount);
            data.appendBits(fp);
        }
        return data;
    }
}

//The range-overflow rule is not gated: it was exploited on mainnet before ASSET_SAFETY_RULES_HEIGHT.
TEST(AssetSafetyRules, RangeOverflowIsInvalidBeforeTheHeightToo) {
    AssetSafetyRulesHarness h(BEFORE, WRAPPED_TOTAL, 2);
    h.decode(instruction(true, 1, HUGE_AMOUNT));
    EXPECT_EQ(countOn(h.outputs()[0]), 0u);
    EXPECT_EQ(countOn(h.outputs()[1]), WRAPPED_TOTAL);
}

//The mainnet exploit: 17,979,282,722,913,793 to outputs 0..1025 wrapped to a total of 2.
TEST(AssetSafetyRules, MainnetRangeOverflowIsInvalid) {
    const uint64_t amount = 17979282722913793ULL;
    EXPECT_EQ(static_cast<uint64_t>(1026) * amount, 2u); //what the old arithmetic took from the inputs
    AssetSafetyRulesHarness h(DigiAssetConstants::RANGE_OVERFLOW_REPAIR_HEIGHT, 2, 1027);
    h.decode(instruction(true, 1025, amount));
    for (size_t i = 0; i < 1026; i++) ASSERT_EQ(countOn(h.outputs()[i]), 0u) << "output " << i;
    EXPECT_EQ(countOn(h.outputs()[1026]), 2u); //the 2 real units go back to change
}

TEST(AssetSafetyRules, RangeOverflowIsInvalidFromTheHeight) {
    AssetSafetyRulesHarness h(FROM, WRAPPED_TOTAL, 2);
    h.decode(instruction(true, 1, HUGE_AMOUNT));
    //invalid instruction: nothing sent, everything back to change (the last output)
    EXPECT_EQ(countOn(h.outputs()[0]), 0u);
    EXPECT_EQ(countOn(h.outputs()[1]), WRAPPED_TOTAL);
}

TEST(AssetSafetyRules, NormalRangeUnchangedFromTheHeight) {
    AssetSafetyRulesHarness h(FROM, 100, 3);
    h.decode(instruction(true, 1, 30)); //30 to each of outputs 0 and 1
    EXPECT_EQ(countOn(h.outputs()[0]), 30u);
    EXPECT_EQ(countOn(h.outputs()[1]), 30u);
    EXPECT_EQ(countOn(h.outputs()[2]), 40u); //change
}

TEST(AssetSafetyRules, TruncatedInstructionEscapedBeforeTheHeight) {
    AssetSafetyRulesHarness h(BEFORE, 100, 2);
    BitIO data = instruction(false, 0, 30);
    data.appendBits(0, 8); //a stray byte: an instruction header with no amount after it
    //the old behaviour: the read error escapes (decodeAssetTX then kept output 0's 30 assets
    //and skipped the rule checks)
    EXPECT_THROW(h.decode(data), std::out_of_range);
}

TEST(AssetSafetyRules, TruncatedInstructionIsInvalidFromTheHeight) {
    AssetSafetyRulesHarness h(FROM, 100, 2);
    BitIO data = instruction(false, 0, 30);
    data.appendBits(0, 8);
    EXPECT_NO_THROW(h.decode(data));
    EXPECT_EQ(countOn(h.outputs()[0]), 0u);
    EXPECT_EQ(countOn(h.outputs()[1]), 100u); //all to change, where the rules are checked
}

TEST(AssetSafetyRules, CompleteTransferUnchangedFromTheHeight) {
    AssetSafetyRulesHarness h(FROM, 100, 2);
    h.decode(instruction(false, 0, 30));
    EXPECT_EQ(countOn(h.outputs()[0]), 30u);
    EXPECT_EQ(countOn(h.outputs()[1]), 70u);
}

///////////////////////////////////////////////////////////////////////////////
// Royalty arithmetic
///////////////////////////////////////////////////////////////////////////////

//Prices come out of the database, so these need one.
class AssetSafetyRoyalty : public ::testing::Test {
protected:
    const string DB_PATH = "../tests/testFiles/_asset_safety_test.db";
    const string ARTIST = "dgb1qartist";
    const ExchangeRate CURRENCY{"dgb1qrates", 3, "TEST"};
    Database* db = nullptr;

    void removeDatabase() {
        for (const char* end: {"", "-wal", "-shm"}) remove((DB_PATH + end).c_str());
    }
    void SetUp() override {
        removeDatabase();
        db = new Database(DB_PATH);
        AppMain::GetInstance()->reset();
        AppMain::GetInstance()->setDatabase(db);
    }
    void TearDown() override {
        AppMain::GetInstance()->reset();
        delete db;
        removeDatabase();
    }

    //one unit to each recipient plus change, paying the artist the given sats
    bool passes(uint64_t royalty, const ExchangeRate& currency, size_t recipients, uint64_t paid, unsigned int height) {
        DigiAssetRules rules;
        rules.setRoyalties({Royalty{ARTIST, royalty}}, currency);
        DigiAsset asset(42, "La9T71BHHeX8fSAnmqnSUkREY3ekJPGiGnhjTW", "", KYC(), rules, 1, 1, recipients + 1);
        AssetUTXO in;
        in.address = "dgb1qsender";
        in.assets = {asset};
        DigiAsset one = asset;
        one.setCount(1);
        vector<AssetUTXO> outputs;
        for (size_t i = 0; i <= recipients; i++) {
            AssetUTXO out;
            out.address = (i == recipients) ? "dgb1qsender" : "dgb1qout" + to_string(i);
            out.assets = {one};
            outputs.push_back(out);
        }
        AssetUTXO payment;
        payment.address = ARTIST;
        payment.digibyte = paid;
        outputs.push_back(payment);
        try {
            asset.checkRulesPass({in}, outputs, height, 1756252800);
            return true;
        } catch (const DigiAsset::exceptionRuleFailed&) {
            return false;
        }
    }
};

//100 DGB to each of 19 recipients is 1,900 DGB, but the product wrapped and asked for 55.3
TEST_F(AssetSafetyRoyalty, ManyRecipientsCannotWrapTheRoyaltyDown) {
    const uint64_t royalty = 10000000000ULL;
    const uint64_t wrapped = static_cast<uint64_t>(19) * royalty * 100000000ULL / 100000000ULL;
    ASSERT_EQ(wrapped, 5532559262u);
    EXPECT_TRUE(passes(royalty, {}, 19, wrapped, BEFORE)); //indexed history must not change
    EXPECT_FALSE(passes(royalty, {}, 19, wrapped, FROM));
}

TEST_F(AssetSafetyRoyalty, OrdinaryRoyaltyIsUnchanged) {
    for (unsigned int height: {BEFORE, FROM}) {
        SCOPED_TRACE(height);
        EXPECT_TRUE(passes(10000000000ULL, {}, 3, 30000000000ULL, height));
        EXPECT_TRUE(passes(10000000000ULL, {}, 3, 30000000000ULL - 1, height)); //rounding allowance
        EXPECT_FALSE(passes(10000000000ULL, {}, 3, 30000000000ULL - 2, height));
    }
}

//a price that rounds to 0 wrapped the rounding allowance to 2^64-1, so every transfer destroyed the asset
TEST_F(AssetSafetyRoyalty, PriceOfZeroCanBePaid) {
    db->addExchangeRate(CURRENCY.address, CURRENCY.index, BEFORE - 1, 0.4);
    EXPECT_FALSE(passes(1000, CURRENCY, 1, 1000000, BEFORE));
    EXPECT_TRUE(passes(1000, CURRENCY, 1, 1000000, FROM));
}

//published rates are raw doubles from the chain
TEST_F(AssetSafetyRoyalty, UnusablePriceIsRefused) {
    const ExchangeRate negative{CURRENCY.address, 4, "TEST"};
    const ExchangeRate huge{CURRENCY.address, 5, "TEST"};
    db->addExchangeRate(negative.address, negative.index, FROM - 1, -5.0);
    db->addExchangeRate(huge.address, huge.index, FROM - 1, 1e30);
    //pay more than any figure the conversion could come out as, so only the refusal can fail them
    const uint64_t plenty = std::numeric_limits<int64_t>::max();
    EXPECT_FALSE(passes(1001, negative, 1, plenty, FROM));
    EXPECT_FALSE(passes(1001, huge, 1, plenty, FROM));
}
