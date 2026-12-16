#include "command_line.h"

#include <cctype>
#include <stdexcept>
#include <utility>

namespace Executor
{

void CommandLine::group(std::string_view title)
{
    groups_.push_back({title, {}});
}

void CommandLine::add(std::string_view names, std::string_view help,
                      std::function<bool(std::string_view)> apply, bool takesValue,
                      std::optional<std::string_view> implicit, bool repeatable)
{
    const auto comma = names.find(',');
    const auto shortName = comma == names.npos ? std::string_view{} : names.substr(comma + 1);
    groups_.back().options.push_back(
        {names.substr(0, comma), shortName, help, std::move(apply), takesValue, implicit, repeatable});
}

void CommandLine::flag(std::string_view names, bool& result, std::string_view help, bool enabled)
{
    result = !enabled;
    add(names, help, [&result, enabled](std::string_view) {
        result = enabled;
        return true;
    }, false, {}, false);
}

CommandLine::Option* CommandLine::find(std::string_view name, bool allowPrefix)
{
    Option* prefix = nullptr;
    bool ambiguous = false;
    for(auto& group : groups_)
    {
        for(auto& option : group.options)
        {
            if(option.name == name || (!allowPrefix && option.shortName == name))
                return &option;
            if(allowPrefix && option.name.starts_with(name))
            {
                ambiguous |= prefix != nullptr;
                prefix = &option;
            }
        }
    }
    if(ambiguous)
        throw std::runtime_error("ambiguous option '--" + std::string(name) + "'");
    return prefix;
}

std::vector<std::string> CommandLine::parse(int argc, char **argv)
{
    std::vector<std::string> positional;
    for(int i = 1; i < argc; ++i)
    {
        std::string_view arg(argv[i]);
        if(arg == "--")
        {
            positional.insert(positional.end(), argv + i + 1, argv + argc);
            break;
        }
        if(arg.size() < 2 || arg.front() != '-')
        {
            positional.emplace_back(arg);
            continue;
        }

        const bool longOption = arg.starts_with("--");
        std::string_view key = arg.substr(longOption ? 2 : 1);
        const auto equal = key.find('=');
        Option* option = find(key.substr(0, equal), longOption);
        if(!option)
        {
            // Hosted frontends can consume their own arguments before launch.
            positional.emplace_back(arg);
            continue;
        }

        const auto optionName = "--" + std::string(option->name);
        if(std::exchange(option->seen, true) && !option->repeatable)
            throw std::runtime_error("option '" + optionName + "' cannot be repeated");

        std::string_view text;
        if(equal != key.npos)
        {
            if(!option->takesValue)
                throw std::runtime_error("option '" + optionName + "' takes no value");
            text = key.substr(equal + 1);
        }
        else if(option->takesValue)
        {
            const std::string_view next = i + 1 < argc ? argv[i + 1] : "";
            const bool nextIsOption = next.starts_with("--") ||
                (next.size() > 1 && next.front() == '-' && !std::isdigit(static_cast<unsigned char>(next[1])));
            if(i + 1 < argc && !nextIsOption)
                text = argv[++i];
            else if(option->implicit)
                text = *option->implicit;
            else
                throw std::runtime_error("option '" + optionName + "' requires a value");
        }
        if(!option->apply(text))
            throw std::runtime_error("invalid value '" + std::string(text) + "' for option '" + optionName + "'");
    }
    return positional;
}

void CommandLine::printHelp(std::ostream& out) const
{
    for(const auto& group : groups_)
    {
        out << group.title << "\n";
        for(const auto& option : group.options)
        {
            out << "  --" << option.name;
            if(!option.shortName.empty())
                out << ", -" << option.shortName;
            if(option.takesValue)
                out << (option.implicit ? " [value]" : " <value>");
            out << "\n      " << option.help << '\n';
        }
        out << '\n';
    }
}

}
