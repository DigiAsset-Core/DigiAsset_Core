//
// A coin can hold several assets.  Sending or burning one of them moves the others to the change
// address, and if that breaks one of their rules every node destroys every asset in the transaction.
// These run the real RPC methods against a stand in DigiByte Core, and check that such a transaction
// is refused before anything is built, while everything the rules allow is still sent.
//

#include "AppMain.h"
#include "AssetWallet.h"
#include "Database.h"
#include "DigiAsset.h"
#include "DigiAssetRules.h"
#include "DigiByteCore_Exception.h"
#include "FakeDigiByteCore.h"
#include "RPC/MethodList.h"
#include "gtest/gtest.h"
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace std;

namespace {
    const string DB_PATH = "../tests/testFiles/_assetwallet_send_test.db";
    const string CORE_CONFIG = "_assetWalletSendCore.cfg";
    const string WALLET = "dgb1qwalletcoin";
    const string CHANGE = "dgb1qnewchange";
    const string RECIPIENT = "dgb1qrecipient";
    const string ELSEWHERE = "dgb1qsomeoneelse";
    const unsigned int TIP = 24106276;
} // namespace

class AssetWalletSend : public ::testing::Test {
protected:
    unique_ptr<FakeDigiByteCore> fake;
    unique_ptr<DigiByteCore> core;
    unique_ptr<Database> db;
    uint64_t plain = 0; //index of an asset with no rules
    Json::Value coins = Json::arrayValue;

    static void removeDatabase() {
        for (const char* end: {"", "-wal", "-shm"}) remove((DB_PATH + end).c_str());
    }

    void SetUp() override {
        removeDatabase();
        fake.reset(new FakeDigiByteCore(CORE_CONFIG));
        core = fake->connect();
        db.reset(new Database(DB_PATH));
        AppMain::GetInstance()->reset();
        AppMain::GetInstance()->setDatabase(db.get());
        AppMain::GetInstance()->setDigiByteCore(core.get());
        db->insertBlock(TIP, FakeDigiByteCore::blockHash(TIP), 1756252800, 1, 1.0);
        plain = addAsset("La6ChqjmkfymGbEGoga85Gfb3Rwh62RE14rLbr", DigiAssetRules());

        fake->setReply("getrawchangeaddress", CHANGE);
        fake->setReply("lockunspent", true);
        fake->setReply("createrawtransaction", "raw");
        fake->setReply("fundrawtransaction", [] { Json::Value v; v["hex"] = "funded"; return v; }());
        fake->setReply("signrawtransactionwithwallet", [] { Json::Value v; v["hex"] = "signed"; v["complete"] = true; return v; }());
        fake->setReply("sendrawtransaction", "sent");
        fake->setReply("gettxout", Json::objectValue);
    }

    void TearDown() override {
        AppMain::GetInstance()->reset();
        db.reset();
        core.reset();
        fake.reset();
        removeDatabase();
    }

    uint64_t addAsset(const string& assetId, const DigiAssetRules& rules) {
        return db->addAsset(DigiAsset(1, assetId, "", KYC(), rules, 1000, 1000, 100));
    }
    uint64_t addRuled(const DigiAssetRules& rules) { return addAsset("La9T71BHHeX8fSAnmqnSUkREY3ekJPGiGnhjTW", rules); }

    ///Puts a confirmed coin holding these [index, count] in the wallet
    void addCoin(const vector<pair<uint64_t, uint64_t>>& assets, const string& address = WALLET) {
        AssetUTXO utxo;
        utxo.txid = string(63, 'a') + to_string(coins.size());
        utxo.vout = 0;
        utxo.address = address;
        utxo.digibyte = 600;
        for (const auto& asset: assets) utxo.assets.push_back(db->getAsset(asset.first, asset.second));
        db->createUTXO(utxo, TIP - 10, false);

        Json::Value coin = Json::objectValue;
        coin["txid"] = utxo.txid;
        coin["vout"] = utxo.vout;
        coin["address"] = address;
        coin["amount"] = 0.000006;
        coin["confirmations"] = 11;
        coin["spendable"] = true;
        coins.append(coin);
        fake->setReply("listunspent", coins);
        spendsFirst(0);
    }

    ///fundSignSend checks the signed transaction still starts with the coin it chose first
    void spendsFirst(unsigned int coin) {
        Json::Value decoded = Json::objectValue;
        Json::Value in = Json::objectValue;
        in["txid"] = coins[coin]["txid"];
        in["vout"] = coins[coin]["vout"];
        decoded["vin"].append(in);
        fake->setReply("decoderawtransaction", decoded);
    }

    static Json::Value options(const string& changeAddress, bool dryrun = false) {
        Json::Value result = Json::objectValue;
        if (!changeAddress.empty()) result["changeAddress"] = changeAddress;
        if (dryrun) result["dryrun"] = true;
        return result;
    }
    static void send(uint64_t asset, int amount, const Json::Value& options = Json::objectValue, const string& to = RECIPIENT) {
        Json::Value params = Json::arrayValue;
        params.append(to);
        params.append(static_cast<int>(asset));
        params.append(amount);
        params.append(options);
        RPC::Methods::sendasset(params);
    }
    static void burn(uint64_t asset, int amount, const Json::Value& options = Json::objectValue) {
        Json::Value params = Json::arrayValue;
        params.append(static_cast<int>(asset));
        params.append(amount);
        params.append(options);
        RPC::Methods::burnasset(params);
    }
    static void sendMany(uint64_t asset, int amount, const Json::Value& options = Json::objectValue) {
        Json::Value entry = Json::objectValue;
        entry["address"] = RECIPIENT;
        entry["asset"] = static_cast<int>(asset);
        entry["amount"] = amount;
        Json::Value sends = Json::arrayValue;
        sends.append(entry);
        Json::Value params = Json::arrayValue;
        params.append(sends);
        params.append(options);
        RPC::Methods::sendmanyassets(params);
    }

    ///@return the message it was refused with, having checked that nothing reached the wallet
    string refusal(const function<void()>& spend) {
        string message;
        try {
            spend();
            ADD_FAILURE() << "was not refused";
        } catch (const DigiByteException& e) {
            message = e.getMessage();
        }
        EXPECT_TRUE(fake->calls("createrawtransaction").empty());
        EXPECT_TRUE(fake->calls("sendrawtransaction").empty());
        return message;
    }
    void expectRuleRefusal(const string& rule, const function<void()>& spend) {
        string message = refusal(spend);
        EXPECT_NE(message.find("against its rules"), string::npos) << message;
        EXPECT_NE(message.find(rule), string::npos) << message;
    }
    void expectSent(const function<void()>& spend) {
        size_t before = fake->calls("sendrawtransaction").size();
        EXPECT_NO_THROW(spend());
        EXPECT_EQ(fake->calls("sendrawtransaction").size(), before + 1);
    }

    static DigiAssetRules royaltyRules(const ExchangeRate& currency = {}) {
        DigiAssetRules rules;
        rules.setRoyalties({{.address = ELSEWHERE, .amount = 10000000}}, currency);
        return rules;
    }
};

//the case that lost assets: 1 of an ordinary asset is sent, and a royalty asset shares its coin
TEST_F(AssetWalletSend, sharedCoinWithRoyaltyAssetIsRefused) {
    uint64_t ruled = addRuled(royaltyRules());
    addCoin({{plain, 5}, {ruled, 7}});

    string message = refusal([&] { send(plain, 1); });
    EXPECT_NE(message.find("La9T71BHHeX8fSAnmqnSUkREY3ekJPGiGnhjTW"), string::npos) << message;
    EXPECT_NE(message.find("Royalty"), string::npos) << message;
    EXPECT_NE(message.find("changeAddress to " + WALLET), string::npos) << message;
}

TEST_F(AssetWalletSend, everySpendingCommandIsCovered) {
    uint64_t ruled = addRuled(royaltyRules());
    addCoin({{plain, 5}, {ruled, 7}});
    expectRuleRefusal("Royalty", [&] { send(plain, 5); }); //no change of its own, only the other asset
    expectRuleRefusal("Royalty", [&] { sendMany(plain, 1); });
    expectRuleRefusal("Royalty", [&] { burn(plain, 1); });
    expectRuleRefusal("Royalty", [&] { burn(plain, 5); });
}

TEST_F(AssetWalletSend, dryRunReportsTheRefusal) {
    uint64_t ruled = addRuled(royaltyRules());
    addCoin({{plain, 5}, {ruled, 7}});
    expectRuleRefusal("Royalty", [&] { send(plain, 1, options("", true)); });
    expectRuleRefusal("Royalty", [&] { burn(plain, 1, options("", true)); });
}

TEST_F(AssetWalletSend, sharedCoinWithSignerAssetIsRefused) {
    DigiAssetRules rules;
    rules.setRequireSigners(1, {{.address = ELSEWHERE, .weight = 1}});
    addCoin({{plain, 5}, {addRuled(rules), 7}});
    expectRuleRefusal("Signers", [&] { send(plain, 1); });
}

TEST_F(AssetWalletSend, sharedCoinWithRequiredBurnAssetIsRefused) {
    DigiAssetRules rules;
    rules.setDeflationary(1);
    addCoin({{plain, 5}, {addRuled(rules), 7}});
    expectRuleRefusal("Deflation", [&] { send(plain, 1); });
}

TEST_F(AssetWalletSend, sharedCoinWithKycAssetIsRefused) {
    DigiAssetRules rules;
    rules.setRequireKYC();
    addCoin({{plain, 5}, {addRuled(rules), 7}});
    expectRuleRefusal("KYC", [&] { send(plain, 1); });
}

//a price that can not be worked out can not be shown to be paid
TEST_F(AssetWalletSend, royaltyInCurrencyWithNoRateIsRefused) {
    addCoin({{plain, 5}, {addRuled(royaltyRules({.address = ELSEWHERE, .index = 0, .name = "TEST"})), 7}});
    expectRuleRefusal("Unknown Exchange Rate", [&] { send(plain, 1); });
}

//still valid at the tip, but the next block is the first it could confirm in
TEST_F(AssetWalletSend, assetExpiringBeforeItCanConfirmIsRefused) {
    DigiAssetRules rules;
    rules.setExpiry(TIP);
    uint64_t ruled = addRuled(rules);
    addCoin({{ruled, 7}});
    expectRuleRefusal("Expiry", [&] { send(ruled, 1); });
}

TEST_F(AssetWalletSend, assetExpiringLaterIsSent) {
    DigiAssetRules rules;
    rules.setExpiry(TIP + 1);
    uint64_t ruled = addRuled(rules);
    addCoin({{ruled, 7}});
    expectSent([&] { send(ruled, 1); });
}

//KYC and vote rules depend on where it goes, so the asset being sent has to be checked too
TEST_F(AssetWalletSend, voteAssetGoesOnlyToVoteAddresses) {
    DigiAssetRules rules;
    rules.setVote({{.address = ELSEWHERE, .label = "yes"}}, DigiAssetRules::EXPIRE_NEVER, false);
    uint64_t ruled = addRuled(rules);
    addCoin({{ruled, 7}});
    expectRuleRefusal("Vote", [&] { send(ruled, 7); });                                       //not a vote address
    expectRuleRefusal("Vote", [&] { send(ruled, 1, Json::objectValue, ELSEWHERE); });         //its change is not
    expectSent([&] { send(ruled, 7, Json::objectValue, ELSEWHERE); });
    expectSent([&] { send(ruled, 1, options(WALLET), ELSEWHERE); });
}

//the way through given in the message has to work
TEST_F(AssetWalletSend, changeBackToTheSameAddressIsNotAMove) {
    uint64_t ruled = addRuled(royaltyRules());
    addCoin({{plain, 5}, {ruled, 7}});
    expectSent([&] { send(plain, 1, options(WALLET)); });
    expectSent([&] { sendMany(plain, 1, options(WALLET)); });
    expectSent([&] { burn(plain, 1, options(WALLET)); });
}

//no single change address leaves both coins where they are, so none is suggested
TEST_F(AssetWalletSend, noAddressIsSuggestedWhenOneIsNotEnough) {
    uint64_t ruled = addRuled(royaltyRules());
    addCoin({{plain, 5}, {ruled, 7}});
    addCoin({{plain, 5}, {ruled, 7}}, "dgb1qwalletcoin2");
    string message = refusal([&] { send(plain, 10); });
    EXPECT_NE(message.find("Royalty"), string::npos) << message;
    EXPECT_EQ(message.find("changeAddress"), string::npos) << message;
}

TEST_F(AssetWalletSend, assetsWithoutRulesAreSent) {
    uint64_t other = addRuled(DigiAssetRules());
    addCoin({{plain, 5}, {other, 7}});
    expectSent([&] { send(plain, 1); });
    expectSent([&] { sendMany(plain, 1); });
    expectSent([&] { burn(plain, 5); });
}

//a coin holding only the wanted asset is used first, so the shared one never matters
TEST_F(AssetWalletSend, sharedCoinIsLeftAloneWhenNotNeeded) {
    uint64_t ruled = addRuled(royaltyRules());
    addCoin({{plain, 50}, {ruled, 7}});
    addCoin({{plain, 5}});
    spendsFirst(1);
    expectSent([&] { send(plain, 1); });
}
