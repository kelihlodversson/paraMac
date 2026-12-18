/* Exercise retained-window presentation with two native CUIS sessions. */
#include <cdisbind.h>
#include <cuisbind.h>
#include <fpipe.h>
#include <fpoll_abi.h>
#include <gemerror.h>
#include <kbd.h>
#include <mint/mintbind.h>
#include <mint/osbind.h>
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
