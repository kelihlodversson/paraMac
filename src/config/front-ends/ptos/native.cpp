#include "surfaces.h"

#if !__has_include(<cuisbind.h>) || !__has_include(<cdisbind.h>)
#error Set PTOS_NATIVE_INCLUDE_DIR to the pTOS public include directory when the SDK lacks CUIS/CDIS headers.
#endif

#include <cdisbind.h>
#include <cuisbind.h>
#include <mint/mintbind.h>
#include <mint/osbind.h>
#include <mman.h>

#include <cstdio>

namespace Executor::Ptos
{
namespace
{

int32_t call(ULONG operation, UQUAD a = 0, UQUAD b = 0, UQUAD c = 0,
             UQUAD d = 0, UQUAD e = 0)
{
    return cuis_native_call(operation, a, b, c, d, e, 0);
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

class NativeWindowSystem final : public WindowSystem
{
public:
    explicit NativeWindowSystem(int32_t session) : session_(session) {}
    ~NativeWindowSystem() override { call(CUIS_SESSION_END, session_); }

    std::unique_ptr<Mapping> allocate(SurfaceLayout layout) override
    {
        const CDIS_LAYOUT request{CDIS_XRGB8888_LE, uint32_t(layout.width),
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

    bool show(int32_t handle) override { return call(CUIS_WINDOW_SHOW, handle) == 0; }
    bool hide(int32_t handle) override { return call(CUIS_WINDOW_HIDE, handle) == 0; }
    bool destroy(int32_t handle) override { return call(CUIS_WINDOW_DESTROY, handle) == 0; }
    bool raise(int32_t handle) override { return call(CUIS_WINDOW_RAISE, handle) == 0; }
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
    const int32_t session_;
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
        return std::make_unique<NativeWindowSystem>(session);
    }
    catch(...)
    {
        call(CUIS_SESSION_END, session);
        throw;
    }
}

}
