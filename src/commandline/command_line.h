#pragma once

#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <functional>
#include <vector>

#include <rsys/filesystem.h>

namespace Executor
{

template<typename T>
std::optional<T> parseOptionArgument(std::string_view text)
{
    if constexpr(std::is_same_v<T, std::string> || std::is_same_v<T, fs::path>)
        return T(text);
    else
    {
        std::istringstream input{std::string(text)};
        T result{};
        if(input >> std::noskipws >> result && input.peek() == std::char_traits<char>::eof())
            return result;
        return std::nullopt;
    }
}

class CommandLine
{
public:
    void group(std::string_view title);
    void flag(std::string_view names, bool& result, std::string_view help, bool enabled = true);

    template<typename T>
    void store(std::string_view names, T& result, std::string_view help,
               std::optional<std::string_view> implicit = {})
    {
        value<T>(names, help, [&result](T value) {
            result = std::move(value);
            return true;
        }, implicit);
    }

    template<typename T, typename Apply>
    void value(std::string_view names, std::string_view help, Apply apply,
               std::optional<std::string_view> implicit = {}, bool repeatable = false)
    {
        add(names, help, [apply = std::move(apply)](std::string_view text) {
            auto value = parseOptionArgument<T>(text);
            return value && apply(std::move(*value));
        }, true, implicit, repeatable);
    }

    std::vector<std::string> parse(int argc, char **argv);
    void printHelp(std::ostream& out) const;

private:
    struct Option
    {
        std::string_view name, shortName, help;
        std::function<bool(std::string_view)> apply;
        bool takesValue;
        std::optional<std::string_view> implicit;
        bool repeatable;
        bool seen = false;
    };

    struct Group
    {
        std::string_view title;
        std::vector<Option> options;
    };

    void add(std::string_view names, std::string_view help,
             std::function<bool(std::string_view)> apply, bool takesValue,
             std::optional<std::string_view> implicit, bool repeatable);
    Option* find(std::string_view name, bool allowPrefix);

    std::vector<Group> groups_;
};

}
