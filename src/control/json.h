#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <utility>

namespace Executor
{

using Json = nlohmann::json;

inline const Json* jsonMember(const Json& object, const char* key)
{
    auto found = object.find(key);
    return found == object.end() ? nullptr : &*found;
}

template<typename T>
bool readJsonInteger(const Json& value, T& result)
{
    if(value.is_number_unsigned())
    {
        auto number = value.get<uint64_t>();
        if(!std::in_range<T>(number))
            return false;
        result = static_cast<T>(number);
        return true;
    }
    if(!value.is_number_integer())
        return false;
    auto number = value.get<int64_t>();
    if(!std::in_range<T>(number))
        return false;
    result = static_cast<T>(number);
    return true;
}

}
