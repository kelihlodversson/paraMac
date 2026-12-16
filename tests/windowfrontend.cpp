#include <gtest/gtest.h>
#include <base/common.h>
#include <DialogMgr.h>
#include <quickdraw/cquick.h>
#include <quickdraw/region.h>
#include <wind/wind.h>
#include <wind/windFrontend.h>
#include <vdriver/vdriver.h>

#include <algorithm>

namespace Executor
{
namespace
{

class MockWindowFrontend : public WindowFrontend
{
public:
    bool present(std::shared_ptr<const WindowFrame> frame) override
    {
        frames.push_back(std::move(frame));
        return acceptFrames;
    }

    std::vector<std::shared_ptr<const WindowFrame>> frames;
    bool acceptFrames = true;
};

class WindowFrontendTest : public testing::Test
{
protected:
    std::shared_ptr<MockWindowFrontend> mock = std::make_shared<MockWindowFrontend>();

    void SetUp() override
    {
        SetPort(wmgr_port);
        setWindowFrontend(mock);
        ASSERT_FALSE(mock->frames.empty());
    }

    void TearDown() override
    {
        setWindowFrontend(nullptr);
        if(dialog)
            DisposeDialog(dialog);
        for(auto window : windows)
            DisposeWindow(window);
    }

    const WindowFrame& frame() const { return *mock->frames.back(); }

    std::vector<WindowId> windowOrder() const
    {
        std::vector<WindowId> order;
        for(const auto& surface : frame().surfaces)
            if(surface.role == WindowRole::application || surface.role == WindowRole::dialog
               || surface.role == WindowRole::palette)
                order.push_back(surface.id);
        return order;
    }

    const WindowSurface& surface(WindowId id) const
    {
        return *std::ranges::find(frame().surfaces, id, &WindowSurface::id);
    }

    WindowPtr newWindow(const Rect& bounds, bool visible, WindowPtr behind,
                        void* storage = nullptr, INTEGER procId = 0)
    {
        const unsigned char title[] = {3, 'O', 'n', 'e'};
        auto window = NewWindow(storage, &bounds, title, visible, procId, behind, true, 0);
        windows.push_back(window);
        return window;
    }

    void dispose(WindowPtr window)
    {
        std::erase(windows, window);
        DisposeWindow(window);
    }

    std::vector<WindowPtr> windows;
    DialogPtr dialog = nullptr;
};

TEST_F(WindowFrontendTest, WindowManagerLifecycleAndPointerReuse)
{
    const Rect firstBounds{42, 30, 130, 180};
    auto storage = NewPtrClear(sizeof(WindowRecord));
    auto first = newWindow(firstBounds, true, (WindowPtr)-1, storage);
    ASSERT_EQ(windowOrder().size(), 1);
    const WindowId firstId = windowOrder().front();
    const auto original = mock->frames.back();
    EXPECT_EQ(surface(firstId).contentBounds, (WindowRect{42, 30, 130, 180}));
    EXPECT_TRUE(surface(firstId).visible);
    EXPECT_TRUE(surface(firstId).active);

    const Rect secondBounds{88, 102, 210, 220};
    auto second = newWindow(secondBounds, false, (WindowPtr)-1);
    ASSERT_EQ(windowOrder().size(), 2);
    const WindowId secondId = windowOrder().front();
    EXPECT_NE(firstId, secondId);
    EXPECT_EQ(windowOrder(), (std::vector{secondId, firstId}));
    EXPECT_FALSE(surface(secondId).visible);

    MoveWindow(second, 110, 97, false);
    SizeWindow(second, 140, 80, true);
    EXPECT_FALSE(surface(secondId).visible);
    EXPECT_EQ(surface(secondId).contentBounds, (WindowRect{97, 110, 177, 250}));

    const auto beforeShow = mock->frames.size();
    ShowWindow(second);
    EXPECT_EQ(mock->frames.size(), beforeShow + 1);
    EXPECT_TRUE(surface(secondId).visible);
    EXPECT_TRUE(surface(secondId).active);
    EXPECT_FALSE(surface(firstId).active);

    MoveWindow(second, 115, 105, false);
    SizeWindow(second, 130, 85, true);
    EXPECT_EQ(surface(secondId).contentBounds, (WindowRect{105, 115, 190, 245}));
    EXPECT_TRUE(surface(secondId).active);

    SendBehind(second, first);
    EXPECT_EQ(windowOrder(), (std::vector{firstId, secondId}));
    EXPECT_TRUE(surface(firstId).active);
    BringToFront(second);
    EXPECT_EQ(windowOrder(), (std::vector{secondId, firstId}));
    EXPECT_FALSE(surface(secondId).active);
    SelectWindow(first);
    HideWindow(first);
    EXPECT_FALSE(surface(firstId).visible);
    EXPECT_TRUE(surface(secondId).active);

    const unsigned char title[] = {3, 'T', 'w', 'o'};
    SetWTitle(second, title);
    EXPECT_EQ(surface(secondId).title, U"Two");
    const auto oldFirst = std::ranges::find(original->surfaces, firstId, &WindowSurface::id);
    ASSERT_NE(oldFirst, original->surfaces.end());
    EXPECT_TRUE(oldFirst->visible);
    EXPECT_EQ(oldFirst->title, U"One");

    // CloseWindow unlinks the record without freeing caller-supplied storage.
    // Reopen that exact address within one publication scope.
    {
        WindowUpdateScope update;
        std::erase(windows, first);
        CloseWindow(first);
        EXPECT_EQ(newWindow(firstBounds, true, (WindowPtr)-1, storage), first);
    }
    ASSERT_EQ(windowOrder().size(), 2);
    const WindowId replacement = windowOrder().front();
    EXPECT_NE(replacement, firstId);
    EXPECT_NE(replacement, secondId);
    dispose(second);
    EXPECT_EQ(windowOrder(), (std::vector{replacement}));
    dispose(first);
    EXPECT_TRUE(windowOrder().empty());
}

TEST_F(WindowFrontendTest, WindowRegionsAndDamageUseGuestScreenCoordinates)
{
    const Rect bounds{60, 40, 160, 140};
    const auto window = newWindow(bounds, true, (WindowPtr)-1);
    const WindowId id = windowOrder().front();
    ThePortGuard guard((GrafPtr)window);

    BeginUpdate(window);
    EndUpdate(window);
    const Rect local{5, 6, 15, 16};
    InvalRect(&local);
    EXPECT_EQ(surface(id).update, (WindowRegion{{65, 46, 75, 56}}));
    const auto invalidated = mock->frames.back();
    ValidRect(&local);
    EXPECT_TRUE(surface(id).update.empty());
    EXPECT_FALSE(invalidated->surfaces.back().update.empty());

    auto shape = NewRgn();
    auto piece = NewRgn();
    SetRectRgn(shape, 40, 60, 60, 80);
    SetRectRgn(piece, 80, 60, 100, 80);
    UnionRgn(shape, piece, shape);
    DisposeRgn(piece);

    // Model a WDEF's nonrectangular structure and keep a snapshot after the
    // guest handle has been released.
    CopyRgn(shape, WINDOW_STRUCT_REGION(window));
    DisposeRgn(shape);
    vdriver->updateScreen(65, 50, 75, 90);
    EXPECT_EQ(surface(id).structure, (WindowRegion{{60, 40, 80, 60}, {60, 80, 80, 100}}));
    const auto damage = std::ranges::find(frame().damage, id, &WindowDamage::id);
    ASSERT_NE(damage, frame().damage.end());
    EXPECT_EQ(damage->region, (WindowRegion{{65, 50, 75, 60}, {65, 80, 75, 90}}));
}

TEST_F(WindowFrontendTest, SpecialRegionsKeepCompleteRows)
{
    const Rect bounds{60, 40, 100, 100};
    const INTEGER rows[] = {
        CW_RAW(INTEGER{60}), 40, 60, 80, 100, RGN_STOP,
        CW_RAW(INTEGER{80}), 50, 85, RGN_STOP,
        CW_RAW(INTEGER{100}), RGN_STOP,
        RGN_STOP_X
    };
    auto shape = NewRgn();
    const auto size = RGN_SMALL_SIZE + sizeof(rows);
    SetHandleSize((Handle)shape, size);
    RGN_SET_SIZE_AND_SPECIAL(shape, size, true);
    RGN_BBOX(shape) = bounds;
    std::copy(std::begin(rows), std::end(rows), RGN_DATA(shape));
    windowFrontendDragOutline(shape);
    DisposeRgn(shape);
    EXPECT_EQ(frame().surfaces.front().structure,
              (WindowRegion{{60, 40, 80, 60}, {60, 80, 80, 100}, {80, 50, 100, 85}}));
    windowFrontendDragOutline(nullptr);
}

TEST_F(WindowFrontendTest, DialogPaletteMenuAndTransientSurfaces)
{
    const Rect bounds{60, 40, 160, 140};
    const unsigned char title[] = {6, 'D', 'i', 'a', 'l', 'o', 'g'};
    const auto beforeDialog = mock->frames.size();
    dialog = NewDialog(nullptr, &bounds, title, true, 1, (WindowPtr)-1, false, 0, nullptr);
    ASSERT_NE(dialog, nullptr);
    EXPECT_EQ(mock->frames.size(), beforeDialog + 1);
    const WindowId dialogId = windowOrder().front();
    EXPECT_EQ(surface(dialogId).role, WindowRole::dialog);

    constexpr INTEGER floatProc = 1985;
    newWindow(bounds, false, (WindowPtr)-1, nullptr, floatProc);
    EXPECT_EQ(surface(windowOrder().front()).role, WindowRole::palette);

    ASSERT_FALSE(frame().surfaces.empty());
    EXPECT_NE(std::ranges::find(frame().surfaces, WindowRole::menuBar, &WindowSurface::role),
              frame().surfaces.end());
    ROMlib_rootless_openmenu(bounds);
    ASSERT_EQ(frame().surfaces.front().role, WindowRole::menu);
    const WindowId menuId = frame().surfaces.front().id;
    ROMlib_rootless_openmenu(bounds);
    EXPECT_NE(frame().surfaces.front().id, menuId);
    ROMlib_rootless_closemenu();
    EXPECT_EQ(frame().surfaces.front().id, menuId);

    const auto outline = NewRgn();
    RectRgn(outline, &bounds);
    windowFrontendDragOutline(outline);
    ASSERT_EQ(frame().surfaces.front().role, WindowRole::dragOutline);
    const auto outlineId = frame().surfaces.front().id;
    OffsetRgn(outline, 5, 0);
    windowFrontendDragOutline(outline);
    DisposeRgn(outline);
    EXPECT_EQ(frame().surfaces.front().id, outlineId);
    EXPECT_EQ(frame().surfaces.front().structure, (WindowRegion{{60, 45, 160, 145}}));
    windowFrontendDragOutline(nullptr);
    EXPECT_EQ(frame().surfaces.front().id, menuId);
    ROMlib_rootless_closemenu();
    EXPECT_NE(std::ranges::find(frame().surfaces, dialogId, &WindowSurface::id),
              frame().surfaces.end());
}

TEST_F(WindowFrontendTest, DetachingARejectingFrontendDoesNotInterruptWindowOperations)
{
    const Rect bounds{60, 40, 160, 140};
    mock->acceptFrames = false;
    const auto window = newWindow(bounds, true, (WindowPtr)-1);
    const auto delivered = mock->frames.size();
    HideWindow(window);
    EXPECT_FALSE(WINDOW_VISIBLE(window));
    EXPECT_EQ(mock->frames.size(), delivered);

    mock->acceptFrames = true;
    setWindowFrontend(mock);
    EXPECT_EQ(mock->frames.size(), delivered + 1);
    const auto order = windowOrder();
    ASSERT_EQ(order.size(), 1);
    EXPECT_FALSE(surface(order.front()).visible);
}

}
}
