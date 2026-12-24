// MalformedChainDataTest.cpp - OP_RETURN data anyone can put on chain must never make the
// header decoder throw. An exception there escaped DigiByteTransaction's constructor and the
// chain analyzer retried that block forever, so one cheap transaction stalled every node.

#include "DigiAsset.h"
#include "gtest/gtest.h"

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
