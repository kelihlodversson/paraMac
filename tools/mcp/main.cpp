/* executor-mcp -- a small MCP (Model Context Protocol) server that lets an AI
 * agent drive a *running* Executor session.
 *
 * It attaches to Executor's control socket (--control); it never starts or
 * manages Executor itself.  See docs/ai/2026-11-06-agent-control-design.md.
 *
 *   executor-mcp --attach unix:/run/user/1000/executor/1234.sock
 *   executor-mcp --attach tcp:127.0.0.1:47800
 *
 * MCP messages are newline-delimited JSON-RPC 2.0 on stdin/stdout.  Nothing
 * else may be written to stdout.
 */

#include "session.h"
#include "tools.h"

#include <control/json.h>

#include <cstdio>
#include <exception>
#include <iostream>
#include <string>


namespace Executor::mcp
{

namespace
{

void writeMessage(const Json &message)
{
    std::cout << message.dump() << '\n' << std::flush;
}

void writeResult(const Json &id, Json result)
{
    Json message = Json::object();
    message["jsonrpc"] = "2.0";
    message["id"] = id;
    message["result"] = std::move(result);
    writeMessage(message);
}

void writeError(const Json &id, int code, const std::string &text)
{
    Json error = Json::object();
    error["code"] = code;
    error["message"] = text;

    Json message = Json::object();
    message["jsonrpc"] = "2.0";
    message["id"] = id;
    message["error"] = std::move(error);
    writeMessage(message);
}

int runMcp(ToolState &state)
{
    std::string line;

    while(std::getline(std::cin, line))
    {
        if(line.empty())
            continue;

        Json value = Json::parse(line, nullptr, false);

        if(!value.is_object())
        {
            writeError(nullptr, -32700, "parse error");
            continue;
        }

        Json request = value;
        Json id = request.contains("id") ? request["id"] : Json();

        std::string method;
        if(request.contains("method") && request["method"].is_string())
            method = std::string(request["method"].get<std::string>());

        bool isNotification = !request.contains("id");

        if(method == "initialize")
        {
            Json result = Json::object();

            Json requestedVersion;
            if(request.contains("params") && request["params"].is_object())
            {
                const Json &params = request["params"];
                if(const Json *v = jsonMember(params, "protocolVersion");
                   v && v->is_string())
                    requestedVersion = *v;
            }

            result["protocolVersion"] = requestedVersion.is_string()
                ? requestedVersion
                : Json("2025-06-18");

            Json capabilities = Json::object();
            capabilities["tools"] = Json::object();
            result["capabilities"] = std::move(capabilities);

            /* The orientation a client shows before the first tool call: the
             * rules that are cheap here and expensive to discover. */
            result["instructions"] =
                "You are driving a classic Mac OS session running inside Executor. "
                "A screenshot is the only ground truth: the input tools report only "
                "that events were posted, so follow every action with wait and a "
                "screenshot that confirms the result. Executor runs a single "
                "application at a time: there is no application switching, and the "
                "desktop belongs to Executor's own Browser, which is not running "
                "while another application is, so clicking the desktop or a Finder "
                "window cannot bring anything forward - switching applications "
                "means quitting back to the Browser and launching another. When "
                "status reports pumping=false the running application is not "
                "returning to its event loop and further input will be ignored "
                "until it does. The Mac's pointer is never drawn into a "
                "screenshot - read mouse from the screenshot metadata or "
                "from status. Coordinates are guest pixels. Clicking a menu bar "
                "title only opens and closes the menu; use button_down, move, "
                "button_up (or drag) to choose a menu item.";

            Json info = Json::object();
            info["name"] = "executor-mcp";
            info["version"] = "1.0";
            result["serverInfo"] = std::move(info);

            writeResult(id, std::move(result));
            continue;
        }

        if(method.rfind("notifications/", 0) == 0)
            continue;

        if(method == "ping")
        {
            writeResult(id, Json::object());
            continue;
        }

        if(method == "tools/list")
        {
            Json result = Json::object();
            result["tools"] = toolList();
            writeResult(id, std::move(result));
            continue;
        }

        if(method == "tools/call")
        {
            if(!request.contains("params") || !request["params"].is_object())
            {
                writeError(id, -32602, "invalid params");
                continue;
            }

            const Json &params = request["params"];

            std::string name;
            if(const Json *v = jsonMember(params, "name");
               v && v->is_string())
                name = std::string(v->get<std::string>());

            Json args = Json::object();
            if(const Json *v = jsonMember(params, "arguments");
               v && v->is_object())
                args = *v;

            if(name.empty())
            {
                writeError(id, -32602, "missing tool name");
                continue;
            }

            try
            {
                writeResult(id, callTool(state, name, args));
            }
            catch(const std::exception &e)
            {
                Json result = Json::object();
                Json content = Json::array();
                content.push_back(Json{ { "type", "text" },
                                               { "text", e.what() } });
                result["content"] = std::move(content);
                result["isError"] = true;
                writeResult(id, std::move(result));
            }

            continue;
        }

        if(!isNotification)
            writeError(id, -32601, "unknown method: " + method);
    }

    return 0;
}

void usage()
{
    std::fprintf(stderr,
        "usage: executor-mcp [--attach <endpoint>]\n"
        "  The server starts unattached; the agent calls the attach tool.\n"
        "  --attach pre-attaches for interactive use: unix:<path> or tcp:<host>:<port>\n");
}

}

}

int main(int argc, char **argv)
{
    std::string attach;

    for(int i = 1; i < argc; i++)
    {
        std::string arg = argv[i];

        if(arg == "--attach" && i + 1 < argc)
            attach = argv[++i];
        else
        {
            Executor::mcp::usage();
            return 2;
        }
    }

    Executor::mcp::ToolState state;

    if(!attach.empty())
    {
        /* Optional pre-attach; the agent can also call the attach tool. */
        try
        {
            state.session.connect(attach);
            state.endpoint = attach;
        }
        catch(const std::exception &e)
        {
            std::fprintf(stderr, "executor-mcp: %s\n", e.what());
            return 1;
        }
    }

    return Executor::mcp::runMcp(state);
}
