//
// Amounts given to the wallet RPCs(sendasset, burnasset, issueasset ...) must become exactly the
// number of units asked for, or be refused.  A wrong count here is really sent.
//

#include "AssetWallet.h"
#include "gtest/gtest.h"
#include <jsoncpp/json/value.h>

using AssetWallet::parseAssetAmount;
using AssetWallet::satsToDecimal;

TEST(ParseAssetAmount, IntegerExact) {
    EXPECT_EQ(parseAssetAmount(Json::Value(5), 0), 5u);
    EXPECT_EQ(parseAssetAmount(Json::Value(5), 2), 500u);
    EXPECT_EQ(parseAssetAmount(Json::Value(1), 7), 10000000u);
}

TEST(ParseAssetAmount, StringDecimal) {
    EXPECT_EQ(parseAssetAmount(Json::Value("1.5"), 2), 150u);
    EXPECT_EQ(parseAssetAmount(Json::Value("0.01"), 2), 1u);
    EXPECT_EQ(parseAssetAmount(Json::Value("1234.5678"), 4), 12345678u);
    EXPECT_EQ(parseAssetAmount(Json::Value("0.0000015"), 7), 15u);
}

//to_string(double) keeps 6 decimals, so 0.0000015 was sent as 0.000002: 20 units, not 15
TEST(ParseAssetAmount, SevenDecimalNumberIsNotRounded) {
    EXPECT_EQ(parseAssetAmount(Json::Value(0.0000015), 7), 15u);
    EXPECT_EQ(parseAssetAmount(Json::Value(1.2345678), 7), 12345678u);
}

//a number is held to the asset's decimals the same as a string is, never quietly rounded to them
TEST(ParseAssetAmount, TooManyDecimalsThrows) {
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("0.001"), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(0.001), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(1.999), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(1.5), 0));
}

TEST(ParseAssetAmount, OrdinaryNumbersAreAccepted) {
    EXPECT_EQ(parseAssetAmount(Json::Value(0.1), 1), 1u);
    EXPECT_EQ(parseAssetAmount(Json::Value(0.29), 2), 29u);
    EXPECT_EQ(parseAssetAmount(Json::Value(1234.56), 2), 123456u);
    EXPECT_EQ(parseAssetAmount(Json::Value(5.0), 0), 5u);
}

TEST(ParseAssetAmount, ZeroOrNegativeThrows) {
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(0), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(-1), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(-0.5), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("0"), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("0.00"), 2));
}

TEST(ParseAssetAmount, InvalidStringThrows) {
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(""), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("abc"), 2));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("1.2.3"), 2));
}

//1844674407371 x 10^7 wraps to 448384, which looks like an ordinary amount
TEST(ParseAssetAmount, OverflowIsRefusedNotWrapped) {
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("1844674407371"), 7));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(static_cast<Json::Int64>(1844674407371LL)), 7));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("99999999999999999999999"), 0));
}

//2^54 - 1 is the most units an asset can have
TEST(ParseAssetAmount, LimitIsTheMostAnAssetCanHave) {
    EXPECT_EQ(parseAssetAmount(Json::Value("18014398509481983"), 0), 18014398509481983u);
    EXPECT_EQ(parseAssetAmount(Json::Value("1801439850.9481983"), 7), 18014398509481983u);
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("18014398509481984"), 0));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value("1801439850.9481984"), 7));
}

TEST(SatsToDecimal, KeepsEveryDigit) {
    EXPECT_EQ(satsToDecimal(1), "0.00000001");
    EXPECT_EQ(satsToDecimal(30000000), "0.30000000");
    EXPECT_EQ(satsToDecimal(2100000000000000000ULL), "21000000000.00000000");
}
