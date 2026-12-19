#include "ptos.h"
#include "input.h"

#include <AppleEvents.h>
#include <ProcessMgr.h>
#include <quickdraw/windowRaster.h>
#include <rsys/keyboard.h>
#include <wind/windFrontend.h>
#include <ToolboxEvent.h>
#include <cuis.h>
#include <vdi_charmap.h>

#include <algorithm>
#include <filesystem>

namespace Executor
{
namespace
{

constexpr uint32_t leftButton = 1;
constexpr int focusIntervalMs = 10;

uint16_t macPointerModifiers(uint32_t modifiers)
{
    return ((modifiers & 3) ? shiftKey : 0) |
           ((modifiers & 4) ? ControlKey : 0) |
           ((modifiers & (CUIS_MOD_LEFT_ALT | CUIS_MOD_META)) ? cmdKey : 0) |
           ((modifiers & CUIS_MOD_RIGHT_ALT) ? optionKey : 0) |
           ((modifiers & CUIS_MOD_CAPS) ? alphaLock : 0);
}

uint8_t macKey(unsigned scan)
{
    switch(scan)
    {
        case 0x1d: case KBD_RIGHT_CONTROL: return MKV_LEFTCNTL;
        case 0x2a: case 0x36: return MKV_LEFTSHIFT;
        case 0x38: case KBD_LEFT_META: case KBD_RIGHT_META: return MKV_CLOVER;
        case KBD_RIGHT_ALT: return MKV_LEFTOPTION;
        case 0x3a: return MKV_CAPS;
        case KBD_F11: return MKV_F11;
        case KBD_F12: return MKV_F12;
        case KBD_KP_DIVIDE: case 0x65: return MKV_NUMDIVIDE;
        case KBD_KP_MULTIPLY: case 0x66: return MKV_NUMMULTIPLY;
        case KBD_KP_ENTER: return MKV_NUMENTER;
        case 0x47: return MKV_HOME;
        case 0x48: return MKV_UPARROW;
        case 0x4a: return MKV_NUMMINUS;
        case 0x4b: return MKV_LEFTARROW;
        case 0x4d: return MKV_RIGHTARROW;
        case 0x4e: return MKV_NUMPLUS;
        case 0x50: return MKV_DOWNARROW;
        case 0x52: case 0x62: return MKV_HELP;
        case 0x53: return MKV_DELFORWARD;
        case 0x61: return MKV_ESCAPE; // Atari Undo.
        case 0x67: return MKV_NUM7;
        case 0x68: return MKV_NUM8;
        case 0x69: return MKV_NUM9;
        case 0x6a: return MKV_NUM4;
        case 0x6b: return MKV_NUM5;
        case 0x6c: return MKV_NUM6;
        case 0x6d: return MKV_NUM1;
        case 0x6e: return MKV_NUM2;
        case 0x6f: return MKV_NUM3;
        case 0x70: return MKV_NUM0;
        case 0x71: return MKV_NUMPOINT;
        case 0x72: return MKV_NUMENTER;
        default: return scan <= 0x44 ? ibm_virt_to_mac_virt[scan] : 0xff;
    }
}

void sendQuitAppleEvent()
{
    ProcessSerialNumber process;
    if(GetCurrentProcess(&process) != noErr)
        return;

    AEAddressDesc target{};
    AppleEvent event{}, reply{};
    if(AECreateDesc(typeProcessSerialNumber, &process, sizeof(process), &target) != noErr)
        return;
    const auto error = AECreateAppleEvent(kCoreEventClass, kAEQuitApplication,
                                          &target, kAutoGenerateReturnID, kAnyTransactionID, &event);
    AEDisposeDesc(&target);
    if(error != noErr)
        return;
    // Let the application run its own Quit handler, including save dialogs.
    // ExitToShell unwinds to main. A handler that returns leaves the app alive.
    AESend(&event, &reply, kAEWaitReply, kAENormalPriority, kAEDefaultTimeout, nullptr, nullptr);
    AEDisposeDesc(&event);
    AEDisposeDesc(&reply);
}

}

bool PtosVideoDriver::setMode(int width, int height, int bpp, bool grayscale)
{
    if(!windows_)
    {
        auto system = Ptos::openWindowSystem(display_, [this](WindowRect bounds, auto& pixels) {
            captureARGB(Rect{int16_t(bounds.top), int16_t(bounds.left),
                             int16_t(bounds.bottom), int16_t(bounds.right)}, pixels);
        });
        if(!system)
            return false;
        windows_ = std::make_shared<Ptos::RetainedWindows>(std::move(system), readWindowFrontendPixels);
        enableWindowRasters(true);
        setWindowFrontend(windows_);
    }

    // The logical Macintosh screen lives in guest memory. CDIS reads the
    // independent window rasters and the guest menu layers.
    if(!width)
        width = this->width() ? this->width() : std::min(display_.right, 4095);
    if(!height)
        height = this->height() ? this->height() : std::min(display_.bottom, 32766);
    if(!bpp)
        bpp = 32;
    if(width > 4095 || height > 32766 || !isAcceptableMode(width, height, bpp, grayscale))
        return false;
    framebuffer_ = Framebuffer(width, height, bpp);
    std::fill_n(framebuffer_.data.get(), size_t(framebuffer_.rowBytes) * height, 0);
    framebuffer_.grayscale = grayscale;
    return true;
}

void PtosVideoDriver::noteUpdatesDone()
{
    if(windows_)
        windows_->retry();
}

bool PtosVideoDriver::beginMenuTracking()
{
    menuCancelled_ = !windows_ || !windows_->input()->beginMenuTracking();
    if(menuCancelled_)
        return false;
    menuTracking_ = true;
    menuPressed_ |= capture_ != 0;
    capture_ = 0;
    flushWindowFrontendScreenDamage();
    windows_->retryMenus();
    return true;
}

void PtosVideoDriver::endMenuTracking()
{
    if(menuTracking_)
    {
        windows_->input()->endMenuTracking();
        menuTracking_ = false;
    }
    if(menuPressed_)
    {
        callbacks_->mouseCaptureCancelled();
        menuPressed_ = false;
    }
    menuCancelled_ = false;
}

void PtosVideoDriver::pollInput(bool allowActivation)
{
    pumpInput(0, allowActivation);
    if(allowActivation && !pumping_ && shutdownReady_)
    {
        shutdownReady_ = false;
        auto& input = *windows_->input();
        if(const auto token = input.takeQuitRequest())
        {
            if(!capture_ && !menuTracking_ && !modalWindowFrontendId())
                sendQuitAppleEvent();
            input.refuseQuit(*token);
        }
    }
}

bool PtosVideoDriver::waitForInput()
{
    if(!windows_ || pumping_)
        return false;
    pumpInput(focusIntervalMs, false);
    return true;
}

std::optional<uint16_t> PtosVideoDriver::trackingModifiers() const
{
    if(capture_ || menuPressed_)
        return physicalModifiers_;
    return std::nullopt;
}

void PtosVideoDriver::cancelCapture()
{
    if(capture_)
    {
        capture_ = 0;
        trackingCancelled_ = true;
        callbacks_->mouseCaptureCancelled();
    }
}

void PtosVideoDriver::updateKeyboard(const Ptos::InputSample& sample)
{
    if(sample.keyboardOverflow)
    {
        if(!recovery_)
            callbacks_->keyboardReset();
        keys_.reset();
        armedKeys_.reset();
        recovery_ = 4;
        initialKeyboard_ = false;
        return;
    }
    if(!sample.keyboard)
        return;

    const auto& record = *sample.keyboard;
    const auto recovering = recovery_ != 0;
    if(recovering)
        --recovery_;
    if(record.bytes[0] & KBD_GLOBAL)
        return;
    if(record.bytes[0] & KBD_CANCEL)
    {
        if(!recovering)
            callbacks_->keyboardReset();
        keys_.reset();
        armedKeys_.reset();
        return;
    }

    std::bitset<128> current;
    for(unsigned physical = 1; physical < KBD_KEY_LIMIT; ++physical)
        if(kbd_down(&record, physical))
        {
            const auto key = macKey(physical);
            if(key != 0xff)
                current.set(key);
        }

    // Aliased host keys, such as the two Shifts, share one guest bit.
    // Apply modifier changes first so a new key uses the snapshot's layout.
    const auto stateOnly = recovering || initialKeyboard_;
    initialKeyboard_ = false;
    for(bool modifiers : {true, false})
        for(unsigned key = 0; key < current.size(); ++key)
        {
            const bool modifier = key == MKV_LEFTSHIFT || key == MKV_LEFTCNTL ||
                                  key == MKV_CLOVER || key == MKV_LEFTOPTION || key == MKV_CAPS;
            if(modifier != modifiers || current[key] == keys_[key])
                continue;
            const auto down = current[key];
            const bool escape = menuTracking_ && key == MKV_ESCAPE;
            if(escape && down && !stateOnly)
                menuCancelled_ = true;
            if(stateOnly || escape || (!down && !armedKeys_[key]))
                callbacks_->keyboardState(down, key);
            else
                callbacks_->keyboardEvent(down, key);
            armedKeys_[key] = down && !stateOnly && !escape;
        }
    keys_ = current;
}

void PtosVideoDriver::pumpInput(int milliseconds, bool allowActivation)
{
    if(!windows_ || pumping_)
        return;
    // Guest callbacks may enter Toolbox traps again. The outer frame owns
    // the committed sample and any activation it has taken from CUIS.
    struct PumpScope
    {
        bool& active;
        explicit PumpScope(bool& active) : active(active) { active = true; }
        ~PumpScope() { active = false; }
    } scope(pumping_);

    flushWindowFrontendScreenDamage();
    windows_->retryMenus();
    auto& input = *windows_->input();
    const auto sample = input.poll(milliseconds);
    if(sample && sample->shutdown)
        shutdownReady_ = true;
    const auto live = input.pointer();
    if(sample && sample->notices)
        if(const auto activation = input.takeActivation())
            requestedFocus_ = windows_->windowId(*activation);

    auto focus = windows_->focusedWindow();
    if(allowActivation && windowFrontendCanActivate() && !capture_ && !menuTracking_)
    {
        const auto modal = modalWindowFrontendId();
        if(requestedFocus_)
        {
            const auto target = modal ? modal : requestedFocus_;
            if(!windows_->visible(target) || windows_->activate(target))
            {
                requestedFocus_ = 0;
                focus = windows_->focusedWindow();
            }
        }
        if(focus && (!modal || focus == modal))
            if(auto window = windowForFrontendId(focus); window && window != FrontWindow())
                SelectWindow(window);
    }

    if((sample && sample->captureLost) || (capture_ && !windows_->visible(capture_)))
        cancelCapture();
    const bool active = focus != 0 || input.sessionFocused();
    if(menuTracking_ && (!active || (sample && sample->captureLost)))
        menuCancelled_ = true;
    if(active != focused_)
    {
        if(active)
            callbacks_->resumeEvent(false);
        else
        {
            callbacks_->suspendEvent(capture_ != 0 || menuPressed_);
        }
    }
    focused_ = active;

    if(sample && sample->surface)
    {
        const auto point = input.menuPointer();
        if(point && active && !modalWindowFrontendId() && !capture_ && !menuTracking_ &&
           !menuPressed_ && (point->buttons & leftButton) && input.menuBarOwns(point->y))
        {
            menuPressed_ = true;
            mouseX_ = point->x;
            mouseY_ = point->y;
            callbacks_->mouseButtonEvent(true, point->x, point->y, macPointerModifiers(point->modifiers));
        }
    }

    const auto wheel = input.takeWheel();
    if(!live && !sample)
        return;
    if(live)
        physicalModifiers_ = macPointerModifiers(live->modifiers);
    const auto pointer = sample && sample->buttonChanged ? sample->pointer
                         : live ? *live : sample->pointer;
    const auto hit = windows_->windowId(input.windowAt(pointer.x, pointer.y));
    const bool down = (pointer.buttons & leftButton) != 0;
    if(menuTracking_ || menuPressed_)
    {
        if(mouseX_ != pointer.x || mouseY_ != pointer.y)
        {
            mouseX_ = pointer.x;
            mouseY_ = pointer.y;
            callbacks_->mouseMoved(mouseX_, mouseY_);
        }
        if(down != menuPressed_ && (!menuTracking_ || (sample && sample->buttonChanged)))
        {
            menuPressed_ = down;
            callbacks_->mouseButtonEvent(down, pointer.x, pointer.y, macPointerModifiers(pointer.modifiers));
        }
        if(sample)
            updateKeyboard(*sample);
        return;
    }
    const bool deliverButton = sample && sample->buttonChanged && (down ? !capture_ && hit : capture_ != 0);
    if((hit || capture_) && (mouseX_ != pointer.x || mouseY_ != pointer.y))
    {
        mouseX_ = pointer.x;
        mouseY_ = pointer.y;
        if(!deliverButton)
            callbacks_->mouseMoved(mouseX_, mouseY_);
    }
    if(wheel && focus && (hit || capture_))
        callbacks_->mouseWheelEvent(0, wheel, pointer.x, pointer.y);
    if(deliverButton)
    {
        capture_ = down ? hit : 0;
        trackingCancelled_ = false;
        callbacks_->mouseButtonEvent(down, pointer.x, pointer.y, macPointerModifiers(pointer.modifiers));
    }
    if(sample)
        updateKeyboard(*sample);
}

void PtosVideoDriver::setCursor(char* data, uint16_t mask[16], int x, int y)
{
    if(windows_ && data && mask)
        windows_->input()->cursor(data, mask, x, y);
}

void PtosVideoDriver::setCursorVisible(bool show)
{
    if(windows_ && show != cursorVisible_)
    {
        windows_->input()->showCursor(show);
        cursorVisible_ = show;
    }
}

void PtosVideoDriver::setTitle(const std::string& name)
{
    if(!windows_)
        return;
    std::string label;
    for(auto character : std::filesystem::path(name).u32string())
    {
        if(character >= U'a' && character <= U'z')
            character -= U'a' - U'A';
        const auto atari = vdi_unicode_to_atari(character);
        label.push_back(atari < 0 ? '?' : char(atari));
        if(label.size() == 8)
            break;
    }
    windows_->input()->publishApplication(label.empty() ? "PARAMAC" : label);
}

void PtosVideoDriver::endEventLoop()
{
    endMenuTracking();
    cancelCapture();
    callbacks_->keyboardReset();
    if(focused_)
        callbacks_->suspendEvent();
    setWindowFrontend(nullptr);
    windows_.reset();
    enableWindowRasters(false);
}

}
