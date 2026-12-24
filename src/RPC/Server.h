//
// Created by mctrivia on 11/09/23.
//

#ifndef DIGIASSET_CORE_RPC_SERVER_H
#define DIGIASSET_CORE_RPC_SERVER_H


#define HTTP_BAD_REQUEST    400
#define HTTP_UNAUTHORIZED   401
#define RPC_METHOD_NOT_FOUND (-32601)
#define RPC_INVALID_PARAMS (-32602)
#define RPC_PARSE_ERROR (-32700)
#define RPC_FORBIDDEN_BY_SAFE_MODE  (-2)
#define RPC_MISC_ERROR (-1)
#define RPC_WALLET_INSUFFICIENT_FUNDS (-6) //same value DigiByte core uses

// Macro definition in a common header or the RPC server file
#define REGISTER_RPC_METHOD(methodName) registerMethod(#methodName, &std::methodName)



#include <string>
#include <boost/asio.hpp>
#include <jsonrpccpp/server.h>
#include <jsonrpccpp/server/connectors/httpserver.h>
#include <sstream>
#include "DigiByteCore.h"
#include "ChainAnalyzer.h"
#include "UniqueTaskQueue.h"

using namespace std;
using namespace jsonrpc;
using boost::asio::ip::tcp;

namespace RPC {

    class Server {
        std::atomic<uint64_t> _callCounter{0};

        boost::asio::io_context _io{};
        boost::asio::executor_work_guard<boost::asio::io_context::executor_type> _work;
        std::vector<std::thread> _thread_pool;

        tcp::acceptor _acceptor{_io};
        std::string _username;
        std::string _password;
        unsigned int _port;
        std::map<std::string, bool> _allowedRPC;
        int8_t _allowRPCDefault = -1; //unknown
        bool _showParamsOnError = false;

        std::atomic<bool> _stopRequested{false};
        std::thread _acceptThread;

        //connections accepted and not yet finished; past the cap new ones are closed at once
        std::atomic<int> _openConnections{0};
        static constexpr int MAX_OPEN_CONNECTIONS = 64;

        //functions to handle requests
        Value parseRequest(tcp::socket& socket);
        void accept();
        void handleConnection(std::shared_ptr<tcp::socket> socket, uint64_t callNumber);
        Value handleRpcRequest(const Value& request);
        static Value createErrorResponse(int code, const std::string& message, const Value& request);
        static void sendResponse(tcp::socket& socket, const Value& response);
        bool basicAuth(const std::string& header);
        static std::string getHeader(const std::string& headers, const std::string& wantedHeader);
        void run_thread();

    public:
        explicit Server(const std::string& fileName = "config.cfg");
        ~Server();

        void start();
        void stop();
        unsigned int getPort();
        bool isRPCAllowed(const string& method);
        static bool isCoreAdminMethod(const string& method);
        Value executeCall(const std::string& methodName, const Json::Value& params, const Json::Value& id=1);

    };

}
#endif //DIGIASSET_CORE_RPC_SERVER_H
