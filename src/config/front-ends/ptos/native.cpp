#include "surfaces.h"
#include "input.h"

#if !__has_include(<cuisbind.h>) || !__has_include(<cdisbind.h>)
#error Set PTOS_NATIVE_INCLUDE_DIR to the pTOS public include directory when the SDK lacks CUIS/CDIS headers.
#endif

#include <cdisbind.h>
#include <cuisbind.h>
#include <cuis_poll.h>
#include <aes_message_abi.h>
#include <fpoll_abi.h>
#include <native_fd_abi.h>
#include <mform.h>
#include <mint/mintbind.h>
#include <mint/osbind.h>
#include <mman.h>
#include <user_callback.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cerrno>
#include <cstring>

namespace Executor::Ptos
{
namespace
{

std::atomic<int> wheelDelta{0};
static_assert(decltype(wheelDelta)::is_always_lock_free);

void wheelCallback(int16_t, int16_t amount)
{
#if defined(__x86_64__)
    // PS/2 reports negative deltas for wheel-up. VirtIO reports positive.
    wheelDelta.fetch_sub(amount, std::memory_order_relaxed);
#else
    wheelDelta.fetch_add(amount, std::memory_order_relaxed);
#endif
}

int32_t call(ULONG operation, UQUAD a = 0, UQUAD b = 0, UQUAD c = 0,
             UQUAD d = 0, UQUAD e = 0, UQUAD f = 0)
{
    return cuis_native_call(operation, a, b, c, d, e, f);
}

UQUAD coordinate(int value)
{
    return static_cast<int64_t>(value);
}

class SharedSurface final : public Mapping
{
public:
    SharedSurface(SurfaceLayout layout, uint8_t* pixels, int32_t fd)
        : Mapping(layout, pixels), fd(fd) {}

    ~SharedSurface() override
    {
        trap_1_wll(GEMDOS_MUNMAP, reinterpret_cast<long>(pixels), layout.stride * layout.height);
        Fclose(fd);
    }

    const int32_t fd;
};

class NativeWindowSystem final : public WindowSystem, public InputSource
{
public:
    NativeWindowSystem(int32_t session, WindowRect display) : session_(session), display_(display) {}
    ~NativeWindowSystem() override
    {
        if(wheelRegistered_)
        {
            ULONG ignored;
            user_callback_call(USER_CALLBACK_POINTER_EXCHANGE, USER_POINTER_WHEEL,
                               previousWheel_, reinterpret_cast<uintptr_t>(&ignored));
        }
        takeWheel();
        disarm();
        if(keyboardFd_ >= 0)
            Fclose(keyboardFd_);
        call(CUIS_ENDPOINT_FD, session_, CUIS_FD_RELEASE);
        call(CUIS_SESSION_END, session_);
    }

    bool openInput()
    {
        waitFd_ = call(CUIS_ENDPOINT_FD, session_, CUIS_FD_ACQUIRE);
        if(waitFd_ < 0)
            return false;
        keyboardFd_ = trap_1_wll(GEMDOS_FOPEN32,
                                 reinterpret_cast<long>(KBD_PATH), 0x0100); // GEMDOS_O_NDELAY
        if(keyboardFd_ < 0)
            return false;
        const ULONG session = session_;
        if(trap_1_wlll(GEMDOS_FCNTL32, keyboardFd_,
                       reinterpret_cast<long>(&session), KBD_BIND_SESSION) < 0)
            return false;
        const auto mailbox = call(CUIS_ENDPOINT_FD, session_, CUIS_FD_MESSAGE,
                                  reinterpret_cast<uintptr_t>(&mailboxBinding_));
        if(mailbox < 0 || !mailboxBinding_)
            return false;
        messageFd_ = call(CUIS_ENDPOINT_FD, session_, CUIS_FD_RECEIVER);
        if(messageFd_ != mailbox)
            return false;
        takeWheel();
        wheelRegistered_ = user_callback_call(USER_CALLBACK_POINTER_EXCHANGE, USER_POINTER_WHEEL,
                                             reinterpret_cast<uintptr_t>(&wheelCallback),
                                             reinterpret_cast<uintptr_t>(&previousWheel_)) == 0;
        return true;
    }

    InputSource* input() override { return this; }

    std::optional<InputSample> poll(int milliseconds) override
    {
        if(!generation_ && !arm())
        {
            if(milliseconds)
                trap_1_wllll(GEMDOS_FPOLL_TIME64, 0, 0, 0, milliseconds);
            return std::nullopt;
        }

        PTOS_BOUND_POLLFD descriptors[] = {
            {{waitFd_, PTOS_POLLIN | PTOS_POLL_EXACT_BINDING, 0}, binding_},
            {{keyboardFd_, PTOS_POLLIN, 0}, 0}
        };
        const auto ready = trap_1_wllll(GEMDOS_FPOLL_TIME64, reinterpret_cast<long>(descriptors),
                                       PTOS_POLL_BINDINGS | 2, 0, milliseconds);
        if(ready == 0 || ready == -EINTR)
            return std::nullopt;
        if(ready < 0)
        {
            disarm();
            return std::nullopt;
        }

        InputSample sample{};
        if(descriptors[0].pollfd.revents & PTOS_POLLIN)
        {
            CUIS_POLL_RESULT result{};
            CUIS_POLL_COMMIT commit{generation_, reinterpret_cast<uintptr_t>(&result)};
            const auto bytes = control(CUIS_FD_COMMIT, &commit);
            if(bytes != sizeof(result) || result.generation != generation_)
                disarm();
            else
            {
                generation_ = 0;
                sample.pointer = {result.x, result.y, result.buttons, result.modifiers};
                sample.buttonChanged = (result.events & CUIS_READY_BUTTON) != 0;
                sample.captureLost = (result.events & CUIS_READY_CAPTURE_LOST) != 0;
                sample.notices = (result.events & CUIS_READY_NOTICE) != 0;
                if(sample.buttonChanged)
                    buttons_ = result.buttons;
                else if(sample.captureLost)
                    buttons_ = 0;
            }
        }
        else if(descriptors[0].pollfd.revents)
            disarm();

        if(descriptors[1].pollfd.revents & (PTOS_POLLIN | PTOS_POLLERR))
        {
            KBD_STATE state{};
            const auto bytes = trap_1_wlll(GEMDOS_FREAD32, keyboardFd_, sizeof(state),
                                          reinterpret_cast<long>(&state));
            if(bytes == sizeof(state) && kbd_valid_record(&state))
                sample.keyboard = state;
            else if(bytes == -EOVERFLOW)
                sample.keyboardOverflow = true;
        }
        if(sample.buttonChanged || sample.captureLost || sample.notices || sample.keyboard || sample.keyboardOverflow)
            return sample;
        return std::nullopt;
    }

    std::optional<PointerState> pointer() override
    {
        LONG x, y, buttons, modifiers;
        if(call(CUIS_INPUT_STATE, session_, reinterpret_cast<uintptr_t>(&x),
                reinterpret_cast<uintptr_t>(&y), reinterpret_cast<uintptr_t>(&buttons),
                reinterpret_cast<uintptr_t>(&modifiers), CUIS_INPUT_EXTENDED_MODIFIERS) != 0)
            return std::nullopt;
        return PointerState{x, y, uint32_t(buttons), uint32_t(modifiers)};
    }

    int32_t windowAt(int x, int y) override
    {
        return call(CUIS_WINDOW_AT, coordinate(x), coordinate(y));
    }

    std::optional<uint32_t> takeActivation() override
    {
        std::optional<uint32_t> activation;
        const auto state = pointer();
        const auto hovered = state ? windowAt(state->x, state->y) : -1;
        drainMailbox();
        for(unsigned i = 0; i < 2 * CUIS_WINDOWS_PER_SESSION; ++i)
        {
            CUIS_NOTICE_STATE notice{};
            const auto kind = call(CUIS_NOTICE_PEEK, session_, reinterpret_cast<uintptr_t>(&notice));
            if(kind <= 0)
                break;

            // CDIS retains the surface on exposure. Acknowledge redraws too,
            // so that they cannot keep the endpoint perpetually readable.
            WORD message[PTOS_AES_WORD_MESSAGE_SIZE / sizeof(WORD)]{};
            const auto status = call(CUIS_NOTICE_PUBLISH, session_, notice.window, kind,
                                     notice.sequence, reinterpret_cast<uintptr_t>(message), sizeof(message));
            if(status < 0)
                break;
            drainMailbox();
            if(kind == CUIS_NOTICE_ACTIVATE && (!activation || int32_t(notice.identifier) == hovered))
                activation = notice.identifier;
        }
        return activation;
    }

    int takeWheel() override
    {
        return wheelDelta.exchange(0, std::memory_order_relaxed);
    }

    void cursor(const char* data, const uint16_t* mask, int x, int y) override
    {
        alignas(4) MFORM form{};
        form.mf_xhot = x;
        form.mf_yhot = y;
        form.mf_nplanes = 1;
        form.mf_bg = 0; // White.
        form.mf_fg = 1; // Black.
        const auto* image = reinterpret_cast<const uint8_t*>(data);
        const auto* opaque = reinterpret_cast<const uint8_t*>(mask);
        for(int row = 0; row < 16; ++row)
        {
            form.mf_data[row] = (uint16_t(image[2 * row]) << 8) | image[2 * row + 1];
            form.mf_mask[row] = (uint16_t(opaque[2 * row]) << 8) | opaque[2 * row + 1];
        }
        call(CUIS_POINTER_UPDATE, session_, CUIS_POINTER_FORM, reinterpret_cast<uintptr_t>(&form));
    }

    void showCursor(bool show) override
    {
        call(CUIS_POINTER_UPDATE, session_, show ? CUIS_POINTER_SHOW_RESET : CUIS_POINTER_HIDE);
    }

    std::unique_ptr<Mapping> allocate(SurfaceLayout layout) override
    {
        return allocateSurface(layout, CDIS_XRGB8888_LE);
    }

    void trackingOutline(const WindowSurface* outline) override
    {
        WindowRect bounds{};
        if(outline)
        {
            const auto& source = outline->contentBounds;
            bounds = {std::max(source.top, display_.top), std::max(source.left, display_.left),
                      std::min(source.bottom, display_.bottom), std::min(source.right, display_.right)};
        }
        if(bounds.top >= bounds.bottom || bounds.left >= bounds.right)
        {
            if(outlineMask_)
            {
                call(CUIS_TRACKING_PREVIEW, session_, CUIS_SURFACE_DETACH);
                outlineMask_.reset();
                outlineShape_.clear();
            }
            return;
        }

        WindowRegion shape;
        for(const auto& rect : outline->structure)
        {
            const WindowRect clip{std::max(rect.top, bounds.top) - bounds.top,
                                  std::max(rect.left, bounds.left) - bounds.left,
                                  std::min(rect.bottom, bounds.bottom) - bounds.top,
                                  std::min(rect.right, bounds.right) - bounds.left};
            if(clip.top < clip.bottom && clip.left < clip.right)
                shape.push_back(clip);
        }
        const auto width = bounds.right - bounds.left;
        const auto height = bounds.bottom - bounds.top;
        std::unique_ptr<Mapping> replacement;
        if(!outlineMask_ || outlineShape_ != shape || outlineMask_->layout.width != width ||
           outlineMask_->layout.height != height)
        {
            replacement = allocateSurface({width, height, (width * 4 + 63) & ~63}, CDIS_INVERT_MASK_LE);
            if(!replacement)
                return;
            const auto stride = replacement->layout.stride;
            std::memset(replacement->pixels, 0, size_t(stride) * height);
            for(const auto& rect : shape)
                for(int y = rect.top; y < rect.bottom; ++y)
                    for(int x = rect.left; x < rect.right; ++x)
                        replacement->pixels[size_t(y) * stride + x * 4 + 3] = 0xff;
        }
        const auto& mask = static_cast<const SharedSurface&>(replacement ? *replacement : *outlineMask_);
        if(call(CUIS_TRACKING_PREVIEW, session_, mask.fd, coordinate(bounds.left), coordinate(bounds.top)) == 0 &&
           replacement)
        {
            outlineMask_ = std::move(replacement);
            outlineShape_ = std::move(shape);
        }
    }

    std::unique_ptr<Mapping> allocateSurface(SurfaceLayout layout, uint32_t format)
    {
        const CDIS_LAYOUT request{format, uint32_t(layout.width),
                                  uint32_t(layout.height), uint32_t(layout.stride)};
        const auto fd = cdis_call(CDIS_SURFACE_CREATE, &request, sizeof(request), 0);
        if(fd < 0)
            return nullptr;
        const long bytes = layout.height * layout.stride;
        const auto address = trap_1_wllllll(GEMDOS_MMAP, 0, bytes, PROT_READ | PROT_WRITE,
                                            MAP_SHARED, fd, 0);
        if(address <= 0)
        {
            Fclose(fd);
            return nullptr;
        }
        try
        {
            return std::make_unique<SharedSurface>(layout, reinterpret_cast<uint8_t*>(address), fd);
        }
        catch(...)
        {
            trap_1_wll(GEMDOS_MUNMAP, address, bytes);
            Fclose(fd);
            throw;
        }
    }

    std::optional<NativeWindow> create(WindowRect bounds) override
    {
        CUIS_WINDOW_FRAME frame{};
        frame.flags = CUIS_WINDOW_ACTIVATE;
        const auto handle = call(CUIS_WINDOW_CREATE, coordinate(bounds.left), coordinate(bounds.top),
                                 bounds.right - bounds.left, bounds.bottom - bounds.top,
                                 reinterpret_cast<uintptr_t>(&frame));
        if(handle < 0)
            return std::nullopt;
        return NativeWindow{handle, frame.identifier};
    }

    bool configure(int32_t handle, WindowRect bounds) override
    {
        return call(CUIS_WINDOW_CONFIGURE, handle, coordinate(bounds.left), coordinate(bounds.top),
                    bounds.right - bounds.left, bounds.bottom - bounds.top) == 0;
    }

    bool bind(int32_t handle, const Mapping& mapping) override
    {
        return call(CUIS_WINDOW_SURFACE, handle, static_cast<const SharedSurface&>(mapping).fd) == 0;
    }

    bool show(int32_t handle) override
    {
        return call(CUIS_WINDOW_PRESENT, handle, CUIS_WINDOW_SHOW, CUIS_WINDOW_ACTIVATE_IF_FOCUSED) == 0;
    }
    bool hide(int32_t handle) override { return call(CUIS_WINDOW_HIDE, handle) == 0; }
    bool destroy(int32_t handle) override { return call(CUIS_WINDOW_DESTROY, handle) == 0; }
    bool raise(int32_t handle, bool activateAcrossSessions) override
    {
        if(activateAcrossSessions)
            return call(CUIS_WINDOW_RAISE, handle) == 0;
        return call(CUIS_WINDOW_PRESENT, handle, CUIS_WINDOW_RAISE, CUIS_WINDOW_ACTIVATE_IF_FOCUSED) == 0;
    }
    bool focused(int32_t handle) override { return call(CUIS_FOCUS_QUERY, handle) == 1; }
    bool lockDisplay() override { return call(CUIS_DISPLAY_LOCK, session_, 1) == 0; }
    void unlockDisplay() override { call(CUIS_DISPLAY_LOCK, session_, 0); }

    uint32_t frontWindow() override
    {
        CUIS_DISPLAY_STATE state{};
        if(call(CUIS_DISPLAY_INFO, reinterpret_cast<uintptr_t>(&state)) != 0)
            return 0;
        return state.first_window;
    }

private:
    long control(short operation, const void* argument)
    {
        return trap_1_wlll(GEMDOS_FCNTL32, waitFd_, reinterpret_cast<long>(argument), operation);
    }

    bool arm()
    {
        const auto state = pointer();
        if(!state)
            return false;
        CUIS_POLL_REQUEST request{};
        request.size = sizeof(request);
        request.session = ULONG(session_) + 1;
        request.events = CUIS_READY_BUTTON | CUIS_READY_RECT1 | CUIS_READY_NOTICE | CUIS_READY_CAPTURE_LOST;
        request.flags = CUIS_POLL_EXTENDED_MODIFIERS;
        request.button_mask = 1;
        request.button_state = buttons_;
        request.invert = 1;
        request.clicks = 1;
        request.rect[0] = {state->x, state->y, 1, 1, 1};
        if(control(CUIS_FD_ARM, &request) < 0)
            return false;
        generation_ = request.generation;
        binding_ = request.binding;
        if(!generation_ || !binding_)
        {
            disarm();
            return false;
        }
        return true;
    }

    void disarm()
    {
        if(generation_)
        {
            control(CUIS_FD_DISARM, &generation_);
            generation_ = 0;
        }
    }

    void drainMailbox()
    {
        // The only messages ParaMac publishes here are acknowledgements.
        // No Toolbox event may be dispatched while consuming native records.
        for(unsigned i = 0; i < CUIS_WINDOWS_PER_SESSION; ++i)
        {
            uint8_t frame[PTOS_AES_HEADER_SIZE + PTOS_AES_WORD_MESSAGE_SIZE];
            PTOS_SOCKET_IOV iov{reinterpret_cast<uintptr_t>(frame), sizeof(frame)};
            PTOS_SOCKET_RECORD record{};
            record.message.iov = reinterpret_cast<uintptr_t>(&iov);
            record.message.iovlen = 1;
            record.binding_low = ULONG(mailboxBinding_);
            record.binding_high = ULONG(mailboxBinding_ >> 32);
            if(trap_1_wlll(GEMDOS_FRECVMSG32, messageFd_, reinterpret_cast<long>(&record),
                           PTOS_MSG_DONTWAIT | PTOS_MSG_RECORD | PTOS_MSG_RESULT) <= 0)
                break;
        }
    }

    const int32_t session_;
    const WindowRect display_;
    std::unique_ptr<Mapping> outlineMask_;
    WindowRegion outlineShape_;
    int32_t waitFd_ = -1;
    int32_t messageFd_ = -1;
    int32_t keyboardFd_ = -1;
    UQUAD generation_ = 0, binding_ = 0, mailboxBinding_ = 0;
    uint32_t buttons_ = 0;
    ULONG previousWheel_ = 0;
    bool wheelRegistered_ = false;
};

}

std::unique_ptr<WindowSystem> openWindowSystem(WindowRect& display)
{
    CDIS_DISPLAY geometry{};
    const auto info = cdis_call(CDIS_DISPLAY_INFO, &geometry, sizeof(geometry), 0);
    if(info < 0 || !geometry.width || !geometry.height)
    {
        std::fprintf(stderr, "ParaMac: CDIS display unavailable (%ld)\n", long(info));
        return nullptr;
    }
    const auto session = call(CUIS_SESSION_START);
    if(session < 0)
    {
        std::fprintf(stderr, "ParaMac: could not start CUIS session (%ld)\n", long(session));
        return nullptr;
    }
    display = {0, 0, int(geometry.height), int(geometry.width)};
    try
    {
        auto system = std::make_unique<NativeWindowSystem>(session, display);
        if(!system->openInput())
        {
            std::fprintf(stderr, "ParaMac: could not open CUIS input endpoints\n");
            return nullptr;
        }
        return system;
    }
    catch(...)
    {
        call(CUIS_SESSION_END, session);
        throw;
    }
}

}
