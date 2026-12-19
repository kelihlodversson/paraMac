/* Native GEM peer for the ParaMac CUIS/CDIS QEMU test. */
#define AES_LEGACY_API
#include <gem.h>
#include <cuisbind.h>
#include <mint/mintbind.h>
#include <mint/osbind.h>
#include <stdio.h>

#define REQUIRE(test) do { if(!(test)) { puts("ParaMac scene FAIL: " #test); return 1; } } while(0)

int verify_nonactivating_show(void);
int verify_tracking_capture(void);

static int install_menu(void)
{
    static char title[] = " GEM ";
    static char item[] = "Open";
    static OBJECT tree[] = {
        {-1, 1, 4, G_IBOX, 0, 0, {0}, 0, 0, 120, 21},
        {4, 2, 2, G_BOX, 0, 0, {.index = 0x1173}, 0, 0, 120, 21},
        {1, 3, 3, G_IBOX, 0, 0, {0}, 0, 0, 120, 21},
        {2, -1, -1, G_TITLE, 0, 0, {.free_string = title}, 0, 0, 60, 21},
        {0, 5, 5, G_IBOX, OF_HIDETREE, 0, {0}, 0, 0, 120, 21},
        {4, 6, 6, G_BOX, 0, 0, {.index = 0xff1170}, 0, 21, 100, 24},
        {5, -1, -1, G_STRING, OF_LASTOB, 0, {.free_string = item}, 0, 0, 100, 24},
    };
    short cell_width, cell_height, box_width, box_height;
    if(!graf_handle(&cell_width, &cell_height, &box_width, &box_height))
        return 0;
    tree[0].ob_height = tree[1].ob_height = tree[2].ob_height = tree[3].ob_height = box_height;
    tree[5].ob_y = box_height;
    return menu_bar(tree, MENU_INSTALL);
}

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
    char *desktop_args[] = {"C:\\PARA.TOS", "C:\\DESKTOP.PRG", NULL};
    char *env[] = {NULL};
    char *input_env[] = {"EXECUTOR_WHEEL_DEBUG=1", NULL};
    CUIS_DISPLAY_STATE display;
    long child, status, input, desktop, menus;
    short window, message[8];
    int attempt;

    input = Fopen("C:\\INPUT.TST", 0);
    if(input >= 0)
    {
        REQUIRE(Fclose(input) == 0);
        REQUIRE(verify_nonactivating_show() == 0);
        REQUIRE(verify_tracking_capture() == 0);
    }
    menus = Fopen("C:\\MENU.TST", 0);
    if(menus >= 0)
    {
        REQUIRE(Fclose(menus) == 0);
        input = 0;
    }
    REQUIRE(appl_init() > 0);
    REQUIRE(mt_graf_surface_handle(&aes_global) > 0);
    desktop = Fopen(desktop_args[0], 0);
    if(desktop >= 0)
    {
        REQUIRE(Fclose(desktop) == 0);
        REQUIRE((desktop = Pexecve(100, desktop_args[0], desktop_args, env)) > 0);
        for(attempt = 0; attempt < 400; ++attempt)
        {
            /* AES appl_find uses the 0xffff selector for a PROCESS PID. */
            const short id = appl_find((const char *)(0xffff0000UL | (unsigned short)desktop));
            short capabilities;
            if(id > 0 && appl_control(id, APC_INFO, &capabilities) && (capabilities & APCI_HASMBAR))
                break;
            REQUIRE(Pwaitpid((short)desktop, 1, NULL) == 0);
            REQUIRE(Fpoll(NULL, 0, 25) == 0);
        }
        REQUIRE(attempt < 400);
        puts("ParaMac scene: TeraDesk menu ready");
        fflush(stdout);
    }
    REQUIRE((child = Pexecve(100, args[0], args, input >= 0 ? input_env : env)) > 0);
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
    if(menus >= 0)
        REQUIRE(install_menu());
    REQUIRE(paint(window));
    puts("ParaMac scene: GEM ready");
    fflush(stdout);

    short x = -1, y = -1, buttons = 0;
    long menu_height = -1;
    int mac_exited = 0, raised_during_capture = 0, tested_menu_contention = 0;
    for(;;)
    {
        short key, mx, my, mb, modifiers;
        const short mask = MU_MESAG | MU_TIMER | (input >= 0 ? MU_KEYBD | MU_BUTTON : 0);
        short events = evnt_multi(mask, 1,1,!buttons,0,0,0,0,0,0,0,0,0,0,
                                  message, 50, &mx,&my,&mb,&modifiers,&key,NULL);
        if((events & MU_MESAG) && message[0] == WM_REDRAW)
            REQUIRE(paint(window));
        if(input >= 0)
        {
            if(menus >= 0)
            {
                REQUIRE(cuis_native_call(CUIS_DISPLAY_INFO, (ULONG)&display, 0, 0, 0, 0, 0) == 0);
                if(display.menu_height != menu_height)
                {
                    menu_height = display.menu_height;
                    printf("ParaMac scene: menu height %ld\n", menu_height);
                }
            }
            if((events & MU_MESAG) && message[0] == WM_TOPPED)
            {
                REQUIRE(wind_set_int(window, WF_TOP, 0));
                puts("ParaMac scene: GEM activated");
            }
            if(events & MU_KEYBD)
            {
                printf("ParaMac scene: GEM key %d\n", key & 255);
                if(menus >= 0 && !mac_exited && (key & 255) == 'w')
                {
                    short id = appl_find((const char *)(0xffff0000UL | (unsigned short)child));
                    REQUIRE(id > 0 && appl_control(id, APC_TOP, NULL));
                    puts("ParaMac scene: windowless Mac activated");
                }
                if(mac_exited && (key & 255) == 'v')
                    break;
            }
            if(events & MU_BUTTON)
            {
                buttons = mb & 1;
                printf("ParaMac scene: GEM button %d\n", buttons);
            }
            if(graf_mkstate(&mx, &my, &mb, &modifiers))
            {
                if(x != mx || y != my)
                {
                    x = mx;
                    y = my;
                    printf("ParaMac scene: pointer %d %d\n", x, y);
                }
                if(!raised_during_capture && x == 300 && y == 112 && (mb & 1) && (modifiers & 4))
                {
                    REQUIRE(wind_set_int(window, WF_TOP, 0));
                    raised_during_capture = 1;
                    puts("ParaMac scene: GEM activated during capture");
                }
                if(menus >= 0 && !tested_menu_contention && x == 620 && y == 320)
                {
                    REQUIRE(wind_update(BEG_UPDATE));
                    puts("ParaMac scene: GEM holds display");
                    fflush(stdout);
                    for(attempt = 0; attempt < 400; ++attempt)
                    {
                        REQUIRE(graf_mkstate(&mx, &my, &mb, &modifiers));
                        if(mx != 620 || my != 320)
                            break;
                        REQUIRE(Fpoll(NULL, 0, 25) == 0);
                    }
                    REQUIRE(wind_update(END_UPDATE));
                    REQUIRE(attempt < 400);
                    tested_menu_contention = 1;
                    puts("ParaMac scene: GEM released display");
                }
            }
            fflush(stdout);
        }
        if(!mac_exited && (status = Pwaitpid((short)child, 1, NULL)))
        {
            REQUIRE(status > 0 && (status & 0xffffL) == 0);
            puts("ParaMac scene: guest exited");
            fflush(stdout);
            mac_exited = 1;
            if(input < 0)
                break;
        }
        if(desktop > 0)
            REQUIRE(Pwaitpid((short)desktop, 1, NULL) == 0);
    }
    REQUIRE(Fpoll(NULL, 0, 2000) == 0);
    REQUIRE(wind_close(window) && wind_delete(window) && appl_exit());
    puts("ParaMac scene: GEM exited");
    fflush(stdout);
    REQUIRE(Fpoll(NULL, 0, 2000) == 0);
    return 0;
}
