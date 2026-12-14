#pragma once

#include <random>
#include <string>
#include <string_view>

namespace Executor::Test
{
inline std::string randomTestName(std::string_view prefix)
{
    constexpr std::string_view hex = "0123456789abcdef";
    std::random_device random;
    std::string name(prefix);
    for(int i = 0; i < 16; ++i)
        name += hex[random() % hex.size()];
    return name;
}
}
