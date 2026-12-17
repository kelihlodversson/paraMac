#pragma once

#include "surfaces.h"
#include <vdriver/vdriver.h>

namespace Executor
{

class PtosVideoDriver final : public VideoDriver
{
public:
    PtosVideoDriver(IEventListener* events, int&, char**) : VideoDriver(events) {}

    bool setMode(int width, int height, int bpp, bool grayscale) override;
    void runEventLoop() override {}
    void endEventLoop() override;
    void noteUpdatesDone() override;
    void pollInput(bool allowActivation) override;
    bool waitForInput() override;
    void setCursor(char* data, uint16_t mask[16], int x, int y) override;
    void setCursorVisible(bool show) override;

protected:
    void requestUpdate() override {}

private:
    void pumpInput(int milliseconds, bool allowActivation);
    void updateModifiers(uint32_t modifiers);
    void releaseButton();

    WindowRect display_ = {};
    std::shared_ptr<Ptos::RetainedWindows> windows_;
    WindowId capture_ = 0;
    WindowId focused_ = 0;
    WindowId requestedFocus_ = 0;
    uint32_t modifiers_ = 0;
    int mouseX_ = -1, mouseY_ = -1;
    bool pumping_ = false;
    bool cursorVisible_ = true;
};

}
