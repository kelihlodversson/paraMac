"""Original 68k application for the native window lifecycle test."""

import struct

from headless_smoke import write_application


def write_window_application(path):
    code = bytearray(struct.pack(">HH", 0, 1))
    addresses = []

    def emit(*words):
        code.extend(struct.pack(f">{len(words)}H", *words))

    def word(value):
        emit(0x3F3C, value)  # MOVE.W #value,-(SP)

    def long(value):
        emit(0x2F3C, (value >> 16) & 0xFFFF, value & 0xFFFF)

    def address(label):
        emit(0x487A)  # PEA label(PC)
        addresses.append((len(code), label))
        emit(0)

    def window(reg, bounds, title):
        emit(0x42A7)  # CLR.L -(SP), Pascal result
        long(0)
        address(bounds)
        address(title)
        word(0x100)  # Boolean occupies the high byte of its stack word.
        word(0)
        long(-1)
        word(0)
        long(0)
        emit(0xAA45, 0x201F | reg << 9)  # NewCWindow, MOVE.L (SP)+,Dn

    def pointer(reg):
        emit(0x2F00 | reg)  # MOVE.L Dn,-(SP)

    def paint(reg, rgb, rect):
        pointer(reg)
        emit(0xA873)  # SetPort
        address(rgb)
        emit(0xAA14)  # RGBForeColor
        address(rect)
        emit(0xA8A2)  # PaintRect

    def main_pixmap():
        # A1 = *(*GetMainDevice())->gdPMap (packed GDevice offset 22).
        emit(0x42A7, 0xAA2A, 0x205F, 0x2050, 0x2068, 22, 0x2250)

    def screen_bits():
        # A5 points to the address of thePort, 122 bytes past screenBits.
        emit(0x2055, 0x43E8, 0xFF86)

    def pixel_address(x, y, depth, bitmap):
        bitmap()
        emit(0x2051, 0x3229, 4, 0x0241, 0x3FFF)  # A0 = baseAddr, D1 = stride
        emit(0x3401, 0xC4FC, y, 0xD1C2, 0x41E8, x * depth // 8)

    def expect_pixel(x, y, colour):
        pixel_address(x, y, 32, main_pixmap)
        emit(0x2010, 0x0280, 0x00FF, 0xFFFF, 0x0C80, colour >> 16, colour & 0xFFFF)
        emit(0x6702, 0xA9F4)  # Exit early when the raw screen read is wrong.

    def store_pixels(x, y, colour, depth=32, bitmap=main_pixmap):
        pixel_address(x, y, depth, bitmap)
        emit(0x7607)  # MOVEQ #7,D3: eight rows
        start = len(code)
        emit(0x2448)  # MOVEA.L A0,A2
        if depth == 1:
            emit(0x4212)  # CLR.B (A2): eight white pixels sharing one byte
        else:
            for _ in range(8):
                if depth == 16:
                    emit(0x34FC, colour)  # MOVE.W #colour,(A2)+
                else:
                    emit(0x24FC, colour >> 16, colour & 0xFFFF)
        emit(0xD0C1, 0x51CB)  # ADDA.W D1,A0 and DBRA D3,start
        emit((start - len(code)) & 0xFFFF)

    def copy_bits(source, destination):
        address(source)
        address(destination)
        word(0)
        long(0)
        emit(0xA8EC)

    def depth(bits):
        emit(0x4267, 0x42A7, 0xAA2A)  # Word result slot, GetMainDevice result
        word(bits)
        word(0)
        word(0)
        emit(0x303C, 0x0A13, 0xAAA2)  # SetDepth through PaletteDispatch
        emit(0x4A5F, 0x6702, 0xA9F4)  # Exit early if SetDepth returned an error.

    def stage(number):
        word(number)
        emit(0xA9C8, 0x307C, 180, 0xA03B)  # SysBeep(number), Delay(180)

    emit(0x486D, 0xFFFC, 0xA86E, 0xA912)  # InitGraf(A5-4), InitWindows
    window(6, "first", "red_title")
    paint(6, "red", "red_port")
    stage(11)
    window(7, "second", "blue_title")
    paint(7, "blue", "blue_port")
    # Copy a patch from the part of Red already covered by Blue and GEM.
    # The source pixels must come from Red's backing store.
    emit(0x2246, 0x4869, 2, 0x2447, 0x486A, 2)  # PEA 2(A1), PEA 2(A2)
    copy_bits("copy_source", "copy_destination")
    stage(12)
    expect_pixel(231, 183, 0x0000FF)
    expect_pixel(181, 145, 0xFF0000)  # GEM covers this pixel on the host.
    store_pixels(226, 179, 0xFF00FF)
    store_pixels(178, 142, 0xFFFF00)  # Red is covered here by a native window.
    store_pixels(288, 130, 0xFF00FF)  # Guest desktop behind GEM, outside both Mac windows.
    stage(17)
    screen_bits()
    emit(0x4851, 0x2447, 0x486A, 2)  # PEA (A1), PEA 2(A2): screenBits to Blue
    copy_bits("screen_patch", "blue_readback")
    emit(0x2447, 0x486A, 2)
    main_pixmap()
    emit(0x4851)  # Blue to the device PixMap, in screen coordinates.
    copy_bits("blue_readback", "red_destination")
    stage(18)
    # This write has no event boundary before the layout change.
    store_pixels(235, 239, 0xFF00FF)
    pointer(7)
    emit(0xA916)  # HideWindow
    stage(13)
    pointer(7)
    emit(0xA915)  # ShowWindow
    stage(14)
    pointer(7)
    word(300)
    word(285)
    word(0)
    emit(0xA91B)  # MoveWindow
    pointer(7)
    word(127)  # An intentionally unaligned pixel width for the CDIS stride.
    word(104)
    word(0x100)
    emit(0xA91D)  # SizeWindow
    depth(16)
    store_pixels(345, 327, 0x03E0, 16)
    stage(15)
    pointer(7)
    emit(0xA914)  # DisposeWindow
    stage(16)
    depth(1)
    store_pixels(80, 90, 0, 1, screen_bits)
    stage(19)
    emit(0xA9F4)  # ExitToShell retires the first window.

    data = {
        "first": struct.pack(">4h", 64, 40, 246, 250),
        "second": struct.pack(">4h", 154, 210, 266, 420),
        "red_title": b"\x03Red\0",
        "blue_title": b"\x04Blue\0",
        "red": struct.pack(">3H", 65535, 0, 0),
        "blue": struct.pack(">3H", 0, 0, 65535),
        "red_port": struct.pack(">4h", 0, 0, 182, 210),
        "blue_port": struct.pack(">4h", 0, 0, 112, 210),
        "copy_source": struct.pack(">4h", 120, 185, 140, 205),
        "copy_destination": struct.pack(">4h", 55, 83, 75, 103),
        "screen_patch": struct.pack(">4h", 179, 226, 187, 234),
        "blue_readback": struct.pack(">4h", 51, 160, 59, 168),
        "red_destination": struct.pack(">4h", 110, 97, 118, 105),
    }
    labels = {}
    for name, value in data.items():
        labels[name] = len(code)
        code.extend(value)
        if len(code) % 2:
            code.append(0)
    for offset, label in addresses:
        struct.pack_into(">h", code, offset, labels[label] - offset)

    size = struct.pack(">HII", 1 << 7, 1024 * 1024, 1024 * 1024)  # 32-bit clean
    write_application(path, code1=code, size_resource=size)
