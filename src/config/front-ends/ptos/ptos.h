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

protected:
    void requestUpdate() override {}

private:
    WindowRect display_ = {};
    std::shared_ptr<Ptos::RetainedWindows> windows_;
};

}
