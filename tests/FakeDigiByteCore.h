//
// A stand in for DigiByte Core that answers the few RPC calls the decoder and chain analyzer make,
// from transactions a test puts in it.  It lets a test run a transaction down the same path a synced
// node does - RPC reply, DigiByteTransaction's constructor, database - with nothing else running.
//

#ifndef DIGIASSET_CORE_FAKEDIGIBYTECORE_H
#define DIGIASSET_CORE_FAKEDIGIBYTECORE_H

#include "DigiByteCore.h"
#include <atomic>
#include <boost/asio.hpp>
#include <cstdio>
#include <fstream>
#include <jsoncpp/json/json.h>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

class FakeDigiByteCore {
    using tcp = boost::asio::ip::tcp;

    boost::asio::io_context _io;
    tcp::acceptor _acceptor;
    std::string _configFile;
    std::atomic<bool> _stop{false};
    std::mutex _mutex;
    std::map<std::string, Json::Value> _transactions;
    std::set<unsigned int> _failBlockHash;
    std::map<unsigned int, std::vector<std::string>> _blockTransactions;
    unsigned int _tip = 30000000;
    std::map<std::string, Json::Value> _replies;
    std::map<std::string, std::vector<Json::Value>> _calls;
    std::thread _thread; //last, so everything above exists before it runs

    ///@return false if the command should be answered with an error
    bool answer(const std::string& method, const Json::Value& params, Json::Value& result) {
        std::lock_guard<std::mutex> lock(_mutex);
        _calls[method].push_back(params);
        auto reply = _replies.find(method);
        if (reply != _replies.end()) {
            result = reply->second;
            return true;
        }
        if (method == "getblockcount") {
            result = _tip;
            return true;
        }
        if (method == "listwallets") {
            result = Json::arrayValue;
            return true;
        }
        if (method == "getblockhash") {
            unsigned int height = params[0].asUInt();
            result = blockHash(height);
            return (_failBlockHash.count(height) == 0);
        }
        if (method == "getblock") {
            unsigned int height = std::stoul(params[0].asString());
            result["hash"] = blockHash(height);
            result["height"] = height;
            result["confirmations"] = _tip - height + 1;
            result["time"] = 1797963309;
            result["tx"] = Json::arrayValue;
            for (const auto& txid: _blockTransactions[height]) result["tx"].append(txid);
            if (height < _tip) result["nextblockhash"] = blockHash(height + 1);
            return true;
        }
        if (method == "getrawtransaction") {
            auto it = _transactions.find(params[0].asString());
            if (it == _transactions.end()) return false;
            result = it->second;
            return true;
        }
        return false;
    }

    void handle(tcp::socket& socket) {
        boost::system::error_code ec;
        std::string data;
        size_t headerEnd = std::string::npos;
        size_t bodyLength = 0;
        char buffer[4096];
        while ((headerEnd == std::string::npos) || (data.size() < headerEnd + 4 + bodyLength)) {
            size_t n = socket.read_some(boost::asio::buffer(buffer), ec);
            if (ec) return; //includes the empty connection the destructor makes
            data.append(buffer, n);
            if (headerEnd != std::string::npos) continue;
            headerEnd = data.find("\r\n\r\n");
            if (headerEnd == std::string::npos) continue;
            size_t pos = data.find("Content-Length:");
            if (pos < headerEnd) bodyLength = std::stoul(data.substr(pos + 15));
        }

        Json::Value request;
        Json::Reader().parse(data.substr(headerEnd + 4), request);
        Json::Value reply = Json::objectValue;
        reply["id"] = request["id"];
        reply["error"] = Json::nullValue;
        Json::Value result;
        if (answer(request["method"].asString(), request["params"], result)) {
            reply["result"] = result;
        } else {
            reply["result"] = Json::nullValue;
            reply["error"]["code"] = -5;
            reply["error"]["message"] = "not known to the fake DigiByte Core";
        }
        std::string body = Json::FastWriter().write(reply);
        std::string response = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                               std::to_string(body.size()) + "\r\n\r\n" + body;
        boost::asio::write(socket, boost::asio::buffer(response), ec);
    }

    void serve() {
        while (!_stop) {
            boost::system::error_code ec;
            tcp::socket socket(_io);
            _acceptor.accept(socket, ec);
            if (!ec && !_stop) handle(socket);
        }
    }

public:
    ///Listens on a free port of 127.0.0.1 and writes a config file that points at it
    explicit FakeDigiByteCore(const std::string& configFile)
        : _acceptor(_io, tcp::endpoint(boost::asio::ip::address_v4::loopback(), 0)), _configFile(configFile) {
        std::ofstream config(_configFile);
        config << "rpcuser=fake\nrpcpassword=fake\nrpcbind=127.0.0.1\nrpctimeout=10000\nrpcport="
               << _acceptor.local_endpoint().port() << "\n";
        config.close();
        _thread = std::thread(&FakeDigiByteCore::serve, this);
    }

    ~FakeDigiByteCore() {
        _stop = true;
        boost::system::error_code ec;
        tcp::socket wake(_io); //closing the acceptor does not wake a blocked accept()
        wake.connect(_acceptor.local_endpoint(), ec);
        _thread.join();
        std::remove(_configFile.c_str());
    }

    FakeDigiByteCore(const FakeDigiByteCore&) = delete;
    FakeDigiByteCore& operator=(const FakeDigiByteCore&) = delete;

    std::unique_ptr<DigiByteCore> connect() const {
        std::unique_ptr<DigiByteCore> core(new DigiByteCore());
        core->setFileName(_configFile);
        core->makeConnection();
        return core;
    }

    static std::string blockHash(unsigned int height) {
        std::string digits = std::to_string(height);
        return std::string(64 - digits.size(), '0') + digits;
    }

    void addTransaction(const Json::Value& tx) {
        std::lock_guard<std::mutex> lock(_mutex);
        _transactions[tx["txid"].asString()] = tx;
    }

    ///Put a transaction in a block, whether or not the fake can answer for it
    void addToBlock(unsigned int height, const std::string& txid) {
        std::lock_guard<std::mutex> lock(_mutex);
        _blockTransactions[height].push_back(txid);
    }

    void setTip(unsigned int height) {
        std::lock_guard<std::mutex> lock(_mutex);
        _tip = height;
    }

    ///Always answer method with result, for wallet commands a test only needs to see happen
    void setReply(const std::string& method, const Json::Value& result) {
        std::lock_guard<std::mutex> lock(_mutex);
        _replies[method] = result;
    }

    ///Parameters of every call made to method so far
    std::vector<Json::Value> calls(const std::string& method) {
        std::lock_guard<std::mutex> lock(_mutex);
        return _calls[method];
    }

    void failBlockHash(unsigned int height, bool fail) {
        std::lock_guard<std::mutex> lock(_mutex);
        if (fail) _failBlockHash.insert(height);
        else _failBlockHash.erase(height);
    }

    //parts of a verbose getrawtransaction reply
    static Json::Value transaction(const std::string& txid) {
        Json::Value tx = Json::objectValue;
        tx["txid"] = txid;
        tx["hash"] = txid;
        tx["version"] = 2;
        tx["time"] = 1797963309;
        tx["blockhash"] = blockHash(1);
        tx["vin"] = Json::arrayValue;
        tx["vout"] = Json::arrayValue;
        return tx;
    }

    static void addInput(Json::Value& tx, const std::string& txid, unsigned int vout, bool signedInput = true) {
        Json::Value in = Json::objectValue;
        in["txid"] = txid;
        in["vout"] = vout;
        in["scriptSig"]["asm"] = "";
        in["scriptSig"]["hex"] = "";
        if (signedInput) in["txinwitness"].append("020202020202020202020202020202020202020202020202020202020202020202");
        tx["vin"].append(in);
    }

    static void addOutput(Json::Value& tx, const std::string& address, double value) {
        Json::Value out = Json::objectValue;
        out["n"] = tx["vout"].size();
        out["value"] = value;
        out["scriptPubKey"]["type"] = "witness_v0_keyhash";
        out["scriptPubKey"]["hex"] = "";
        out["scriptPubKey"]["address"] = address;
        tx["vout"].append(out);
    }

    static void addOpReturn(Json::Value& tx, const std::string& hex) {
        Json::Value out = Json::objectValue;
        out["n"] = tx["vout"].size();
        out["value"] = 0.0;
        out["scriptPubKey"]["type"] = "nulldata";
        out["scriptPubKey"]["hex"] = hex;
        tx["vout"].append(out);
    }
};

#endif //DIGIASSET_CORE_FAKEDIGIBYTECORE_H
