#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <kbd.h>

namespace Executor::Ptos
{

struct PointerState
{
    int x = 0, y = 0;
    uint32_t buttons = 0, modifiers = 0;
};

struct InputSample
{
    PointerState pointer;
    bool buttonChanged = false;
    bool captureLost = false;
    bool notices = false;
    bool surface = false;
    bool shutdown = false;
    std::optional<KBD_STATE> keyboard;
    bool keyboardOverflow = false;
};

class InputSource
{
public:
    virtual ~InputSource() = default;
    virtual std::optional<InputSample> poll(int milliseconds) = 0;
    virtual std::optional<PointerState> pointer() = 0;
    virtual int32_t windowAt(int x, int y) = 0;
    virtual bool sessionFocused() = 0;
    virtual bool menuBarOwns(int y) = 0;
    virtual std::optional<PointerState> menuPointer() = 0;
    virtual bool beginMenuTracking() = 0;
    virtual void endMenuTracking() = 0;
    virtual std::optional<uint32_t> takeActivation() = 0;
    virtual void publishApplication(std::string_view label) = 0;
    virtual std::optional<uint32_t> takeQuitRequest() = 0;
    virtual void refuseQuit(uint32_t token) = 0;
    virtual int takeWheel() = 0;
    virtual void cursor(const char* data, const uint16_t* mask, int x, int y) = 0;
    virtual void showCursor(bool show) = 0;
};

}
