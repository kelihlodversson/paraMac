#pragma once

#include "session.h"

#include <control/json.h>

#include <string>

namespace Executor::mcp
{

/* The MCP server's session state: at most one attached Executor. */
struct ToolState
{
    Session session;
    std::string endpoint; /* empty when not attached */

    bool attached() const { return !endpoint.empty() && session.isOpen(); }
};

/* The tools/list result. */
Json toolList();

/* Executes one tools/call.  Throws on protocol errors. */
Json callTool(ToolState &state, const std::string &name,
                             const Json &args);

}
