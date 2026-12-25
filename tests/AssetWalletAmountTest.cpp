//
// Amounts given to the wallet RPCs(sendasset, burnasset, issueasset ...) must become exactly the
// number of units asked for, or be refused.  A wrong count here is really sent.
//

#include "AssetWallet.h"
#include "gtest/gtest.h"
#include <jsoncpp/json/value.h>
#include <limits>
#include <random>
#include <string>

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

//a double can not hold this many digits: 123456789.1234567 used to send 3 units too many
TEST(ParseAssetAmount, NumberTooLongToBeExactIsRefused) {
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(123456789.1234567), 7));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(1801439850.9481983), 7));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(1801439850.5), 7)); //same double as 1801439850.5000001
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(9007199254740993.0), 0));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(1e300), 0));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(std::numeric_limits<double>::infinity()), 0));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(std::numeric_limits<double>::quiet_NaN()), 0));

    //the same amounts are fine as strings
    EXPECT_EQ(parseAssetAmount(Json::Value("123456789.1234567"), 7), 1234567891234567u);
    EXPECT_EQ(parseAssetAmount(Json::Value("1801439850.5"), 7), 18014398505000000u);
    EXPECT_EQ(parseAssetAmount(Json::Value("9007199254740993"), 0), 9007199254740993u);
}

//0.1 + 0.2 is not 0.3, and it is not for the wallet to decide that it was meant to be
TEST(ParseAssetAmount, InexactNumberIsRefused) {
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(0.1 + 0.2), 1));
    EXPECT_ANY_THROW(parseAssetAmount(Json::Value(0.1 + 0.2), 7));
}

//every number of up to 15 digits must give exactly the units its text does
TEST(ParseAssetAmount, NumberMatchesStringUpTo15Digits) {
    std::mt19937_64 random(20261225);
    for (uint8_t decimals = 0; decimals <= 7; decimals++) {
        uint64_t limit = 1;
        for (int digits = 1; digits <= 15; digits++) {
            limit *= 10;
            for (int i = 0; i < 2000; i++) {
                //include the largest of each length, the rest at random
                uint64_t units = (i == 0) ? limit - 1 : (random() % (limit - 1)) + 1;
                std::string text = std::to_string(units);
                if (text.length() <= decimals) text.insert(0, decimals + 1 - text.length(), '0');
                if (decimals > 0) text.insert(text.length() - decimals, ".");
                ASSERT_EQ(parseAssetAmount(Json::Value(std::stod(text)), decimals), units) << text;
                ASSERT_EQ(parseAssetAmount(Json::Value(text), decimals), units) << text;
            }
        }
    }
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
