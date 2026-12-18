#include <config/front-ends/ptos/surfaces.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>

namespace Executor::Ptos
{
namespace
{

struct TestMapping : Mapping
{
    TestMapping(SurfaceLayout layout, int& count)
        : Mapping(layout, new uint8_t[size_t(layout.stride) * layout.height]), count(count)
    {
        std::fill_n(pixels, size_t(layout.stride) * layout.height, 0xee);
        ++count;
    }

    ~TestMapping() override
    {
        --count;
        delete[] pixels;
    }

    int& count;
};

struct State
{
    struct Window
    {
        WindowRect bounds;
        bool visible = false;
        const Mapping* mapping = nullptr;
    };

    std::map<int32_t, Window> windows;
    int mappings = 0;
    uint32_t front = 0;
    uint32_t focus = 0;
    int raises = 0;
};

class TestSystem : public WindowSystem
{
public:
    explicit TestSystem(State& state) : state(state) {}
    std::unique_ptr<Mapping> allocate(SurfaceLayout layout) override
    {
        if(failAllocation)
            return nullptr;
        return std::make_unique<TestMapping>(layout, state.mappings);
    }

    std::optional<NativeWindow> create(WindowRect bounds) override
    {
        const auto handle = next++;
        state.windows.emplace(handle, State::Window{bounds});
        return NativeWindow{handle, publicId(handle)};
    }

    static uint32_t publicId(int32_t handle) { return 100 + handle; }

    bool configure(int32_t handle, WindowRect bounds) override
    {
        if(failConfigure)
            return false;
        state.windows.at(handle).bounds = bounds;
        return true;
    }

    bool bind(int32_t handle, const Mapping& mapping) override
    {
        if(failBind)
            return false;
        state.windows.at(handle).mapping = &mapping;
        return true;
    }

    bool show(int32_t handle) override
    {
        if(ownsFocus())
            state.focus = publicId(handle);
        state.windows.at(handle).visible = true;
        state.front = publicId(handle);
        return true;
    }
    bool hide(int32_t handle) override
    {
        state.windows.at(handle).visible = false;
        return true;
    }
    bool destroy(int32_t handle) override { return state.windows.erase(handle) == 1; }
    bool raise(int32_t handle, bool activateAcrossSessions) override
    {
        if(activateAcrossSessions || ownsFocus())
            state.focus = publicId(handle);
        state.front = publicId(handle);
        ++state.raises;
        return true;
    }
    uint32_t frontWindow() override { return state.front; }
    bool focused(int32_t handle) override { return state.focus == publicId(handle); }
    bool lockDisplay() override
    {
        EXPECT_FALSE(locked);
        return locked = true;
    }
    void unlockDisplay() override
    {
        EXPECT_TRUE(locked);
        locked = false;
    }

    bool ownsFocus() const
    {
        return std::ranges::any_of(state.windows, [&](const auto& entry) {
            return entry.second.visible && state.focus == publicId(entry.first);
        });
    }

    State& state;
    int32_t next = 0;
    bool failAllocation = false, failConfigure = false, failBind = false, locked = false;
};

WindowSurface window(WindowId id, WindowRect bounds, WindowRole role = WindowRole::application)
{
    return {id, role, true, false, {}, bounds, {bounds}, {bounds}, {}};
}

std::array<uint8_t, 4> pixel(const Mapping& mapping, int x, int y)
{
    const auto* address = mapping.pixels + y * mapping.layout.stride + x * 4;
    return {address[0], address[1], address[2], address[3]};
}

class PtosSurfacesTest : public testing::Test
{
protected:
    State state;
    TestSystem* system = nullptr;
    uint32_t colour = 0xff123456;
    std::unique_ptr<RetainedWindows> retained;

    void SetUp() override
    {
        auto backend = std::make_unique<TestSystem>(state);
        system = backend.get();
        retained = std::make_unique<RetainedWindows>(std::move(backend),
            [this](WindowId, WindowRect rect, std::vector<uint32_t>& out) {
                out.assign((rect.right - rect.left) * (rect.bottom - rect.top), colour);
            });
    }

    void present(std::vector<WindowSurface> windows, std::vector<WindowDamage> damage = {})
    {
        ASSERT_TRUE(retained->present(std::make_shared<const WindowFrame>(
            WindowFrame{std::move(windows), std::move(damage)})));
    }
};

TEST_F(PtosSurfacesTest, RetainsIndependentWindowsAndWritesPaddedBgrxRows)
{
    const auto back = window(1, {0, 0, 13, 17});
    const auto front = window(2, {5, 5, 20, 25}, WindowRole::dialog);
    present({back});
    ASSERT_EQ(state.windows.size(), 1);
    const auto* backMapping = state.windows.at(0).mapping;
    ASSERT_NE(backMapping, nullptr);
    EXPECT_EQ(backMapping->layout.stride, 128);
    EXPECT_EQ(pixel(*backMapping, 16, 8), (std::array<uint8_t, 4>{0x56,0x34,0x12,0}));
    EXPECT_EQ(backMapping->pixels[17 * 4 + 8 * 128], 0xee);

    colour = 0xff00ff80;
    present({front, back}, {{back.id, back.structure}});
    ASSERT_EQ(state.mappings, 2);
    EXPECT_EQ(pixel(*state.windows.at(1).mapping, 1, 1),
              (std::array<uint8_t, 4>{0x80,0xff,0,0}));
    EXPECT_EQ(pixel(*backMapping, 6, 6), (std::array<uint8_t, 4>{0x80,0xff,0,0}));
    EXPECT_EQ(pixel(*backMapping, 2, 2), (std::array<uint8_t, 4>{0x80,0xff,0,0}));

    auto hidden = front;
    hidden.visible = false;
    for(int i = 0; i < 3; ++i)
    {
        present({hidden, back});
        EXPECT_FALSE(state.windows.at(1).visible);
        present({front, back});
        EXPECT_TRUE(state.windows.at(1).visible);
        EXPECT_EQ(state.mappings, 2);
    }
    present({back});
    EXPECT_EQ(state.mappings, 1);
    retained.reset();
    EXPECT_TRUE(state.windows.empty());
    EXPECT_EQ(state.mappings, 0);
}

TEST_F(PtosSurfacesTest, FailedResizePreservesGeometryPixelsAndBinding)
{
    const auto original = window(1, {0, 0, 10, 10});
    const auto larger = window(1, {5, 5, 20, 22});
    present({original});
    const auto* mapping = state.windows.at(0).mapping;
    colour = 0xff780020;

    for(bool* failure : {&system->failAllocation, &system->failBind, &system->failConfigure})
    {
        *failure = true;
        present({larger});
        *failure = false;
        EXPECT_EQ(state.windows.at(0).bounds, original.contentBounds);
        EXPECT_EQ(state.windows.at(0).mapping, mapping);
        EXPECT_EQ(state.mappings, 1);
        EXPECT_FALSE(system->locked);
    }

    retained->retry();
    const auto& resized = state.windows.at(0);
    EXPECT_EQ(resized.bounds, larger.contentBounds);
    EXPECT_NE(resized.mapping, mapping);
    EXPECT_EQ(state.mappings, 1);
    EXPECT_EQ(pixel(*resized.mapping, 16, 14), (std::array<uint8_t, 4>{0x20,0,0x78,0}));
}

TEST_F(PtosSurfacesTest, FailedInitialBindReleasesTheMappingAndWindow)
{
    system->failBind = true;
    present({window(1, {0, 0, 10, 10})});
    EXPECT_EQ(state.mappings, 0);
    EXPECT_TRUE(state.windows.empty());
    system->failBind = false;
    retained->retry();
    EXPECT_EQ(state.mappings, 1);
    EXPECT_TRUE(state.windows.at(1).visible);
}

TEST_F(PtosSurfacesTest, UpdatesLeaveAForeignFrontWindowInPlace)
{
    const auto first = window(1, {0, 0, 10, 10});
    const auto second = window(2, {5, 5, 15, 15});
    present({first, second});
    ASSERT_EQ(state.front, system->publicId(1));
    ASSERT_TRUE(retained->activate(first.id));
    present({second, first});
    EXPECT_EQ(state.front, system->publicId(0));
    ASSERT_EQ(state.raises, 2);

    state.front = 999;
    present({first, second});
    EXPECT_EQ(state.front, 999u);
    EXPECT_EQ(state.raises, 2);

    // A windowless desktop can own keyboard focus with a Mac window
    // still at the top of the visible window stack.
    state.front = system->publicId(1);
    state.focus = 999;
    present({second, first});
    EXPECT_EQ(state.front, system->publicId(1));
    EXPECT_EQ(state.focus, 999u);
    EXPECT_EQ(state.raises, 2);
}

TEST_F(PtosSurfacesTest, ShowingAndReopeningInTheBackgroundPreservesKeyboardFocus)
{
    const auto win = window(1, {0, 0, 10, 10});
    state.focus = 999;
    present({win});
    EXPECT_EQ(state.front, system->publicId(0));
    EXPECT_EQ(state.focus, 999u);
    EXPECT_EQ(retained->focusedWindow(), 0u);

    auto hidden = win;
    hidden.visible = false;
    present({hidden});
    present({win});
    EXPECT_EQ(state.focus, 999u);
    ASSERT_TRUE(retained->activate(win.id));
    EXPECT_EQ(retained->focusedWindow(), win.id);
}

}
}
