"""Original 68k Toolbox client driven by the native QEMU input test."""

import struct

from headless_smoke import write_application


def write_input_application(path, menus=False, desktop=False):
    code = bytearray(struct.pack(">HH", 0, 1))
    labels, references = {}, []

    def emit(*words):
        code.extend(struct.pack(f">{len(words)}H", *words))

    def label(name):
        labels[name] = len(code)

    def relative(op, name):
        emit(op)
        references.append((len(code), name))
        emit(0)

    def address(name):
        relative(0x487A, name)  # PEA name(PC)

    def word(value):
        emit(0x3F3C, value)  # MOVE.W #value,-(SP)

    def long(value):
        emit(0x2F3C, (value >> 16) & 0xFFFF, value & 0xFFFF)

    def fourcc(value):
        long(int.from_bytes(value, "big"))

    def apple_event(selector):
        emit(0x303C, selector, 0xA816)

    def check_error():
        emit(0x4A5F)  # TST.W (SP)+
        relative(0x6600, "desktop_error")

    def report(number):
        word(number)
        emit(0xA9C8)  # SysBeep(number) is captured on the serial log.

    def window(reg, name):
        emit(0x42A7)  # Pascal result slot
        long(0)
        address(f"{name}_bounds")
        address(f"{name}_title")
        word(0x100)  # Visible
        word(8)  # zoomDocProc
        long(-1)  # In front
        word(0x100)  # Close box
        long(0)
        emit(0xAA45, 0x201F | reg << 9)  # NewCWindow, MOVE.L (SP)+,Dn
        emit(0x2F00 | reg, 0xA873)  # SetPort
        address(name)
        emit(0xAA14)  # RGBForeColor
        address("interior")
        emit(0xA8A2)  # PaintRect

    def event_address():
        relative(0x41FA, "event")  # LEA event(PC),A0

    def point():
        event_address()
        emit(0x2F28, 10)  # MOVE.L event.where,-(SP)

    def found_window():
        relative(0x2F3A, "found")  # MOVE.L found(PC),-(SP)

    def install_menu(reg, identifier, name, before):
        emit(0x42A7)
        word(identifier)
        address(f"{name}_title")
        emit(0xA931, 0x201F | reg << 9)  # NewMenu, MOVE.L (SP)+,Dn
        emit(0x2F00 | reg)
        address(name)
        emit(0xA933)  # AppendMenu
        emit(0x2F00 | reg)
        word(before)
        emit(0xA935)  # InsertMenu

    emit(0x486D, 0xFFFC, 0xA86E, 0xA912, 0xA850)  # InitGraf, InitWindows, InitCursor
    long(0)
    emit(0xA97B)  # InitDialogs
    window(6, "red")
    window(7, "blue")
    if menus:
        emit(0xA930)  # InitMenus
        install_menu(3, 100, "file", 0)
        install_menu(4, 101, "more", 0xffff)
        emit(0x2F03)
        word(2)
        word(0x1b)
        emit(0xA84F)  # SetItemCmd(File, 2, hMenuCmd)
        emit(0x2F03)
        word(2)
        word(101)
        emit(0xA944)  # SetItemMark(File, 2, submenu ID)
        emit(0xA937)  # DrawMenuBar
    if desktop:
        for event, handler in ((b"odoc", "open_document"), (b"quit", "quit_request")):
            emit(0x4267)
            fourcc(b"aevt")
            fourcc(event)
            address(handler)
            long(0)
            word(0)
            apple_event(0x091F)  # AEInstallEventHandler
            check_error()
    report(20)

    label("loop")
    emit(0x4267)  # Boolean result
    word(0x851E if desktop else 0x811E)  # Include high-level events in the desktop fixture.
    address("event")
    long(120)
    long(0)
    emit(0xA860, 0x548F)  # WaitNextEvent, discard Boolean
    event_address()
    emit(0x3010)  # MOVE.W event.what,D0
    for event, handler in ((1, "down"), (2, "up"), (3, "key"), (8, "activate"), (15, "process")):
        emit(0x0C40, event)
        relative(0x6700, handler)  # BEQ.W
    if desktop:
        emit(0x0C40, 23)
        relative(0x6700, "apple_event")
    relative(0x6000, "loop")  # BRA.W

    label("up")
    report(31)
    relative(0x6000, "loop")

    label("activate")
    # activeFlag is bit zero of the low byte.
    emit(0x0828, 0, 15)
    relative(0x6700, "loop")
    emit(0x2028, 2, 0xB086)  # MOVE.L event.message,D0; CMP.L D6,D0
    relative(0x6600, "activate_blue")
    report(21)
    relative(0x6000, "loop")
    label("activate_blue")
    emit(0xB087)  # CMP.L D7,D0
    relative(0x6600, "loop")
    report(22)
    relative(0x6000, "loop")

    label("process")
    emit(0x0C28, 1, 2)  # Suspend/resume message high byte
    relative(0x6600, "loop")
    emit(0x0828, 0, 5)  # RESUME flag in low byte
    relative(0x6600, "resume")
    report(23)
    relative(0x6000, "loop")
    label("resume")
    report(24)
    relative(0x6000, "loop")

    label("key")
    if desktop:
        for character, handler in (("c", "copy_text"), ("v", "paste_text"), ("e", "empty_text")):
            emit(0x0C28, ord(character), 5)
            relative(0x6700, handler)
    if menus:
        emit(0x0C28, ord("w"), 5)
        relative(0x6700, "windowless")
        emit(0x0C28, ord("t"), 5)
        relative(0x6700, "taller_bar")
        emit(0x0828, 0, 14)  # cmdKey
        relative(0x6700, "normal_key")
        emit(0x42A7, 0x7000, 0x1028, 5, 0x3F00, 0xA93E, 0x201F)  # MenuKey(event char)
        emit(0x0C80, 100, 1)
        relative(0x6600, "loop")
        report(84)
        word(0)
        emit(0xA938)
        relative(0x6000, "loop")
        label("normal_key")
    for character, handler in (("x", "quit"), ("m", "modal"), ("a", "letter"), ("A", "shifted"),
                               ("h", "hide"), ("s", "show"), ("j", "overlap"), ("u", "released")):
        emit(0x0C28, ord(character), 5)  # CMPI.B #character,event.message+3(A0)
        relative(0x6700, handler)
    relative(0x6000, "loop")
    label("letter")
    report(40)
    relative(0x6000, "loop")
    label("shifted")
    report(41)
    relative(0x6000, "loop")
    label("hide")
    emit(0xA852)  # HideCursor
    report(42)
    relative(0x6000, "loop")
    label("show")
    emit(0xA853)  # ShowCursor
    report(43)
    relative(0x6000, "loop")

    # J arrives while K has already been held across separate host polls.
    # GetKeys must see both virtual key bits until their physical releases.
    for name, branch, stage in (("overlap", 0x6700, 71), ("released", 0x6600, 72)):
        label(name)
        address("keys")
        emit(0xA976)  # GetKeys
        relative(0x41FA, "keys")  # LEA keys(PC),A0
        for key in (0x26, 0x28):  # Macintosh J and K
            emit(0x0828, key % 8, key // 8)  # BTST #bit,byte(A0)
            relative(branch, "loop")
        report(stage)
        relative(0x6000, "loop")

    label("modal")
    emit(0x42A7)
    word(0)
    long(0)
    long(-1)
    emit(0xA97C, 0x261F)  # GetNewDialog, MOVE.L (SP)+,D3
    report(50)
    long(0)
    address("item")
    emit(0xA991, 0x2F03, 0xA983)  # ModalDialog; DisposDialog(D3)
    report(51)
    relative(0x6000, "loop")

    label("down")
    report(30)
    emit(0x4267)
    point()
    address("found")
    emit(0xA92C, 0x3A1F)  # FindWindow, MOVE.W (SP)+,D5
    if menus:
        emit(0x0C45, 1)  # inMenuBar
        relative(0x6700, "menu")
    for part, handler in ((4, "drag"), (5, "grow"), (6, "close"), (7, "zoom"), (8, "zoom")):
        emit(0x0C45, part)
        relative(0x6700, handler)
    relative(0x6000, "loop")

    label("drag")
    report(60)
    found_window()
    point()
    address("drag_limits")
    emit(0xA925)  # DragWindow
    report(61)
    relative(0x6000, "loop")

    label("grow")
    report(62)
    emit(0x42A7)
    found_window()
    point()
    address("grow_limits")
    emit(0xA92B, 0x241F)  # GrowWindow; MOVE.L (SP)+,D2
    relative(0x6700, "loop")
    found_window()
    emit(0x3F02, 0x4842, 0x3F02)  # Push width; SWAP D2; push height.
    word(0x100)
    emit(0xA91D)  # SizeWindow
    report(63)
    relative(0x6000, "loop")

    label("close")
    report(64)
    emit(0x4267)
    found_window()
    point()
    emit(0xA91E, 0x4A1F)  # TrackGoAway; TST.B (SP)+
    relative(0x6700, "loop")
    found_window()
    emit(0xA914)  # DisposeWindow
    report(65)
    relative(0x6000, "loop")

    label("zoom")
    report(66)
    emit(0x4267)
    found_window()
    point()
    emit(0x3F05, 0xA83B, 0x4A1F)  # TrackBox; TST.B (SP)+
    relative(0x6700, "loop")
    found_window()
    emit(0x3F05)
    word(0x100)
    emit(0xA83A)  # ZoomWindow
    report(67)
    relative(0x6000, "loop")

    if menus:
        label("menu")
        emit(0x42A7)
        point()
        emit(0xA93D, 0x201F)  # MenuSelect, MOVE.L (SP)+,D0
        for identifier, result in ((100, "file_selected"), (101, "more_selected")):
            emit(0x0C80, identifier, 1)
            relative(0x6700, result)
        report(83)
        relative(0x6000, "menu_done")
        label("file_selected")
        report(81)
        relative(0x6000, "menu_done")
        label("more_selected")
        report(82)
        label("menu_done")
        word(0)
        emit(0xA938)  # HiliteMenu(0)
        relative(0x6000, "loop")
        label("windowless")
        emit(0x2F06, 0xA916, 0x2F07, 0xA916)  # HideWindow for both
        report(85)
        relative(0x6000, "loop")
        label("taller_bar")
        emit(0x31FC, 26, 0x0BAA, 0xA937)  # Set MBarHeight; DrawMenuBar
        report(87)
        relative(0x6000, "loop")

    if desktop:
        label("apple_event")
        emit(0x4267)
        address("event")
        apple_event(0x021B)  # AEProcessAppleEvent
        check_error()
        report(91)
        relative(0x6000, "loop")

        label("open_document")
        emit(0x4267, 0x2F2F, 14)  # Push handler's AppleEvent argument.
        fourcc(b"----")
        fourcc(b"list")
        address("document_list")
        apple_event(0x0812)  # AEGetParamDesc
        check_error()

        emit(0x4267)
        address("document_list")
        long(1)
        fourcc(b"fss ")
        address("document_keyword")
        address("document_type")
        address("document")
        long(70)
        address("document_size")
        apple_event(0x100A)  # AEGetNthPtr
        check_error()

        emit(0x4267)
        address("document_list")
        apple_event(0x0204)  # AEDisposeDesc
        check_error()
        emit(0x4267)
        address("document")
        address("finder_info")
        emit(0x7007, 0xAA52)  # FSpGetFInfo
        check_error()
        relative(0x41FA, "finder_info")
        emit(0x0C90, 0x504E, 0x5447)  # "PNTG"
        relative(0x6600, "desktop_error")
        emit(0x0CA8, 0x5054, 0x4F53, 4)  # "PTOS"
        relative(0x6600, "desktop_error")

        emit(0x4267)
        address("document")
        word(0x0100)
        emit(0x700D, 0xAA52, 0x301F)  # FSpOpenResFile(fsRdPerm)
        relative(0x6B00, "desktop_error")
        emit(0x3A00, 0x42A7)  # Save refnum and reserve the Get1Resource result.
        fourcc(b"TEST")
        word(0)
        emit(0xA81F, 0x205F, 0x2008)  # Get1Resource; MOVEA.L (SP)+,A0; MOVE.L A0,D0
        relative(0x6700, "desktop_error")
        emit(0x2050, 0x0C90, 0x464F, 0x524B)  # Compare resource contents with "FORK".
        relative(0x6600, "desktop_error")
        emit(0x3F05, 0xA99A)  # CloseResFile
        emit(0x426F, 16, 0x4E74, 12)  # Set Pascal OSErr to zero and return from the handler.

        label("quit_request")
        relative(0x41FA, "quit_seen")
        emit(0x4A10)  # TST.B (A0)
        relative(0x6600, "quit")
        emit(0x10BC, 1, 0x3F7C, 0xFF80, 16, 0x4E74, 12)  # Refuse the first Quit.

        label("copy_text")
        emit(0x42A7, 0xA9FC, 0x588F)  # ZeroScrap
        emit(0x42A7)
        long(4)
        fourcc(b"TEXT")
        address("copy_bytes")
        emit(0xA9FE, 0x201F)  # PutScrap
        relative(0x6600, "desktop_error")
        report(92)
        relative(0x6000, "loop")

        for handler, length, stage in (("paste_text", 4, 93), ("empty_text", 0, 95)):
            label(handler)
            emit(0x7000, 0xA122, 0x2A08, 0x42A7, 0x2F05)  # NewHandle(0), keep in D5.
            fourcc(b"TEXT")
            address("scrap_offset")
            emit(0xA9FD, 0x201F, 0x0C80, 0, length)  # GetScrap and verify length.
            relative(0x6600, "desktop_error")
            if length:
                emit(0x2045, 0x2050, 0x0C90, 0x4785, 0x0D88)  # "GÖ\rà" in MacRoman.
                relative(0x6600, "desktop_error")
            emit(0x2045, 0xA023)  # DisposeHandle
            report(stage)
            relative(0x6000, "loop")

        label("desktop_error")
        report(99)

    label("quit")
    emit(0xA9F4)  # ExitToShell
    data = {
        "red_bounds": struct.pack(">4h", 64, 40, 216, 248),
        "blue_bounds": struct.pack(">4h", 156, 211, 290, 420),
        "red_title": b"\x03Red",
        "blue_title": b"\x04Blue",
        "red": struct.pack(">3H", 65535, 0, 0),
        "blue": struct.pack(">3H", 0, 0, 65535),
        "interior": struct.pack(">4h", 0, 0, 130, 195),
        "drag_limits": struct.pack(">4h", 24, 0, 500, 700),
        "grow_limits": struct.pack(">4h", 45, 60, 350, 390),
        "event": bytes(16),
        "keys": bytes(16),
        "found": bytes(4),
        "item": bytes(2),
    }
    if desktop:
        data.update(red_title=b"\x0fSketch document", blue_title=b"\x0dPaint palette")
        data.update(document_list=bytes(8), document_keyword=bytes(4), document_type=bytes(4),
                    document=bytes(70), document_size=bytes(4), finder_info=bytes(16),
                    copy_bytes="Mé\rø".encode("mac_roman"), scrap_offset=bytes(4), quit_seen=bytes(1))
    if menus:
        for name, value in (("file_title", b"File"), ("more_title", b"More"),
                            ("file", b"Open/O;More choices"), ("more", b"Submenu item")):
            data[name] = bytes([len(value)]) + value
    for name, value in data.items():
        label(name)
        code.extend(value)
        if len(code) % 2:
            code.append(0)
    for offset, name in references:
        struct.pack_into(">h", code, offset, labels[name] - offset)

    # A movable dialog with a single standard button in the DITL.
    dlog = struct.pack(">4hHBBBBIH", 74, 430, 175, 592, 5, 1, 0, 0, 0, 0, 0) + b"\x05Modal"
    ditl = struct.pack(">hI4hBB", 0, 0, 53, 26, 78, 124, 4, 2) + b"OK"
    flags = (1 << 14) | (1 << 7)
    if desktop:
        flags |= 1 << 6  # High-level event aware.
    size = struct.pack(">HII", flags, 1024 * 1024, 1024 * 1024)
    write_application(path, code1=code, size_resource=size,
                      extra_resources={b"DLOG": (dlog,), b"DITL": (ditl,)})
