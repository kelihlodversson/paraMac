/* Exercise retained-window presentation with two native CUIS sessions. */
#define AES_LEGACY_API
#include <gem.h>
#include <cdisbind.h>
#include <cuisbind.h>
#include <cuis_poll.h>
#include <fpipe.h>
#include <fpoll_abi.h>
#include <gemerror.h>
#include <kbd.h>
#include <mint/mintbind.h>
#include <mint/osbind.h>
#include <mman.h>
#include <stdio.h>
#include <string.h>

#define REQUIRE(test) do { if(!(test)) { puts("ParaMac scene FAIL: " #test); return 1; } } while(0)
#define CUIS(op, a, b, c) cuis_native_call(op, a, b, c, 0, 0, 0)
#define SHIFT 0x2a
#define KEY_A 0x1e
#define KEY_B 0x30

static long open_keyboard(ULONG session)
{
    long fd = Fopen(KBD_PATH, GEMDOS_O_NDELAY);
    if(fd >= 0 && Fcntl(fd, &session, KBD_BIND_SESSION) < 0)
    {
        Fclose(fd);
        return EACCDN;
    }
    return fd;
}

static int readable(long fd)
{
    PTOS_POLLFD request = {fd, PTOS_POLLIN, 0};
    return Fpoll(&request, 1, 8000) == 1 && request.revents == PTOS_POLLIN;
}

static int snapshot(long fd, unsigned flags, unsigned key1, unsigned key2, unsigned key3)
{
    KBD_STATE actual, expected = {{flags}};
    kbd_set(&expected, key1, 1);
    kbd_set(&expected, key2, 1);
    kbd_set(&expected, key3, 1);
    return readable(fd) && Fread(fd, sizeof(actual), &actual) == sizeof(actual)
           && !memcmp(&actual, &expected, sizeof(actual));
}

static void report(const char *mode, const char *phase)
{
    printf("ParaMac focus %s: %s\n", mode, phase);
    fflush(stdout);
}

static int show_peer(long source, long command, long response)
{
    CDIS_DISPLAY display;
    CDIS_LAYOUT layout = {CDIS_XRGB8888_LE, 0, 0, 0};
    CUIS_WINDOW_FRAME frame = {0};
    CUIS_DISPLAY_STATE stack;
    CUIS_PEER_STATE active;
    CUIS_NOTICE_STATE notice;
    KBD_STATE state;
    long session, window, surface, keyboard;
    char step;
    int attempt;

    REQUIRE((session = CUIS(CUIS_SESSION_START, 0, 0, 0)) >= 0 && session != source);
    REQUIRE((keyboard = open_keyboard(session)) >= 0 && snapshot(keyboard, 0, 0, 0, 0));
    REQUIRE(cdis_call(CDIS_DISPLAY_INFO, &display, sizeof(display), 0) == 0);
    layout.width = display.width;
    layout.height = display.height;
    layout.stride = display.width * 4;
    REQUIRE((surface = cdis_call(CDIS_SURFACE_CREATE, &layout, sizeof(layout), 0)) >= 0);
    frame.flags = CUIS_WINDOW_ACTIVATE;
    window = cuis_native_call(CUIS_WINDOW_CREATE, 0, 0, display.width, display.height, (ULONG)&frame, 0);
    REQUIRE(window >= 0 && CUIS(CUIS_WINDOW_SURFACE, window, surface, 0) == 0);
    REQUIRE(readable(command) && Fread(command, 1, &step) == 1);
    REQUIRE(CUIS(CUIS_WINDOW_PRESENT, window, CUIS_WINDOW_SHOW, CUIS_WINDOW_NO_ACTIVATE) == 0);
    REQUIRE(CUIS(CUIS_WINDOW_HIDE, window, 0, 0) == 0);
    REQUIRE(CUIS(CUIS_WINDOW_PRESENT, window, CUIS_WINDOW_SHOW, CUIS_WINDOW_ACTIVATE_IF_FOCUSED) == 0);
    REQUIRE(CUIS(CUIS_WINDOW_PRESENT, window, CUIS_WINDOW_RAISE, CUIS_WINDOW_NO_ACTIVATE) == 0);
    REQUIRE(CUIS(CUIS_DISPLAY_INFO, (ULONG)&stack, 0, 0) == 0 && stack.first_window == frame.identifier);
    REQUIRE(cuis_native_call(CUIS_PEER_QUERY, session, 0, CUIS_PEER_ACTIVE, (ULONG)&active, 0, 0) == 0
            && active.endpoint == (ULONG)source);
    REQUIRE(Fread(keyboard, sizeof(state), &state) == EAGAIN);
    REQUIRE(Fwrite(response, 1, "s") == 1);

    for(attempt = 0; attempt < 400; ++attempt)
    {
        long kind = CUIS(CUIS_NOTICE_PEEK, session, (ULONG)&notice, 0);
        REQUIRE(kind >= 0);
        if(kind == CUIS_NOTICE_ACTIVATE)
            break;
        REQUIRE(Fpoll(NULL, 0, 20) == 0);
    }
    REQUIRE(attempt < 400 && notice.window == (ULONG)window);
    REQUIRE(Fread(keyboard, sizeof(state), &state) == EAGAIN);
    REQUIRE(CUIS(CUIS_WINDOW_RAISE, window, 0, 0) == 0);
    REQUIRE(snapshot(keyboard, 0, 0, 0, 0));
    /* The fresh press of Shift is the first edge in the gaining stream. */
    REQUIRE(snapshot(keyboard, 0, SHIFT, 0, 0));
    REQUIRE(snapshot(keyboard, 0, SHIFT, KEY_A, 0));
    REQUIRE(snapshot(keyboard, 0, SHIFT, 0, 0));
    REQUIRE(snapshot(keyboard, 0, 0, 0, 0));
    REQUIRE(Fclose(keyboard) == 0 && Fclose(surface) == 0);
    return 0;
}

static int focus_scenario(int windowless)
{
    const char *mode = windowless ? "windowless" : "windowed";
    gemdos_fd_t command[2], response[2];
    long source, child, keyboard, window, status;
    CUIS_WINDOW_FRAME frame = {0};
    char step;

    REQUIRE((source = CUIS(CUIS_SESSION_START, 0, 0, 0)) >= 0);
    REQUIRE(Fpipe(command) == 0 && Fpipe(response) == 0);
    REQUIRE((child = Pfork()) >= 0);
    if(!child)
    {
        REQUIRE(Fclose(command[1]) == 0 && Fclose(response[0]) == 0);
        Pterm(show_peer(source, command[0], response[1]));
    }
    REQUIRE(Fclose(command[0]) == 0 && Fclose(response[1]) == 0);
    if(windowless)
    {
        REQUIRE(CUIS(CUIS_DISPLAY_LOCK, source, 1, 0) == 0);
        REQUIRE(CUIS(CUIS_BACKGROUND, source, 1, 0) == 0);
        REQUIRE(CUIS(CUIS_DISPLAY_LOCK, source, 0, 0) == 0);
        REQUIRE(CUIS(CUIS_PEER_RAISE, source, source, 0) == 0);
    }
    else
    {
        frame.flags = CUIS_WINDOW_ACTIVATE;
        window = cuis_native_call(CUIS_WINDOW_CREATE, 0, 0, 40, 40, (ULONG)&frame, 0);
        REQUIRE(window >= 0 && CUIS(CUIS_WINDOW_SHOW, window, 0, 0) == 0);
    }
    REQUIRE((keyboard = open_keyboard(source)) >= 0);
    REQUIRE(snapshot(keyboard, 0, 0, 0, 0));
    report(mode, "ready");
    REQUIRE(snapshot(keyboard, 0, SHIFT, 0, 0));
    REQUIRE(readable(keyboard)); /* Leave the held key's snapshot queued. */
    REQUIRE(Fwrite(command[1], 1, "s") == 1);
    REQUIRE(readable(response[0]) && Fread(response[0], 1, &step) == 1);
    REQUIRE(snapshot(keyboard, 0, SHIFT, KEY_A, 0));
    report(mode, "shown");
    REQUIRE(snapshot(keyboard, 0, SHIFT, KEY_A, KEY_B));
    REQUIRE(snapshot(keyboard, 0, SHIFT, KEY_A, 0));
    report(mode, "hovered");
    REQUIRE(snapshot(keyboard, KBD_CANCEL, 0, 0, 0));
    report(mode, "activated");
    status = Pwaitpid((short)child, 0, NULL);
    REQUIRE(status > 0 && !(status & 0xffffL));
    REQUIRE(Fclose(keyboard) == 0 && Fclose(command[1]) == 0 && Fclose(response[0]) == 0);
    REQUIRE(CUIS(CUIS_SESSION_END, source, 0, 0) == 0);
    report(mode, "PASS");
    return 0;
}

int verify_nonactivating_show(void)
{
    return focus_scenario(0) || focus_scenario(1);
}

static long tracking_surface(ULONG format, ULONG width, ULONG height, int fill)
{
    const CDIS_LAYOUT layout = {format, width, height, width * 4};
    const long bytes = layout.stride * layout.height;
    const long fd = cdis_call(CDIS_SURFACE_CREATE, &layout, sizeof(layout), 0);
    long address;
    if(fd < 0)
        return fd;
    address = trap_1_wllllll(GEMDOS_MMAP, 0, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if(address <= 0)
    {
        Fclose(fd);
        return EIMBA;
    }
    memset((void *)address, fill, bytes);
    if(trap_1_wll(GEMDOS_MUNMAP, address, bytes) != 0)
    {
        Fclose(fd);
        return EIMBA;
    }
    return fd;
}

static long tracking_window(const CDIS_DISPLAY *display, CUIS_WINDOW_FRAME *frame)
{
    frame->flags = CUIS_WINDOW_ACTIVATE;
    return cuis_native_call(CUIS_WINDOW_CREATE, 0, 0, display->width, display->height, (ULONG)frame, 0);
}

static int wait_mouse(short button, short modifiers, short x)
{
    int step;
    for(step = 0; step < 400; ++step)
    {
        short mx, my, mb, mk;
        if(!graf_mkstate(&mx, &my, &mb, &mk))
            return 0;
        if((mb & 1) == button && mk == modifiers && (x < 0 || mx == x))
            return 1;
        Fpoll(NULL, 0, 20);
    }
    return 0;
}

static int tracking_peer(const CDIS_DISPLAY *display, long commands, long response)
{
    CUIS_WINDOW_FRAME frame = {0};
    KBD_STATE state;
    long session, window, background, preview, keyboard, grant;
    int attempt;
    char step;

    REQUIRE((session = CUIS(CUIS_SESSION_START, 0, 0, 0)) >= 0);
    REQUIRE((keyboard = open_keyboard(session)) >= 0 && snapshot(keyboard, 0, 0, 0, 0));
    REQUIRE((window = tracking_window(display, &frame)) >= 0);
    REQUIRE((background = tracking_surface(CDIS_XRGB8888_LE, display->width, display->height, 0x22)) >= 0);
    REQUIRE(CUIS(CUIS_WINDOW_SURFACE, window, background, 0) == 0);
    REQUIRE(readable(commands) && Fread(commands, 1, &step) == 1 && step == 's');
    REQUIRE(CUIS(CUIS_WINDOW_SHOW, window, 0, 0) == 0);
    REQUIRE(snapshot(keyboard, 0, 0, 0, 0)); /* Held Shift is excluded. */
    for(attempt = 0; attempt < 200; ++attempt)
    {
        grant = CUIS(CUIS_DISPLAY_LOCK, session, 1, 0);
        if(grant == 0)
            break;
        REQUIRE(grant == EAGAIN && Fpoll(NULL, 0, 10) == 0);
    }
    REQUIRE(attempt < 200);
    REQUIRE(cuis_native_call(CUIS_DISPLAY_REDRAW, session, 0, 0, display->width, display->height, 0) == 0);
    REQUIRE(CUIS(CUIS_DISPLAY_LOCK, session, 0, 0) == 0);
    REQUIRE(Fwrite(response, sizeof(frame.identifier), &frame.identifier) == sizeof(frame.identifier));
    REQUIRE(readable(commands) && Fread(commands, 1, &step) == 1 && step == 'x');
    for(;;)
    {
        LONG mx, my, buttons, modifiers;
        REQUIRE(cuis_native_call(CUIS_INPUT_STATE, session, (ULONG)&mx, (ULONG)&my,
                                 (ULONG)&buttons, (ULONG)&modifiers, 0) == 0);
        if(buttons & 1)
            break;
        REQUIRE(Fpoll(NULL, 0, 20) == 0);
    }
    REQUIRE((preview = tracking_surface(CDIS_INVERT_MASK_LE, 8, 8, 0xff)) >= 0);
    REQUIRE(cuis_native_call(CUIS_TRACKING_PREVIEW, session, preview, 32, 48, 0, 0) == 0);
    REQUIRE(Fclose(preview) == 0);
    report("tracking", "exit shown");
    /* Exit while the primary button is still physically held. */
    do
    {
        REQUIRE(readable(keyboard) && Fread(keyboard, sizeof(state), &state) == sizeof(state));
    } while(!kbd_down(&state, 0x20));
    return 0;
}

static int capture_cancelled(long session)
{
    CUIS_POLL_REQUEST request = {0};
    CUIS_POLL_RESULT result;
    CUIS_POLL_COMMIT commit;
    const long fd = CUIS(CUIS_ENDPOINT_FD, session, CUIS_FD_ACQUIRE, 0);

    REQUIRE(fd >= 0);
    request.size = sizeof(request);
    request.session = session + 1;
    request.events = CUIS_READY_CAPTURE_LOST | CUIS_READY_BUTTON;
    request.button_mask = 1;
    request.clicks = 1;
    REQUIRE(Fcntl(fd, &request, CUIS_FD_ARM) == 0 && readable(fd));
    commit.generation = request.generation;
    commit.output = (ULONG)&result;
    REQUIRE(Fcntl(fd, &commit, CUIS_FD_COMMIT) == sizeof(result));
    REQUIRE(result.events == CUIS_READY_CAPTURE_LOST);
    REQUIRE(CUIS(CUIS_ENDPOINT_FD, session, CUIS_FD_RELEASE, 0) == 0);
    return 0;
}

int verify_tracking_capture(void)
{
    CDIS_DISPLAY display;
    CUIS_WINDOW_FRAME frame = {0};
    CUIS_POINTER_STATE event;
    KBD_STATE state;
    gemdos_fd_t commands[2], response[2];
    long session, window, preview, keyboard, child, status, result;
    short x, y;
    UWORD peer;
    unsigned phase = 0;

    REQUIRE(cdis_call(CDIS_DISPLAY_INFO, &display, sizeof(display), 0) == 0);
    REQUIRE(Fpipe(commands) == 0 && Fpipe(response) == 0);
    REQUIRE((child = Pfork()) >= 0);
    if(!child)
    {
        REQUIRE(Fclose(commands[1]) == 0 && Fclose(response[0]) == 0);
        Pterm(tracking_peer(&display, commands[0], response[1]));
    }
    REQUIRE(Fclose(commands[0]) == 0 && Fclose(response[1]) == 0);
    REQUIRE(appl_init() > 0);
    REQUIRE((session = CUIS(CUIS_SESSION_START, 0, 0, 0)) >= 0);
    REQUIRE((window = tracking_window(&display, &frame)) >= 0);
    REQUIRE(CUIS(CUIS_WINDOW_SHOW, window, 0, 0) == 0);
    REQUIRE((preview = tracking_surface(CDIS_INVERT_MASK_LE, 8, 8, 0xff)) >= 0);
    REQUIRE((keyboard = open_keyboard(session)) >= 0 && snapshot(keyboard, 0, 0, 0, 0));
    report("tracking", "ready");
    REQUIRE(snapshot(keyboard, 0, SHIFT, 0, 0));
    REQUIRE(wait_mouse(1, 2, -1) && graf_mkstate(&x, &y, NULL, NULL));
    REQUIRE(cuis_native_call(CUIS_TRACKING_PREVIEW, session, preview, 32, 48, 0, 0) == 0);
    REQUIRE(Fwrite(commands[1], 1, "s") == 1);
    REQUIRE(readable(response[0]) && Fread(response[0], sizeof(peer), &peer) == sizeof(peer));
    REQUIRE(snapshot(keyboard, KBD_CANCEL, 0, 0, 0));
    REQUIRE(CUIS(CUIS_FOCUS_QUERY, window, 0, 0) == 0);
    report("tracking", "shown");
    REQUIRE(wait_mouse(1, 6, x + 24));
    REQUIRE(CUIS(CUIS_WINDOW_AT, x + 24, y, 0) == peer);
    report("tracking", "motion with shift");
    REQUIRE(wait_mouse(1, 4, x + 24));
    REQUIRE(Fread(keyboard, sizeof(state), &state) == EAGAIN);
    REQUIRE(cuis_native_call(CUIS_TRACKING_PREVIEW, session, preview, 72, 48, 0, 0) == 0);
    report("tracking", "stationary modifier");
    REQUIRE(wait_mouse(1, 4, x + 45));
    report("tracking", "motion with control");
    REQUIRE(wait_mouse(0, 4, x + 45));
    REQUIRE(cuis_native_call(CUIS_TRACKING_PREVIEW, session, preview, 72, 48, 0, 0) == EACCDN);
    while((result = CUIS(CUIS_WINDOW_POINTER_READ, window, (ULONG)&event, 0)) == 1)
    {
        if(event.flags & 1)
        {
            if(event.buttons)
            {
                REQUIRE(phase == 0 && event.modifiers == 2);
                phase = 1;
            }
            else
            {
                REQUIRE(phase == 3 && event.modifiers == 4 && event.x == x + 45);
                phase = 4;
            }
        }
        else if(phase == 1 && event.x == x + 24)
        {
            REQUIRE(event.modifiers == 6);
            phase = 2;
        }
        else if(phase == 2 && event.x == x + 45)
        {
            REQUIRE(event.modifiers == 4);
            phase = 3;
        }
    }
    REQUIRE(result == 0 && phase == 4);
    REQUIRE(Fread(keyboard, sizeof(state), &state) == EAGAIN);
    report("tracking", "released");
    REQUIRE(wait_mouse(0, 0, -1));

    REQUIRE(CUIS(CUIS_WINDOW_RAISE, window, 0, 0) == 0);
    report("tracking", "close ready");
    REQUIRE(wait_mouse(1, 0, -1));
    REQUIRE(cuis_native_call(CUIS_TRACKING_PREVIEW, session, preview, 32, 48, 0, 0) == 0);
    report("tracking", "close shown");
    REQUIRE(wait_mouse(1, 2, -1));
    REQUIRE(CUIS(CUIS_WINDOW_HIDE, window, 0, 0) == 0);
    REQUIRE(cuis_native_call(CUIS_TRACKING_PREVIEW, session, preview, 32, 48, 0, 0) == EACCDN);
    REQUIRE(capture_cancelled(session) == 0);
    report("tracking", "closed");
    REQUIRE(wait_mouse(0, 0, -1));
    REQUIRE(Fwrite(commands[1], 1, "x") == 1);
    report("tracking", "exit ready");
    status = Pwaitpid((short)child, 0, NULL);
    REQUIRE(status > 0 && !(status & 0xffffL));
    REQUIRE(cuis_native_call(CUIS_TRACKING_PREVIEW, session, preview, 32, 48, 0, 0) == EACCDN);
    report("tracking", "exited");
    REQUIRE(wait_mouse(0, 0, -1));
    REQUIRE(Fclose(keyboard) == 0 && Fclose(preview) == 0);
    REQUIRE(Fclose(commands[1]) == 0 && Fclose(response[0]) == 0);
    REQUIRE(appl_exit());
    report("tracking", "PASS");
    return 0;
}
