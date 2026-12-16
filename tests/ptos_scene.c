/* Native GEM peer for the ParaMac CUIS/CDIS QEMU test. */
#define AES_LEGACY_API
#include <gem.h>
#include <cuisbind.h>
#include <mint/mintbind.h>
#include <mint/osbind.h>
#include <stdio.h>

#define REQUIRE(test) do { if(!(test)) { puts("ParaMac scene FAIL: " #test); return 1; } } while(0)

static int paint(short window)
{
    GRECT bounds, clip;
    OBJECT box = {-1,-1,-1,G_BOX,LASTOB,0,{0},0,0,0,0};
    int ok;

    if(!wind_update(BEG_UPDATE))
        return 0;
    ok = wind_get_grect(window, WF_WORKXYWH, &bounds)
         && wind_get_grect(window, WF_FIRSTXYWH, &clip);
    if(ok)
    {
        box.ob_spec.index = 0x73;  /* Solid VDI green. */
        box.ob_x = bounds.g_x;
        box.ob_y = bounds.g_y;
        box.ob_width = bounds.g_w;
        box.ob_height = bounds.g_h;
        while(ok && clip.g_w && clip.g_h)
            ok = objc_draw(&box, 0, 0, clip.g_x, clip.g_y, clip.g_w, clip.g_h)
                 && wind_get_grect(window, WF_NEXTXYWH, &clip);
    }
    return wind_update(END_UPDATE) && ok;
}

int main(void)
{
    char *args[] = {"C:\\PARAMAC.PRG", "--logtraps", "--logtraps-filter=SysBeep",
                    "C:\\WINDOWS.BIN", NULL};
    char *env[] = {NULL};
    CUIS_DISPLAY_STATE display;
    long child, status;
    short window, message[8];
    int attempt;

    REQUIRE(appl_init() > 0);
    REQUIRE(mt_graf_surface_handle(&aes_global) > 0);
    REQUIRE((child = Pexecve(100, args[0], args, env)) > 0);
    for(attempt = 0; attempt < 400; ++attempt)
    {
        REQUIRE(cuis_native_call(CUIS_DISPLAY_INFO, (ULONG)&display, 0, 0, 0, 0, 0) == 0);
        if(display.first_window)
            break;
        REQUIRE(Fpoll(NULL, 0, 25) == 0);
    }
    REQUIRE(attempt < 400);
    REQUIRE((window = wind_create(NAME, 158, 101, 182, 135)) > 0);
    REQUIRE(wind_set_str(window, WF_NAME, "Native GEM"));
    REQUIRE(wind_open(window, 158, 101, 182, 135));
    REQUIRE(paint(window));
    puts("ParaMac scene: GEM ready");
    fflush(stdout);

    for(;;)
    {
        short events = evnt_multi(MU_MESAG | MU_TIMER, 0,0,0,0,0,0,0,0,0,0,0,0,0,
                                  message, 50, NULL,NULL,NULL,NULL,NULL,NULL);
        if((events & MU_MESAG) && message[0] == WM_REDRAW)
            REQUIRE(paint(window));
        status = Pwaitpid((short)child, 1, NULL);
        if(status)
            break;
    }
    REQUIRE(status > 0 && (status & 0xffffL) == 0);
    puts("ParaMac scene: guest exited");
    fflush(stdout);
    REQUIRE(Fpoll(NULL, 0, 2000) == 0);
    REQUIRE(wind_close(window) && wind_delete(window) && appl_exit());
    puts("ParaMac scene: GEM exited");
    fflush(stdout);
    REQUIRE(Fpoll(NULL, 0, 2000) == 0);
    return 0;
}
