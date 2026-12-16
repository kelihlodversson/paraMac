#pragma once

#include <asio.hpp>
#include <control/json.h>

#include <string_view>

namespace Executor::control
{

struct Reply
{
    Json json = Json::object(); /* at least "ok"; the request's "id" is echoed */
    bool terminate = false;   /* quit force: exit after the reply is written */
};

/* Executes one control request (a single line of JSON).  Must be called from
 * the io thread. */
asio::awaitable<Reply> runVerb(std::string_view requestLine);

}
