// MalformedChainDataTest.cpp - OP_RETURN data anyone can put on chain must never make the
// header decoder throw. An exception there escaped DigiByteTransaction's constructor and the
// chain analyzer retried that block forever, so one cheap transaction stalled every node.

#include "AppMain.h"
#include "Database.h"
#include "DigiAsset.h"
#include "DigiAssetConstants.h"
#include "DigiByteTransaction.h"
#include "FakeDigiByteCore.h"
#include "RPC/MethodList.h"
#include "gtest/gtest.h"
#include <cstdio>
#include <memory>

namespace {
    getrawtransaction_t txWithOpReturn(const std::string& scriptHex) {
        getrawtransaction_t tx{};
        tx.version = 1;
        vout_t out{};
        out.n = 0;
        out.valueS = 0;
        out.scriptPubKey.type = "nulldata";
        out.scriptPubKey.hex = scriptHex;
        tx.vout.push_back(out);
        return tx;
    }

    void decodeHeader(const std::string& scriptHex, unsigned char& version, unsigned char& opcode) {
        BitIO dataStream;
        DigiAsset::decodeAssetTxHeader(txWithOpReturn(scriptHex), version, opcode, dataStream);
    }
}

// A 1 byte push followed by filler: long enough to pass the length check, too short to hold the
// 2 byte "DA" marker. getBits(16) ran off the end and threw.
TEST(MalformedChainData, OneBytePushIsNotAnAsset) {
    unsigned char version = 9, opcode = 9;
    EXPECT_NO_THROW(decodeHeader("6a0144515151", version, opcode));
    EXPECT_EQ(opcode, 0);
    EXPECT_EQ(version, 0);
}

// The marker fits but version/opcode do not.
TEST(MalformedChainData, MarkerWithoutOpcodeIsNotAnAsset) {
    unsigned char version = 9, opcode = 9;
    EXPECT_NO_THROW(decodeHeader("6a034441035151", version, opcode));
    EXPECT_EQ(opcode, 0);
}

// OP_RESERVED (0x50) where the push opcode belongs: getBitcoinDataHeader throws on it.
TEST(MalformedChainData, ReservedOpcodeIsNotAnAsset) {
    unsigned char version = 9, opcode = 9;
    EXPECT_NO_THROW(decodeHeader("6a5044410315000000", version, opcode));
    EXPECT_EQ(opcode, 0);
}

// A push claiming more bytes than the script holds.
TEST(MalformedChainData, OverlongPushIsNotAnAsset) {
    unsigned char version = 9, opcode = 9;
    EXPECT_NO_THROW(decodeHeader("6a4c" "ff" "4441031500", version, opcode));
    EXPECT_EQ(opcode, 0);
}

// The guard must not change how a well formed header decodes.
TEST(MalformedChainData, WellFormedHeaderStillDecodes) {
    unsigned char version = 0, opcode = 0;
    decodeHeader("6a06" "4441" "03" "15" "0000", version, opcode);
    EXPECT_EQ(version, 3);
    EXPECT_EQ(opcode, 0x15);
}

///////////////////////////////////////////////////////////////////////////////
// Rules in an issuance that point outside the transaction, or at an output with no address.
// Reading them was undefined behaviour: a crash on that block at every restart.
///////////////////////////////////////////////////////////////////////////////

namespace {
    //vout 0 has an address, vout 1 is an OP_RETURN and has none
    void decodeRule(unsigned int ruleCode, const std::vector<uint64_t>& values, unsigned char leadByte = 0) {
        getrawtransaction_t tx = txWithOpReturn("6a");
        vout_t payment{};
        payment.valueS = 10000;
        payment.scriptPubKey.addresses = {"dgb1qsomeone"};
        tx.vout.insert(tx.vout.begin(), payment);

        BitIO data;
        data.appendBits(ruleCode, 4);
        if (leadByte != 0) data.appendBits(leadByte, 8);
        for (uint64_t value: values) {
            BitIO number = BitIO::makeFixedPrecision(value);
            data.appendBits(number);
        }
        data.appendBits(0, 64); //so a missing check is not hidden by running out of data
        data.movePositionToBeginning();
        DigiAssetRules(tx, data, "", 4);
    }
} // namespace

TEST(MalformedChainData, ApprovalOutsideTheTransactionIsInvalid) {
    EXPECT_THROW(decodeRule(0, {1, 2 + 1, 1}), std::out_of_range); //output 2 of 0-1
    EXPECT_THROW(decodeRule(0, {1, 1 + 1, 1}), std::out_of_range); //no address
}

TEST(MalformedChainData, RoyaltyOutsideTheTransactionIsInvalid) {
    EXPECT_THROW(decodeRule(1, {0, 3}), std::out_of_range);
    EXPECT_THROW(decodeRule(1, {1, 1}), std::out_of_range);          //no address
    EXPECT_THROW(decodeRule(1, {4294967295, 2}), std::out_of_range); //start + length wraps 32 bits
}

TEST(MalformedChainData, RoyaltyCurrencyOutsideTheListIsInvalid) {
    EXPECT_THROW(decodeRule(9, {}, 0x80 | DigiAssetConstants::standardExchangeRatesCount), std::out_of_range);
    EXPECT_THROW(decodeRule(9, {}, 0xff), std::out_of_range);
    EXPECT_THROW(decodeRule(9, {5}), std::out_of_range); //custom currency at output 5
}

TEST(MalformedChainData, VoteOutsideTheTransactionIsInvalid) {
    EXPECT_THROW(decodeRule(4, {0, 1 + 1}, 2), std::out_of_range); //2 options from output 1
    EXPECT_THROW(decodeRule(4, {0, 1 + 1}, 1), std::out_of_range); //no address
    EXPECT_THROW(decodeRule(4, {0, 0}, 127), std::out_of_range);   //more than the standard list
}

///////////////////////////////////////////////////////////////////////////////
// The same through DigiByteTransaction's constructor, where an escaping exception stalled the node
///////////////////////////////////////////////////////////////////////////////

class MalformedTransaction : public ::testing::Test {
protected:
    const std::string DB_PATH = "../tests/testFiles/_malformed_test.db";
    const std::string TXID = std::string(64, 'a');
    const std::string SPENT = std::string(64, 'b');
    std::unique_ptr<FakeDigiByteCore> fake;
    std::unique_ptr<DigiByteCore> core;
    std::unique_ptr<Database> db;

    void removeDatabase() {
        for (const char* end: {"", "-wal", "-shm"}) std::remove((DB_PATH + end).c_str());
    }
    void SetUp() override {
        removeDatabase();
        fake.reset(new FakeDigiByteCore("_malformedCore.cfg"));
        core = fake->connect();
        db.reset(new Database(DB_PATH));
        AppMain::GetInstance()->reset();
        AppMain::GetInstance()->setDatabase(db.get());
        AppMain::GetInstance()->setDigiByteCore(core.get());
        AssetUTXO coin;
        coin.txid = SPENT;
        coin.vout = 0;
        coin.address = "dgb1qsender";
        coin.digibyte = 100000;
        db->createUTXO(coin, 1000, false);
    }
    void TearDown() override {
        AppMain::GetInstance()->reset();
        db.reset();
        core.reset();
        fake.reset();
        removeDatabase();
    }

    //the OP_RETURN's position decides which decoder looks at it first
    void expectNotAnAsset(const std::string& opReturn, unsigned int position, unsigned int outputs,
                          bool signedInput = true) {
        SCOPED_TRACE(opReturn + " at output " + std::to_string(position));
        Json::Value tx = FakeDigiByteCore::transaction(TXID);
        FakeDigiByteCore::addInput(tx, SPENT, 0, signedInput);
        for (unsigned int i = 0; i < outputs; i++) {
            if (i == position) FakeDigiByteCore::addOpReturn(tx, opReturn);
            else FakeDigiByteCore::addOutput(tx, "dgb1qout" + std::to_string(i), 0.000006); //600 sats, as KYC needs
        }
        fake->addTransaction(tx);
        try {
            DigiByteTransaction decoded(TXID, 24000000);
            EXPECT_FALSE(decoded.isIssuance());
            EXPECT_FALSE(decoded.isTransfer(true));
            EXPECT_FALSE(decoded.isKYCTransaction());
            EXPECT_FALSE(decoded.isExchangeTransaction());
            for (unsigned int i = 0; i < decoded.getOutputCount(); i++) {
                EXPECT_TRUE(decoded.getOutput(i).assets.empty());
            }
        } catch (const std::exception& e) {
            ADD_FAILURE() << "would stall the node: " << e.what();
        }
    }
};

TEST_F(MalformedTransaction, UnreadableHeaderDoesNotStallAnyDecoder) {
    for (const char* opReturn: {"6a0144515151", "6a5044410315000000", "6a4cff4441031500"}) {
        expectNotAnAsset(opReturn, 0, 2); //exchange rate layout
        expectNotAnAsset(opReturn, 1, 3); //KYC layout
    }
}

//issues 1 unit, then a range instruction that stops before its amount
TEST_F(MalformedTransaction, IssuanceWithATruncatedTransferIsNotAnIssuance) {
    expectNotAnAsset("6a07" "4441" "03" "05" "01" "40" "10", 1, 3);
}

//an unlocked asset's id comes from the input's signature, and this input has none
TEST_F(MalformedTransaction, IssuanceFromAnUnsignedInputIsNotAnIssuance) {
    expectNotAnAsset("6a06" "4441" "03" "05" "01" "00", 1, 3, false);
}

//a modulo by zero is a hardware fault no catch handles: one RPC call ended the node
TEST_F(MalformedTransaction, RandomNumberOutOfZeroIsRefused) {
    for (unsigned int height = 2; height <= 30; height++) {
        db->insertBlock(height, FakeDigiByteCore::blockHash(height), 1400000000 + height, 0, 1.0);
    }
    Json::Value params = Json::arrayValue;
    params.append(20u);
    params.append(0u);
    EXPECT_THROW(RPC::methods["getrandom"](params), DigiByteException);
    params[1] = 10u;
    EXPECT_NO_THROW(RPC::methods["getrandom"](params));
}
