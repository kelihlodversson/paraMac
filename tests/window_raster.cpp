#include <gtest/gtest.h>
#include <base/common.h>
#include <base/traps.impl.h>
#include <ControlMgr.h>
#include <quickdraw/cquick.h>
#include <quickdraw/windowRaster.h>
#include <wind/wind.h>
#include <wind/windFrontend.h>
#include <vdriver/vdriver.h>

#include <algorithm>

namespace Executor
{
namespace
{

constexpr uint32_t red = 0xffff0000;
constexpr uint32_t blue = 0xff0000ff;
constexpr uint32_t green = 0xff00ff00;

RGBColor rgb(uint32_t argb)
{
    return {uint16_t(((argb >> 16) & 255) * 257),
            uint16_t(((argb >> 8) & 255) * 257), uint16_t((argb & 255) * 257)};
}

uint32_t argb(RGBColor c)
{
    return 0xff000000u | (uint32_t(c.red) >> 8) << 16 | (uint32_t(c.green) >> 8) << 8
        | (uint32_t(c.blue) >> 8);
}

class MockFrontend final : public WindowFrontend
{
public:
    bool present(std::shared_ptr<const WindowFrame> next) override
    {
        frame = std::move(next);
        return true;
    }

    std::shared_ptr<const WindowFrame> frame;
};

}

LONGINT C_raster_test_wdef(INTEGER, WindowPtr window, INTEGER message, LONGINT)
{
    if(message == wDraw)
    {
        const auto left = PORT_RECT(window).left - PORT_BOUNDS(window).left;
        const auto top = PORT_RECT(window).top - PORT_BOUNDS(window).top;
        const Rect decoration{int16_t(top - 10), int16_t(left + 15),
                              int16_t(top - 4), int16_t(left + 22)};
        auto colour = rgb(green);
        RGBForeColor(&colour);
        PaintRect(&decoration);
    }
    return 0;
}
PASCAL_FUNCTION_PTR(raster_test_wdef);

namespace
{

class WindowRasterTest : public testing::Test
{
protected:
    std::shared_ptr<MockFrontend> mock = std::make_shared<MockFrontend>();
    std::vector<WindowPtr> windows;

    void SetUp() override
    {
        SetPort(wmgr_port);
        ASSERT_EQ(SetDepth(LM(MainDevice), 32, 0, 0), noErr);
        enableWindowRasters(true);
        setWindowFrontend(mock);
    }

    void TearDown() override
    {
        for(auto window : windows)
            DisposeWindow(window);
        enableWindowRasters(false);
        setWindowFrontend(nullptr);
        SetPort(wmgr_port);
        SetDepth(LM(MainDevice), 1, 0, 0);
    }

    WindowPtr open(const Rect& bounds, bool colour = true)
    {
        const unsigned char title[] = {4, 'T', 'e', 's', 't'};
        auto create = [&](auto constructor) {
            return constructor(nullptr, &bounds, title, true, 0, (WindowPtr)-1, false, 0);
        };
        auto window = colour ? create(NewCWindow) : create(NewWindow);
        windows.push_back(window);
        return window;
    }

    std::vector<uint32_t> backing(WindowPtr window, WindowRect rect)
    {
        std::vector<uint32_t> pixels;
        readWindowRaster(window, rect, pixels);
        return pixels;
    }

    uint32_t pixel(WindowPtr window, int x, int y)
    {
        return backing(window, {y, x, y + 1, x + 1}).front();
    }

    void paint(GrafPtr port, const Rect& area, uint32_t colour)
    {
        SetPort(port);
        auto c = rgb(colour);
        RGBForeColor(&c);
        PaintRect(&area);
    }
};

TEST_F(WindowRasterTest, ClipAndCopyBitsUseTheOwningWindowPixels)
{
    auto first = open({60, 30, 180, 170});
    const Rect content{0, 0, 120, 140};
    paint(first, content, red);
    auto second = open({95, 90, 215, 230});
    paint(second, content, blue);

    paint(first, content, green);
    EXPECT_EQ(pixel(first, 65, 110), green);
    EXPECT_EQ(pixel(first, 120, 125), red);
    EXPECT_EQ(pixel(second, 120, 125), blue);

    SetPort(second);
    const Rect behind{65, 90, 75, 100}, target{37, 45, 47, 55};
    CopyBits(PORT_BITS_FOR_COPY(first), PORT_BITS_FOR_COPY(second), &behind, &target, srcCopy, nullptr);
    EXPECT_EQ(pixel(second, 136, 133), red);

    RGBColor sample;
    SetPort(first);
    GetCPixel(95, 70, &sample);
    EXPECT_EQ(argb(sample), red);
    SetOrigin(11, 13);
    GetCPixel(106, 83, &sample);
    EXPECT_EQ(argb(sample), red);

    std::vector<uint32_t> screen;
    vdriver->captureARGB(Rect{125, 120, 126, 121}, screen);
    ASSERT_EQ(screen.size(), 1);
    EXPECT_EQ(screen.front(), blue);
}

TEST_F(WindowRasterTest, HideMoveResizeAndDepthChangeRetainPixels)
{
    auto window = open({52, 45, 132, 145}, false);
    const Rect content{0, 0, 80, 100};
    SetPort(window);
    ForeColor(blueColor);
    PaintRect(&content);
    const auto classicBlue = pixel(window, 51, 61);
    EXPECT_EQ(classicBlue & 0x00ffff00, 0u);
    EXPECT_GT(classicBlue & 255, 190u);
    HideWindow(window);
    ShowWindow(window);
    EXPECT_EQ(pixel(window, 51, 61), classicBlue);

    MoveWindow(window, 72, 81, false);
    SizeWindow(window, 122, 91, true);
    EXPECT_EQ(pixel(window, 78, 89), classicBlue);
    EXPECT_EQ(pixel(window, 185, 164), 0xffffffffu);
    ASSERT_EQ(SetDepth(LM(MainDevice), 16, 0, 0), noErr);
    const auto direct = pixel(window, 78, 89);
    EXPECT_EQ(direct & 0x00ffff00, 0u);
    EXPECT_NEAR(direct & 255, classicBlue & 255, 8);
    ASSERT_EQ(SetDepth(LM(MainDevice), 8, 0, 0), noErr);
    const auto indexed = pixel(window, 78, 89);
    EXPECT_LT(indexed & 0x00ffff00, 0x000a0a00u);
    EXPECT_NEAR(indexed & 255, classicBlue & 255, 20);
}

TEST_F(WindowRasterTest, GWorldBlitsAndWindowDamageRemainIndependent)
{
    auto window = open({60, 30, 180, 170});
    const Rect content{0, 0, 120, 140};
    paint(window, content, red);
    const Rect small{0, 0, 10, 10}, target{12, 21, 22, 31};
    GUEST<GWorldPtr> world;
    ASSERT_EQ(NewGWorld(&world, 32, &small, nullptr, nullptr, 0), noErr);
    ASSERT_TRUE(LockPixels(world->portPixMap));
    SetGWorld(world, nullptr);
    paint((GrafPtr)world.get(), small, blue);
    SetGWorld((CGrafPtr)window, LM(MainDevice));
    CopyBits(PORT_BITS_FOR_COPY(world.get()), PORT_BITS_FOR_COPY(window), &small, &target, srcCopy, nullptr);
    EXPECT_EQ(pixel(window, 53, 74), blue);
    ASSERT_TRUE(mock->frame);
    ASSERT_EQ(mock->frame->damage.size(), 1);
    EXPECT_EQ(mock->frame->damage.front().region, (WindowRegion{{72, 51, 82, 61}}));

    SetGWorld(world, nullptr);
    CopyBits(PORT_BITS_FOR_COPY(window), PORT_BITS_FOR_COPY(world.get()), &target, &small, srcCopy, nullptr);
    RGBColor copied;
    GetCPixel(4, 4, &copied);
    EXPECT_EQ(argb(copied), blue);
    SetGWorld((CGrafPtr)window, LM(MainDevice));
    ASSERT_EQ(SetDepth(LM(MainDevice), 16, 0, 0), noErr);
    EXPECT_TRUE(EqualRect(&PIXMAP_BOUNDS(world->portPixMap), &small));
    UnlockPixels(world->portPixMap);
    DisposeGWorld(world);
}

TEST_F(WindowRasterTest, PaletteChangesRecolourRetainedIndexedPixelsAndPublishDamage)
{
    ASSERT_EQ(SetDepth(LM(MainDevice), 8, 0, 0), noErr);
    auto window = open({60, 30, 180, 170});
    const Rect content{0, 0, 120, 140};
    paint(window, content, red);
    auto c = rgb(red);
    const auto index = Color2Index(&c);
    ColorSpec replacement{};
    replacement.rgb = rgb(green);
    SetEntries(index, 0, &replacement);
    EXPECT_EQ(pixel(window, 65, 110), green);
    ASSERT_TRUE(mock->frame);
    ASSERT_EQ(mock->frame->damage.size(), 1);
    EXPECT_TRUE(std::ranges::any_of(mock->frame->damage.front().region, [](WindowRect r) {
        return r.left <= 65 && r.right > 65 && r.top <= 110 && r.bottom > 110;
    }));
}

TEST_F(WindowRasterTest, WindowDefinitionsTextAndControlsDrawIntoTheirWindow)
{
    auto window = open({60, 30, 180, 170});
    const auto caption = backing(window, {43, 61, 58, 139});
    EXPECT_TRUE(std::ranges::any_of(caption, [](auto p) { return p == 0xff000000; }));
    SetPort(window);
    const unsigned char title[] = {2, 'O', 'K'};
    const Rect button{34, 20, 57, 78};
    const auto blank = backing(window, {94, 50, 117, 108});
    ASSERT_NE(NewControl(window, &button, title, true, 0, 0, 1, pushButProc, 0), nullptr);
    DrawControls(window);
    EXPECT_NE(backing(window, {94, 50, 117, 108}), blank);
    MoveTo(22, 78);
    DrawString(title);
    const auto text = backing(window, {127, 51, 140, 80});
    EXPECT_TRUE(std::ranges::any_of(text, [](auto p) { return p == 0xff000000; }));
}

TEST_F(WindowRasterTest, CustomWindowDefinitionDrawsIntoTheManagerTarget)
{
    auto window = open({60, 30, 180, 170});
    const auto saved = WINDOW_DEF_PROC(window).get();
    const auto code = NewHandle(6);
    ASSERT_NE(code, nullptr);
    auto* instruction = reinterpret_cast<GUEST<uint16_t>*>((*code).get());
    instruction[0] = 0x4ef9;  // 68k JMP to the fixture's WDEF.
    const auto entry = uint32_t(guest_cast<LONGINT>(&raster_test_wdef));
    instruction[1] = entry >> 16;
    instruction[2] = entry & 0xffff;
    WINDOW_DEF_PROC(window) = code;
    const unsigned char title[] = {4, 'W', 'D', 'E', 'F'};
    SetWTitle(window, title);
    WINDOW_DEF_PROC(window) = saved;
    DisposeHandle(code);
    EXPECT_EQ(pixel(window, 47, 53), green);
}

TEST_F(WindowRasterTest, ExplicitDestinationIdentifiesAWindowAtTheSameOrigin)
{
    auto back = open({60, 30, 180, 170});
    const Rect content{0, 0, 120, 140};
    paint(back, content, red);
    auto front = open({60, 30, 180, 170});
    paint(front, content, blue);
    const Rect patch{40, 50, 50, 60};
    CopyBits(PORT_BITS_FOR_COPY(front), PORT_BITS_FOR_COPY(back), &patch, &patch, srcCopy, nullptr);
    EXPECT_EQ(pixel(back, 85, 105), blue);
    EXPECT_EQ(pixel(back, 95, 105), red);
}

TEST_F(WindowRasterTest, LegacyStoresFollowContentOwnershipWithinOnePackedByte)
{
    ASSERT_EQ(SetDepth(LM(MainDevice), 1, 0, 0), noErr);
    auto back = open({60, 31, 160, 130}, false);
    const Rect content{0, 0, 90, 90};
    SetPort(back);
    PaintRect(&content);
    auto front = open({85, 43, 175, 145}, false);
    SetPort(front);
    PaintRect(&content);

    constexpr int y = 124;
    constexpr int left = 40;
    ASSERT_EQ(pixel(back, 44, y), 0xff000000u);
    ASSERT_EQ(pixel(front, 44, y), 0xff000000u);
    const auto frameColour = pixel(front, 42, y);
    const auto pm = GD_PMAP(LM(MainDevice));
    auto* screen = reinterpret_cast<uint8_t*>(PIXMAP_BASEADDR(pm).get());
    screen[y * PIXMAP_ROWBYTES(pm) + left / 8] = 0;
    RGBColor colour;
    GetCPixel(44 - 43, y - 85, &colour);
    EXPECT_EQ(argb(colour), 0xffffffffu);
    flushWindowFrontendScreenDamage();

    EXPECT_EQ(pixel(back, 41, y), 0xffffffffu);
    EXPECT_EQ(pixel(front, 42, y), frameColour);
    EXPECT_EQ(pixel(front, 44, y), 0xffffffffu);
    EXPECT_EQ(pixel(back, 44, y), 0xff000000u);

    HideWindow(front);
    std::vector<uint32_t> exposed;
    vdriver->captureARGB(Rect{y, 44, y + 1, 45}, exposed);
    ASSERT_EQ(exposed.size(), 1);
    EXPECT_EQ(exposed.front(), 0xff000000u);
}

}
}
