#pragma once

#include <asio.hpp>
#include <control/json.h>

#include <cstdint>
#include <string>

namespace Executor::mcp
{

/* One control-socket connection to a running Executor session. */
class Session
{
public:
    Session() = default;

    /* Connects to an existing session.  Throws std::runtime_error with a
     * user-facing message on failure.  Only unix sockets and loopback TCP are
     * accepted: this connection injects input into a GUI. */
    void connect(const std::string &endpoint);

    void close();
    bool isOpen() const;

    /* Sends one control request and returns the reply. */
    Json request(Json command);

private:
    asio::awaitable<Json> requestAsync(Json command);

    asio::io_context ioc_;
    asio::generic::stream_protocol::socket socket_{ioc_};
    asio::streambuf buffer_;
    int64_t nextId_ = 1;
};

}
