/* Native GEM peer for the ParaMac CUIS/CDIS QEMU test. */
#define AES_LEGACY_API
#include <gem.h>
#include <cuisbind.h>
#include <mint/mintbind.h>
#include <mint/osbind.h>
#include <stdio.h>
#include <string.h>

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

static int integration_key(short window)
{
    short last_x = -1, last_y = -1;
    unsigned attempt;
    for(attempt = 0; attempt < 160; ++attempt)
    {
        short key, message[8];
        const short events = evnt_multi(MU_KEYBD | MU_MESAG | MU_TIMER, 0,0,0,0,0,0,0,0,0,0,0,0,0,
                                        message, 50, NULL,NULL,NULL,NULL,&key,NULL);
        if(window > 0 && (events & MU_MESAG) && message[0] == WM_TOPPED)
            REQUIRE(wind_set_int(window, WF_TOP, 0));
        if(window > 0 && (events & MU_MESAG) && message[0] == WM_REDRAW)
            REQUIRE(paint(window));
        if(events & MU_KEYBD)
            return key & 255;
        short x, y, buttons, modifiers;
        if(graf_mkstate(&x, &y, &buttons, &modifiers) && (x != last_x || y != last_y))
        {
            printf("ParaMac scene: pointer %d %d\n", x, y);
            fflush(stdout);
            last_x = x;
            last_y = y;
        }
    }
    return -1;
}

static long read_document(const char *path, char data[1024])
{
    const long file = Fopen(path, 0x20);
    if(file < 0)
        return file;
    const long length = Fread(file, 1024, data);
    return Fclose(file) != 0 ? -1 : length;
}

static int integration(short gem_id)
{
    static const char scrap[] = "V:\\ram\\SCRAP.TXT";
    static const char expected[] = "M\x82\r\n\xb3";
    static const char external[] = "G\x99\r\n\x85";
    static const char tail_args[] =
        "--logtraps --logtraps-filter=SysBeep,AE*,FSp*,*Scrap C:\\WINDOWS.BIN \"C:\\Sketch 1.MPT\"";
    char tail[sizeof(tail_args) + 1] = {sizeof(tail_args) - 1};
    short mac_id = -1, type = 0, id, message[8];
    char label[9];
    unsigned attempt;
    char data[1024], resource[1024], after[1024];
    const char *document_path = "C:\\Sketch 1.MPT";
    const char *resource_path = "C:\\._Sketch 1.MPT";
    const long data_length = read_document(document_path, data);
    const long resource_length = read_document(resource_path, resource);
    REQUIRE(data_length == 9 && resource_length > 0 && resource_length < (long)sizeof(resource));

    REQUIRE(scrp_write("V:\\ram"));
    REQUIRE(shel_write(SWM_NEWMSG, NM_APTERM, 0, NULL, NULL));
    memcpy(tail + 1, tail_args, sizeof(tail_args));
    const short pid = shel_write(SWM_LAUNCH, 0, CL_PARSE, "C:\\PARAMAC.PRG", tail);
    REQUIRE(pid > 0);

    for(attempt = 0; attempt < 400 && mac_id < 0; ++attempt)
    {
        if(appl_search(APP_FIRST, label, &type, &id))
            do
            {
                if(!strcmp(label, "WINDOWS ") && type == APP_APPLICATION)
                {
                    mac_id = id;
                    break;
                }
            } while(appl_search(APP_NEXT, label, &type, &id));
        if(mac_id < 0)
            REQUIRE(Fpoll(NULL, 0, 25) == 0);
    }
    REQUIRE(mac_id > 0 && mac_id != gem_id);
    REQUIRE(appl_find((const char *)(0xffff0000UL | (unsigned short)pid)) == mac_id);

    for(attempt = 0; attempt < 400; ++attempt)
    {
        const long document = cuis_native_call(CUIS_WINDOW_AT, 83, 91, 0, 0, 0, 0);
        const long palette = cuis_native_call(CUIS_WINDOW_AT, 388, 212, 0, 0, 0, 0);
        if(document > 0 && palette > 0 && document != palette)
            break;
        REQUIRE(Fpoll(NULL, 0, 25) == 0);
    }
    REQUIRE(attempt < 400);
    const short window = wind_create(NAME, 158, 101, 182, 135);
    REQUIRE(window > 0 && wind_set_str(window, WF_NAME, "Native GEM"));
    REQUIRE(wind_open(window, 158, 101, 182, 135));
    REQUIRE(paint(window));
    REQUIRE(appl_control(gem_id, APC_TOP, NULL));
    puts("ParaMac integration: discovered, GEM front");
    fflush(stdout);
    REQUIRE(integration_key(window) == 'i');
    REQUIRE(appl_control(mac_id, APC_TOP, NULL));
    puts("ParaMac integration: Mac front");
    fflush(stdout);

    int observed = 0;
    for(attempt = 0; attempt < 320; ++attempt)
    {
        const long file = Fopen(scrap, 0x20);
        if(file >= 0)
        {
            char text[sizeof(expected)] = {0};
            const long length = Fread(file, sizeof(text), text);
            REQUIRE(Fclose(file) == 0);
            if(length == sizeof(expected) - 1 && !memcmp(expected, text, length))
            {
                observed = 1;
                break;
            }
        }
        REQUIRE(Fpoll(NULL, 0, 25) == 0);
    }
    REQUIRE(observed);
    long file = Fcreate(scrap, 0);
    REQUIRE(file >= 0 && Fwrite(file, sizeof(external) - 1, external) == sizeof(external) - 1);
    REQUIRE(Fclose(file) == 0);
    puts("ParaMac integration: GEM replaced Mac text");
    fflush(stdout);

    REQUIRE(integration_key(window) == 'i');
    REQUIRE(Fdelete(scrap) == 0);
    REQUIRE(appl_control(mac_id, APC_TOP, NULL));
    puts("ParaMac integration: GEM cleared text");
    fflush(stdout);

    REQUIRE(integration_key(window) == 'q');
    REQUIRE(shel_write(SWM_SHUTDOWN, 0, SD_COMPLETE, NULL, NULL));
    int refused = 0, completed = 0, exited = 0;
    for(attempt = 0; attempt < 150 && (!completed || !exited); ++attempt)
    {
        const short events = evnt_multi(MU_MESAG | MU_TIMER, 0,0,0,0,0,0,0,0,0,0,0,0,0,
                                        message, 50, NULL,NULL,NULL,NULL,NULL,NULL);
        if(events & MU_MESAG)
        {
            if(message[0] == AP_TFAIL)
            {
                REQUIRE(!refused && !completed && !exited && appl_control(mac_id, APC_TOP, NULL));
                refused = 1;
                REQUIRE(shel_write(SWM_SHUTDOWN, 0, SD_COMPLETE, NULL, NULL));
            }
            if(message[0] == SHUT_COMPLETED)
                completed = 1;
            if(message[0] == CH_EXIT && message[3] == pid)
            {
                REQUIRE(message[4] == 0);
                exited = 1;
            }
        }
    }
    REQUIRE(refused && completed && exited && !appl_control(mac_id, APC_TOP, NULL));
    REQUIRE(shel_write(SWM_SHUTDOWN, 0, SD_ABORT, NULL, NULL));
    REQUIRE(read_document(document_path, after) == data_length && !memcmp(data, after, data_length));
    REQUIRE(read_document(resource_path, after) == resource_length &&
            !memcmp(resource, after, resource_length));
    puts("ParaMac integration: shutdown and cleanup verified");
    fflush(stdout);
    return 0;
}

int main(void)
{
    char *args[] = {"C:\\PARAMAC.PRG", "--logtraps", "--logtraps-filter=SysBeep",
                    "C:\\WINDOWS.BIN", NULL, NULL};
    char *desktop_args[] = {"C:\\DESKTOP.PRG", NULL};
    char *classic_desktop_args[] = {"C:\\PARA.TOS", "C:\\DESKTOP.PRG", NULL};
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
    const short gem_id = appl_init();
    REQUIRE(gem_id > 0);
    REQUIRE(mt_graf_surface_handle(&aes_global) > 0);
    const long integration_test = Fopen("C:\\DESKTOP.TST", 0);
    if(integration_test >= 0)
        REQUIRE(Fclose(integration_test) == 0);
    char **launcher = desktop_args;
    desktop = Fopen(classic_desktop_args[0], 0);
    if(desktop >= 0)
    {
        REQUIRE(Fclose(desktop) == 0);
        launcher = classic_desktop_args;
    }
    desktop = Fopen(launcher[0], 0);
    if(desktop >= 0)
    {
        const short needed = APCI_HASMBAR | (launcher == desktop_args ? APCI_HASDESK : 0);
        REQUIRE(Fclose(desktop) == 0);
        REQUIRE((desktop = Pexecve(100, launcher[0], launcher, env)) > 0);
        for(attempt = 0; attempt < 400; ++attempt)
        {
            /* AES appl_find uses the 0xffff selector for a PROCESS PID. */
            const short id = appl_find((const char *)(0xffff0000UL | (unsigned short)desktop));
            short capabilities;
            if(id > 0 && appl_control(id, APC_INFO, &capabilities) &&
               (capabilities & needed) == needed)
                break;
            REQUIRE(Pwaitpid((short)desktop, 1, NULL) == 0);
            REQUIRE(Fpoll(NULL, 0, 25) == 0);
        }
        REQUIRE(attempt < 400);
        puts(launcher == desktop_args ? "ParaMac scene: Native TeraDesk desktop ready" :
                                       "ParaMac scene: TeraDesk menu ready");
        fflush(stdout);
    }
    if(integration_test >= 0)
    {
        if(desktop > 0)
            for(;;)
                integration_key(0);
        const int result = integration(gem_id);
        appl_exit();
        return result;
    }
#if defined(__m68k__)
    if(input < 0 && menus < 0)
    {
        args[4] = args[3];
        args[3] = "--native-68k";
    }
#endif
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
