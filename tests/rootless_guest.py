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
    address("copy_source")
    address("copy_destination")
    word(0)
    long(0)
    emit(0xA8EC)  # CopyBits
    stage(12)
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
    emit(0x4267, 0x42A7, 0xAA2A)  # Word result slot, GetMainDevice result
    word(16)
    word(0)
    word(0)
    emit(0x303C, 0x0A13, 0xAAA2)  # SetDepth through PaletteDispatch
    emit(0x4A5F, 0x6702, 0xA9F4)  # Exit early if SetDepth returned an error.
    stage(15)
    pointer(7)
    emit(0xA914)  # DisposeWindow
    stage(16)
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
