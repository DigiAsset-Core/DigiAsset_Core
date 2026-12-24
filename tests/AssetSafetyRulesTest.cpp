// AssetSafetyRulesTest.cpp - the transfer rules that start at ASSET_SAFETY_RULES_HEIGHT.
// Each case is run just below the height (where decoding must stay exactly as it always was,
// so already indexed history cannot change) and at the height (where the hole is closed).

#include "DigiAsset.h"
#include "DigiAssetConstants.h"
#include "DigiByteTransaction.h"
#include "gtest/gtest.h"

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
