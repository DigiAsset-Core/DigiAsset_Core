//
// Created by mctrivia on 11/09/23.
//

#include "RPC/Server.h"
#include "AcceptWaker.h"
#include "AppMain.h"
#include "Config.h"
#include "DigiByteCore.h"
#include "Log.h"
#include "RPC/MethodList.h"
#include "Version.h"
#include "utils.h"
#include <algorithm>
#include <boost/asio.hpp>
#include <iostream>
#include <jsonrpccpp/client.h>
#include <jsonrpccpp/client/connectors/httpclient.h>
#include <memory>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <chrono>
#include <set>
#include <thread>
#ifndef _WIN32
#include <poll.h>
#endif
#include <vector>



using namespace std;

namespace RPC {
    namespace {
        ///List of RPC commands whose values will not change until a new block is added
        vector<string> cacheableRpcCommands = {
                "getbestblockhash",
                "getblock",
                "getblockchaininfo",
                "getblockcount",
                "getblockfilter",
                "getblockhash",
                "getblockheader",
                "getblockstats",
                "getchaintips",
                "getchaintxstats",
                "getdifficulty",
                "getmempoolancestors",
                "getmempooldescendants",
                "getmempoolentry",
                "getmempoolinfo",
                "getrawmempool",
                "gettxout",
                "gettxoutproof",
                "gettxoutsetinfo",
                "preciousblock",
                "pruneblockchain",
                "savemempool",
                "scantxoutset",
                "verifychain",
                "verifytxoutproof"};
    } // namespace

    /**
     * Small class that allows easy forcing close socket when it goes out of scope
     */
    class SocketRAII {
    public:
        explicit SocketRAII(tcp::socket& s) : socket(s) {}
        ~SocketRAII() { socket.close(); }

    private:
        tcp::socket& socket;
    };

    /**
     * Waits until the socket can be read(or written), or throws once the deadline has passed.
     * SO_RCVTIMEO/SO_SNDTIMEO are no substitute: asio's blocking read and write on Linux just
     * wait again when they expire, so a client that sends nothing would still hold the thread.
     */
    static void waitForSocket(tcp::socket& socket, bool forWrite, std::chrono::steady_clock::time_point deadline,
                              const char* whyTimedOut) {
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) throw DigiByteException(HTTP_BAD_REQUEST, whyTimedOut);
#ifdef _WIN32
        WSAPOLLFD p{};
        p.fd = socket.native_handle();
        p.events = forWrite ? POLLWRNORM : POLLRDNORM;
        int ready = WSAPoll(&p, 1, static_cast<INT>(left));
#else
        pollfd p{};
        p.fd = socket.native_handle();
        p.events = forWrite ? POLLOUT : POLLIN;
        int ready = ::poll(&p, 1, static_cast<int>(left));
#endif
        if (ready <= 0) throw DigiByteException(HTTP_BAD_REQUEST, whyTimedOut);
    }

    /*
    ███████╗███████╗████████╗██╗   ██╗██████╗
    ██╔════╝██╔════╝╚══██╔══╝██║   ██║██╔══██╗
    ███████╗█████╗     ██║   ██║   ██║██████╔╝
    ╚════██║██╔══╝     ██║   ██║   ██║██╔═══╝
    ███████║███████╗   ██║   ╚██████╔╝██║
    ╚══════╝╚══════╝   ╚═╝    ╚═════╝ ╚═╝
     */
    Server::Server(const string& fileName) : _io(), _work(boost::asio::make_work_guard(_io)) {
        Config config = Config(fileName);
        _username = config.getString("rpcuser");
        _password = config.getString("rpcpassword");
        _port = config.getInteger("rpcassetport", 14024);

        // Create work to keep io_ running (io_context replaces deprecated io_service)

        //Listen on rpcassetbind, loopback unless set.  This used to listen on every interface,
        //and the port forwards wallet commands to DigiByte Core with Core's own login, so any
        //machine that could reach it was one password away from the wallet.  The Qt GUI
        //already connects to rpcassetbind (qt/main.cpp).  Not rpcbind: that is Core's address.
        std::string bindAddr = config.getString("rpcassetbind", "127.0.0.1");
        boost::system::error_code bindEc;
        boost::asio::ip::address bindIp = boost::asio::ip::make_address(bindAddr, bindEc);
        if (bindEc) bindIp = boost::asio::ip::make_address("127.0.0.1");
        if (!bindIp.is_loopback()) {
            Log::GetInstance()->addMessage("RPC server is listening on " + bindIp.to_string() +
                                                   " (rpcassetbind), not just this computer.  Anyone who can reach it and has the"
                                                   " RPC password can move this wallet's funds.",
                                           Log::WARNING);
        }

        // Bind socket before spawning threads so if this fails we don't leak threads
        tcp::endpoint endpoint(bindIp, _port);
        _acceptor.open(endpoint.protocol());
        _acceptor.set_option(tcp::acceptor::reuse_address(true));
        _acceptor.bind(endpoint);
        _acceptor.listen();

        _allowedRPC = config.getBoolMap("rpcallow");
        _showParamsOnError = config.getBool("rpcdebugshowparamsonerror", false);

        // Create a pool of threads to run all of the io_services.
        size_t poolSize = config.getInteger("rpcparallel", 8);
        for (std::size_t i = 0; i < poolSize; ++i) {
            _thread_pool.emplace_back([this] { run_thread(); });
        }
    }

    Server::~Server() {
        stop();
    }

    void Server::run_thread() {
        _io.run();
    }

    void Server::start() {
        _acceptThread = std::thread([this] { accept(); });
    }

    /**
     * Stops accepting connections, drains the worker pool and joins all threads.
     * Safe to call more than once.  After stop() no thread of this Server touches
     * shared state, so the rest of the app can be torn down.
     */
    void Server::stop() {
        if (_stopRequested.exchange(true)) return;
        boost::system::error_code ec;
        //closing the acceptor does NOT unblock a thread already inside accept() - see AcceptWaker.h
        wakeBlockedAccept(_acceptor);
        _acceptor.close(ec);
        if (_acceptThread.joinable()) _acceptThread.join();
        _work.reset();
        _io.stop();
        for (auto& thread: _thread_pool) {
            if (thread.joinable()) thread.join();
        }
    }

    /*
     ██████╗ ███████╗███╗   ██╗███████╗██████╗ ██╗ ██████╗
    ██╔════╝ ██╔════╝████╗  ██║██╔════╝██╔══██╗██║██╔════╝
    ██║  ███╗█████╗  ██╔██╗ ██║█████╗  ██████╔╝██║██║
    ██║   ██║██╔══╝  ██║╚██╗██║██╔══╝  ██╔══██╗██║██║
    ╚██████╔╝███████╗██║ ╚████║███████╗██║  ██║██║╚██████╗
     ╚═════╝ ╚══════╝╚═╝  ╚═══╝╚══════╝╚═╝  ╚═╝╚═╝ ╚═════╝
     */

    void Server::accept() {
        Log* log = Log::GetInstance();
        while (!_stopRequested) {
            uint64_t callNumber = _callCounter++; // Get a unique identifier for this call
            try {
                auto socket = std::make_shared<tcp::socket>(_io);
                _acceptor.accept(*socket);
                //every accepted connection used to queue for a worker with no limit, so a flood
                //of connections held handles and memory without end.  Past the cap, close at once.
                if (_openConnections.load() >= MAX_OPEN_CONNECTIONS) {
                    boost::system::error_code ignored;
                    socket->close(ignored);
                    continue;
                }
                _openConnections++;

                log->addMessage("RPC call #" + std::to_string(callNumber) + " added to que", Log::DEBUG);
                boost::asio::post(_io, [this, socket, callNumber]() {
                    struct Release {
                        std::atomic<int>& n;
                        ~Release() { n--; }
                    } release{_openConnections};
                    this->handleConnection(socket, callNumber);
                });
            } catch (const std::exception& e) {
                if (_stopRequested) break; //acceptor closed by stop()
                log->addMessage("Unexpected exception in RPC call #" + std::to_string(callNumber) + ": " + e.what(), Log::DEBUG);
                //e.g. out of file handles: without a pause this loop spins at 100% CPU
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            } catch (...) {
                if (_stopRequested) break;
                log->addMessage("Unknown exception in RPC call #" + std::to_string(callNumber), Log::DEBUG);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
    }

    void Server::handleConnection(std::shared_ptr<tcp::socket> socket, uint64_t callNumber) {
        Log* log = Log::GetInstance();

        std::chrono::steady_clock::time_point startTime;
        string method = "NA";
        try {
            //get the socket
            SocketRAII socketGuard(*socket); //make sure socket always gets closed

            //start timer and add debug log
            log->addMessage("RPC call #" + std::to_string(callNumber) + " started", Log::DEBUG);
            startTime = std::chrono::steady_clock::now();

            // Handle the request and send the response
            Value response;
            Value request;
            bool error = false;
            try {
                request = parseRequest(*socket);
                method = request["method"].asString();
                log->addMessage("RPC call #" + std::to_string(callNumber) + " method: " + method, Log::DEBUG);
                response = handleRpcRequest(request);
            } catch (const DigiByteException& e) {
                log->addMessage("Expected exception in RPC call #" + std::to_string(callNumber) + ": " + e.getMessage(), Log::DEBUG);
                response = createErrorResponse(e.getCode(), e.getMessage(), request);
                error = true;
            } catch (const std::exception& e) {
                log->addMessage("Unexpected exception in RPC call #" + std::to_string(callNumber) + ": " + e.what(), Log::DEBUG);
                //surface the real reason - "Unexpected Error" alone cost hours of debugging
                //(the detail used to exist only at DEBUG log level)
                response = createErrorResponse(RPC_MISC_ERROR, std::string("Unexpected Error: ") + e.what(), request);
                error = true;
            } catch (...) {
                log->addMessage("Unknown exception in RPC call #" + std::to_string(callNumber), Log::DEBUG);
                response = createErrorResponse(RPC_MISC_ERROR, "Unexpected Error", request);
                error = true;
            }

            sendResponse(*socket, response);
            if (error && _showParamsOnError && request.isMember("params")) {
                //never the params of a key, passphrase or wallet-file command: they are the secret
                std::string shown = isCoreAdminMethod(method) ? "(not logged for " + method + ")" : request["params"].toStyledString();
                log->addMessage("RPC call #" + std::to_string(callNumber) + " params: " + shown, Log::DEBUG);
            }
        } catch (const std::exception& e) {
            log->addMessage("Unexpected exception trying to reply to RPC call #" + std::to_string(callNumber) + ": " + e.what(), Log::DEBUG);
        } catch (...) {
            log->addMessage("Unknown exception trying to reply to RPC call #" + std::to_string(callNumber), Log::DEBUG);
        }


        //calculate time taken
        auto duration = std::chrono::steady_clock::now() - startTime;
        log->addMessage("RPC call #" + std::to_string(callNumber) + " finished in " + to_string(std::chrono::duration_cast<std::chrono::microseconds>(duration).count()) + " µs", Log::DEBUG);
    }

    Value Server::parseRequest(tcp::socket& socket) {
        //No read used to have a timeout, so a client that connected and sent nothing held a
        //worker thread forever: rpcparallel (8) idle connections, with no login, stopped the RPC
        //answering anyone.  The whole request is now bounded - headers within 10 s, the body
        //within 60 s - by waiting for data before every read(see waitForSocket).
        const auto requestStart = std::chrono::steady_clock::now();
        const auto headerDeadline = requestStart + std::chrono::seconds(10);
        const auto bodyDeadline = requestStart + std::chrono::seconds(60);

        // Read the HTTP request headers.  Loop until the blank line: one read can return a
        // partial header block (split TCP segments), which used to fail a valid request.
        const size_t MAX_HEADERS = 64 * 1024;
        char data[1024];
        string requestStr;
        size_t bodyStart = string::npos;
        while (bodyStart == string::npos) {
            waitForSocket(socket, false, headerDeadline, "Request headers too slow");
            size_t length = socket.read_some(boost::asio::buffer(data, sizeof(data)));
            requestStr.append(data, length);
            bodyStart = requestStr.find("\r\n\r\n");
            if (bodyStart == string::npos && requestStr.size() > MAX_HEADERS) {
                throw DigiByteException(HTTP_BAD_REQUEST, "Request headers too large");
            }
        }
        string headers = requestStr.substr(0, bodyStart);

        //verify the authentication
        if (!basicAuth(headers)) {
            throw DigiByteException(HTTP_UNAUTHORIZED, "Invalid HTTP request: No valid authentication provided.");
        }

        // Find the Content-Length header.  stoi throws on garbage, and a huge value grew the
        // body buffer without end.
        int contentLength = 0;
        try {
            contentLength = stoi(getHeader(headers, "Content-Length"));
        } catch (...) {
            throw DigiByteException(HTTP_BAD_REQUEST, "Invalid or missing Content-Length");
        }
        const int MAX_BODY = 16 * 1024 * 1024; //far beyond any real RPC call
        if (contentLength < 0 || contentLength > MAX_BODY) {
            throw DigiByteException(HTTP_BAD_REQUEST, "Request body length out of range");
        }

        // Prepare to read the body
        std::string jsonContent = requestStr.substr(bodyStart + 4);
        int remainingContent = contentLength - static_cast<int>(jsonContent.size());

        // Read the rest of the body if not all content was received
        while (remainingContent > 0) {
            waitForSocket(socket, false, bodyDeadline, "Request body too slow");
            char buffer[1024];
            std::size_t bytesRead = socket.read_some(boost::asio::buffer(buffer, std::min(remainingContent, static_cast<int>(sizeof(buffer)))));
            jsonContent.append(buffer, bytesRead);
            remainingContent -= static_cast<int>(bytesRead);
        }

        // Parse the JSON content
        Json::CharReaderBuilder readerBuilder;
        Json::Value doc;
        istringstream jsonContentStream(jsonContent);
        string errs;

        if (!Json::parseFromStream(readerBuilder, jsonContentStream, &doc, &errs)) {
            throw DigiByteException(RPC_PARSE_ERROR, "JSON parsing error: " + errs);
        }

        return doc;
    }

    string Server::getHeader(const string& headers, const string& wantedHeader) {
        //find the auth header
        string lowerHeaders = headers;
        string lowerWantedHeader = wantedHeader;
        transform(lowerHeaders.begin(), lowerHeaders.end(), lowerHeaders.begin(), ::tolower);
        transform(lowerWantedHeader.begin(), lowerWantedHeader.end(), lowerWantedHeader.begin(), ::tolower);

        size_t start = lowerHeaders.find(lowerWantedHeader + ": ");
        if (start == string::npos) throw DigiByteException(HTTP_BAD_REQUEST, wantedHeader + " header not found");
        size_t end = lowerHeaders.find("\r\n", start);
        size_t headerLength = lowerWantedHeader.length() + 2; //+2 for ": "
        return headers.substr(start + headerLength, end - start - headerLength);
    }

    // Basic authentication function
    bool Server::basicAuth(const string& headers) {
        string authHeader = getHeader(headers, "Authorization");

        string decoded;
        // Extract and decode the base64-encoded credentials
        string base64Credentials = authHeader.substr(6); // Remove "Basic "
        BIO* bio = BIO_new(BIO_f_base64());
        BIO* bioMem = BIO_new_mem_buf(base64Credentials.c_str(), -1);
        bio = BIO_push(bio, bioMem);
        BIO_set_flags(bio, BIO_FLAGS_BASE64_NO_NL);

        char buffer[1024];
        int len;
        while ((len = BIO_read(bio, buffer, sizeof(buffer))) > 0) {
            decoded.append(buffer, len);
        }
        BIO_free_all(bio);

        return (decoded == _username + ":" + _password);
    }

    Value Server::executeCall(const std::string& methodName, const Json::Value& params, const Json::Value& id) {
        AppMain* app = AppMain::GetInstance();

        //see if method on approved list
        if (!isRPCAllowed(methodName)) throw DigiByteException(RPC_FORBIDDEN_BY_SAFE_MODE, methodName + " is forbidden");

        //see if cached
        Response response;
        if (app->getRpcCache()->isCached(methodName, params, response)) return response.toJSON(id);

        //see if custom method handler
        if (methods.find(methodName) != methods.end()) {
            // Method exists in the map, so call it and set the result
            response = methods[methodName](params);
        } else {
            // Method does not exist in the map, fallback to sending to DigiByte core
            Json::Value walletResponse = app->getDigiByteCore()->sendcommand(methodName, params);
            response.setResult(walletResponse);

            //if the method is not it cacheableRpcCommands then disable caching
            if (std::find(cacheableRpcCommands.begin(), cacheableRpcCommands.end(), methodName) == cacheableRpcCommands.end()) {
                response.setBlocksGoodFor(-1);
            }
        }

        //cache response
        app->getRpcCache()->addResponse(methodName, params, response);

        //return as json
        return response.toJSON(id);
    }

    Value Server::handleRpcRequest(const Value& request) {
        Json::Value id;

        //lets get the id(user defined value they can use as a reference)
        if (request.isMember("id")) {
            id = request["id"];
        } else {
            id = Value(Json::nullValue);
        }

        //lets get the command the user wants
        if (!request.isMember("method") || !request["method"].isString()) {
            throw DigiByteException(RPC_METHOD_NOT_FOUND, "Method not found");
        }
        string methodName = request["method"].asString();

        //lets check params is present
        if (request.isMember("params") && !request["params"].isArray()) {
            throw DigiByteException(RPC_INVALID_PARAMS, "Invalid params");
        }
        const Json::Value& params = request.isMember("params") ? request["params"] : Value(Json::nullValue);

        return executeCall(methodName, params, id);
    }


    Value Server::createErrorResponse(int code, const string& message, const Value& request) {
        // Create a JSON-RPC error response
        Json::Value response;
        response["result"] = Json::nullValue;
        Json::Value error;
        error["code"] = code;
        error["message"] = message;
        response["error"] = error;
        if (request.isMember("id")) response["id"] = request["id"];
        return response;
    }

    void Server::sendResponse(tcp::socket& socket, const Value& response) {
        Json::StreamWriterBuilder writer;
        writer.settings_["indentation"] = "";

        // Serialize JSON object to string.
        string jsonResponse = writeString(writer, response);

        // Create the HTTP response string.
        string httpResponse = "HTTP/1.1 200 OK\r\n";
        httpResponse += "Content-Length: " + to_string(jsonResponse.length()) + "\r\n";
        httpResponse += "Content-Type: application/json\r\n\r\n";
        httpResponse += jsonResponse;

        // Write the HTTP response to the socket.  A client that never reads its reply used to
        // hold the worker in a blocking write forever, so the reply gets 60 s too.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        size_t sent = 0;
        while (sent < httpResponse.length()) {
            waitForSocket(socket, true, deadline, "Reply not read");
            sent += socket.write_some(boost::asio::buffer(httpResponse.data() + sent, httpResponse.length() - sent));
        }
    }


    /*
     ██████╗ ███████╗████████╗████████╗███████╗██████╗ ███████╗
    ██╔════╝ ██╔════╝╚══██╔══╝╚══██╔══╝██╔════╝██╔══██╗██╔════╝
    ██║  ███╗█████╗     ██║      ██║   █████╗  ██████╔╝███████╗
    ██║   ██║██╔══╝     ██║      ██║   ██╔══╝  ██╔══██╗╚════██║
    ╚██████╔╝███████╗   ██║      ██║   ███████╗██║  ██║███████║
     ╚═════╝ ╚══════╝   ╚═╝      ╚═╝   ╚══════╝╚═╝  ╚═╝╚══════╝
     */
    unsigned int Server::getPort() {
        return _port;
    }

    /**
     * DigiByte Core commands that give away keys, read or write files on the Core machine,
     * swap or reconfigure the wallet, or take the node or its network down - and the wallet
     * commands that choose coins themselves, which could spend a coin carrying assets as plain
     * DGB and destroy them (send, sendtoaddress and sendmany are wrapped by this project's own
     * methods instead, with every asset coin locked first).  Forwarded only
     * when the config names them one by one (rpcallow<method>=1); "allow all" (rpcallow*=true,
     * which the first-run setup offers) does not reach them.  Nothing in this project needs
     * them through this port.
     */
    bool Server::isCoreAdminMethod(const string& method) {
        static const std::set<std::string> adminMethods = {
                //keys and wallet files
                "dumpprivkey", "dumpwallet", "backupwallet", "importprivkey", "importwallet", "importmulti",
                "importdescriptors", "importaddress", "importpubkey", "importprunedfunds", "removeprunedfunds",
                "sethdseed", "signmessage", "signmessagewithprivkey", "dumpmasterprivkey", "listdescriptors",
                //wallet passphrase and lifecycle
                "walletpassphrase", "walletpassphrasechange", "encryptwallet", "createwallet", "loadwallet",
                "unloadwallet", "restorewallet", "migratewallet", "upgradewallet",
                //files on the Core machine
                "dumptxoutset", "loadtxoutset", "savemempool", "importmempool",
                //node and network control
                "stop", "setban", "clearbanned", "addnode", "disconnectnode", "setnetworkactive",
                "invalidateblock", "reconsiderblock", "preciousblock", "pruneblockchain", "logging",
                "setmocktime", "submitblock", "submitheader", "generatetoaddress", "generateblock",
                //wallet commands that pick coins themselves (asset coins are not protected there),
                //and lockunspent, which could unlock the coins a protected send just locked
                "fundrawtransaction", "walletcreatefundedpsbt", "bumpfee", "psbtbumpfee", "sendall",
                "lockunspent"};
        return (methods.find(method) == methods.end()) && (adminMethods.count(method) > 0);
    }

    bool Server::isRPCAllowed(const string& method) {
        auto it = _allowedRPC.find(method);
        if (it == _allowedRPC.end()) {
            if (isCoreAdminMethod(method)) return false; //see isCoreAdminMethod: "*" never covers these
            if (_allowRPCDefault == -1) {
                _allowRPCDefault = 0; //default.  must set to prevent possible infinite loop
                _allowRPCDefault = isRPCAllowed("*") ? 1 : 0;
            }
            return _allowRPCDefault;
        }
        return it->second;
    }

} // namespace RPC