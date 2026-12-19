#pragma once

#include "surfaces.h"
#include <bitset>
#include <vdriver/vdriver.h>

namespace Executor
{

namespace Ptos { struct InputSample; }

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
    bool beginMenuTracking() override;
    void endMenuTracking() override;
    bool menuTrackingCancelled() const override { return menuCancelled_; }
    bool trackingCancelled() const override { return trackingCancelled_; }
    std::optional<uint16_t> trackingModifiers() const override;
    void setCursor(char* data, uint16_t mask[16], int x, int y) override;
    void setCursorVisible(bool show) override;
    void setTitle(const std::string& name) override;
    void putScrap(OSType type, LONGINT length, char* data, int count) override;
    LONGINT getScrap(OSType type, Handle handle) override;

protected:
    void requestUpdate() override {}

private:
    void pumpInput(int milliseconds, bool allowActivation);
    void updateKeyboard(const Ptos::InputSample& sample);
    void cancelCapture();

    WindowRect display_ = {};
    std::shared_ptr<Ptos::RetainedWindows> windows_;
    WindowId capture_ = 0;
    bool focused_ = false;
    WindowId requestedFocus_ = 0;
    std::bitset<128> keys_, armedKeys_;
    unsigned recovery_ = 0;
    bool initialKeyboard_ = true;
    int mouseX_ = -1, mouseY_ = -1;
    bool pumping_ = false;
    bool shutdownReady_ = false;
    struct PublishedScrap
    {
        std::string path, bytes;
    } publishedScrap_;
    bool cursorVisible_ = true;
    bool trackingCancelled_ = false;
    bool menuTracking_ = false;
    bool menuCancelled_ = false;
    bool menuPressed_ = false;
    uint16_t physicalModifiers_ = 0;
};

}
