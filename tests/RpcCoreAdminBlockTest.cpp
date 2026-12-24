// RpcCoreAdminBlockTest.cpp - DigiByte Core commands that give away keys, touch files or
// control the node are never forwarded by "allow all" (rpcallow*=true), only by their own
// rpcallow line. These pin the list's edges.

#include "RPC/Server.h"
#include "gtest/gtest.h"

TEST(RpcCoreAdminBlock, KeyAndWalletFileCommandsAreBlocked) {
    for (const char* m: {"dumpprivkey", "dumpwallet", "backupwallet", "importprivkey", "importwallet",
                         "walletpassphrase", "encryptwallet", "loadwallet", "createwallet", "signmessage"}) {
        EXPECT_TRUE(RPC::Server::isCoreAdminMethod(m)) << m;
    }
}

TEST(RpcCoreAdminBlock, NodeControlCommandsAreBlocked) {
    for (const char* m: {"stop", "setban", "addnode", "invalidateblock", "pruneblockchain", "dumptxoutset"}) {
        EXPECT_TRUE(RPC::Server::isCoreAdminMethod(m)) << m;
    }
}

//They choose coins themselves, so they could spend asset coins as plain DGB.
TEST(RpcCoreAdminBlock, CoinPickingWalletCommandsAreBlocked) {
    for (const char* m: {"fundrawtransaction", "walletcreatefundedpsbt", "bumpfee", "psbtbumpfee", "sendall",
                         "lockunspent"}) {
        EXPECT_TRUE(RPC::Server::isCoreAdminMethod(m)) << m;
    }
}

TEST(RpcCoreAdminBlock, EverydayCommandsAreNotBlocked) {
    for (const char* m: {"getblockcount", "getblock", "getrawtransaction", "listunspent", "getbalance",
                         "getnewaddress", "sendtoaddress", "send", "sendmany", "validateaddress"}) {
        EXPECT_FALSE(RPC::Server::isCoreAdminMethod(m)) << m;
    }
}

// The node's own methods are never Core passthrough, so the block cannot hide them.
TEST(RpcCoreAdminBlock, OwnMethodsAreNotBlocked) {
    for (const char* m: {"shutdown", "sendasset", "issueasset", "getrandom", "syncstate", "version"}) {
        EXPECT_FALSE(RPC::Server::isCoreAdminMethod(m)) << m;
    }
}
