/* Copyright 1988 - 2005 by Abacus Research and
 * Development, Inc.  All rights reserved.
 */

/*
 * Errors should be handled more cleanly.
 */

#include <base/common.h>


#include <FontMgr.h>
#include <DialogMgr.h>
#include <AppleEvents.h>


#include <quickdraw/cquick.h>
#include <textedit/tesave.h>
#include <mman/mman.h>
#include <menu/menu.h>
#include <prefs/prefs.h>
#include <commandline/flags.h>
#include <time/syncint.h>
#include <vdriver/vdriver.h>
#include <time/vbl.h>
#include <time/time.h>
#include <rsys/segment.h>
#include <rsys/version.h>
#include <base/m68kint.h>
#include <quickdraw/rgbutil.h>
#include <vdriver/refresh.h>
#include <rsys/executor.h>
#include <wind/wind.h>
#include <osevent/osevent.h>
#include <quickdraw/image.h>
#include <rsys/dump.h>
#include <file/file.h>
#include <file/localvolume/filestamp.h>
#include <ctl/ctl.h>
#include <print/print.h>
#include <mman/memsize.h>
#include <vdriver/autorefresh.h>
#include <vdriver/responsiveness.h>
#include <sound/sounddriver.h>
#include <error/system_error.h>
#include <base/emustubs.h>
#include <sane/float.h>
#include <rsys/paths.h>
#include <appleevent/apple_events.h>
#include <rsys/gestalt.h>
#include <rsys/launch.h>
#include <quickdraw/text.h>
#include <rsys/appearance.h>
#include <hfs/hfs_plus.h>
#include <base/cpu.h>
#include <base/ptos_native_68k.h>
#include <base/debugger.h>
#include <base/fault_handler.h>
#include <base/profiling.h>
#include <control/controlserver.h>
#include <error/error.h>
#include <debug/mon_debugger.h>
#include <PowerCore.h>
#include <vdriver/eventrecorder.h>
#include <commandline/command_line.h>
#include <commandline/option_arguments.h>

#ifndef HEADLESS_ONLY
#include "default_vdriver.h"
#endif
#include "headless.h"

#if defined(__linux__) && defined(PERSONALITY_HACK)
#include <sys/personality.h>
#define READ_IMPLIES_EXEC 0x0400000
#endif


#include <ctype.h>

#include <vector>
#if !PARAMAC_PTOS
#include <thread>
#endif
#include <cstdlib>

#include <iostream>

using namespace Executor;
using namespace std;

static bool use_native_code_p = true;
#if PARAMAC_ENABLE_CXMON
static bool breakOnProcessStart = false;
static std::vector<std::string> debugCommands;
#endif
static bool logtraps = false;
static std::string logTrapFilter;
static int unresponsive_timeout_ticks = 60;
static bool mouse_capture_enabled = true;
static std::string keyboard;
static bool list_keyboards_p = false;

#if PARAMAC_ENABLE_CONTROL
/* Empty means no agent control socket. */
static std::string controlEndpoint;
#endif

static bool flag_direct = false;

static bool flag_headless = false;
#if PARAMAC_NATIVE_68K
static bool requireNative68K = false;
static bool emulate68K = false;
#endif
static std::optional<fs::path> flag_record, flag_playback;

/* 0 means "use default". */
static int flag_width, flag_height;
/* 0 means "use default". */
static int flag_bpp;
static bool flag_grayscale;


static void reportBadArgs()
{
    fprintf(stderr,
            "Type \"%s --help\" for a list of command-line options.\n",
            ROMlib_appname.c_str());
    exit(-10);
}

static void checkBadArgs(const std::vector<std::string>& args)
{
    bool bad_arg_p = false;

    if(!args.empty())
    {
        /* Only complain if we see something with a leading dash; anything
         * else might be a file to launch.
         */
        for(const auto& arg : args)
        {
            if(arg[0] == '-')
            {
                fprintf(stderr, "%s: unknown option `%s'\n",
                        ROMlib_appname.c_str(), arg.c_str());
                bad_arg_p = true;
            }
            else
                break;
        }
    }

    if(bad_arg_p)
        reportBadArgs();
}

static void updateArgcArgv(int& argc, char **argv, std::vector<std::string>& args)
{
    for(int i = 0; i < args.size(); i++)
        argv[i + 1] = args[i].data();
    argc = args.size() + 1;
    argv[argc] = nullptr;
}

struct SilentBadArgException {};


static std::vector<std::string> parseCommandLine(int& argc, char **argv)
{
    CommandLine options;

    bool modeHelp = false, modeKeyboards = false, modeVersion = false;

    options.group("Getting Information");
    options.flag("help,h", modeHelp, "display help message");
    options.flag("version,v", modeVersion, "display version");
    options.flag("keyboards", modeKeyboards, "display all supported keyboard layouts");

    options.group("Screen");
    options.value<int>("bpp", "screen depth (1,2,4,8,16,32)",
        [](int value) {
            if(value < 1 || value > 32 || (value & (value - 1)))
                return false;
            flag_bpp = value;
            return true;
        });
    options.value<Size2D>("size", "screen size in pixels",
        [](Size2D value) {
            if(value.width < 512 || value.height < 342)
                return false;
            flag_width = value.width;
            flag_height = value.height;
            return true;
        });
    options.value<double>("scale", "display scale relative to a standard (non-high-DPI) display. "
            "The default of 1 shows one emulated pixel per host pixel on a "
            "standard display and two per host pixel on a high-DPI display; "
            "1.5 gives 3x on high-DPI and 1x on standard displays; 2 gives "
            "4x on high-DPI and 2x on standard displays.",
        [](double value) {
            if(!(value > 0))
                return false;
            screen_scale = value;
            return true;
        });
    options.flag("grayscale", flag_grayscale, "grayscale graphics (for use with --bpp 2,4,8)");


    options.group("Printing");
    options.flag("print", ROMlib_print, "tell emulated application to print the specified document(s)");
    options.flag("cities", ROMlib_fontsubstitution, "do not substitute standard PostScript fonts for classic Mac fonts", false);
    options.value<VersionNumber>("prvers", "printer driver version to report to the application",
        [](VersionNumber value) {
            if(value.minor >= 10 || value.patch != 0)
                return false;
            ROMlib_PrDrvrVers = value.major * 10 + value.minor;
            return true;
        });
    options.value<Size2D>("prres", "printer resolution",
        [](Size2D value) {
            if(value.width < 60 || value.height < 60)
                return false;
            ROMlib_optional_res_x = value.width;
            ROMlib_optional_res_y = value.height;
            return true;
        });

    options.group("Automated Testing");
#ifdef HEADLESS_ONLY
    options.flag("headless", flag_headless, "disable all graphics output (always on in this build)");
#else
    options.flag("headless", flag_headless, "disable all graphics output");
#endif
    options.flag("direct", flag_direct, "require a Macintosh application and exit when it quits");
#if PARAMAC_NATIVE_68K
    options.flag("native-68k", requireNative68K, "require direct execution of Macintosh 68k code");
    options.flag("emulate-68k", emulate68K, "use syn68k for Macintosh 68k code");
#endif
    options.value<fs::path>("record", "record events to file",
        [&](fs::path value) {
            flag_record = std::move(value);
            return true;
        });
    options.value<fs::path>("playback", "play back events from file",
        [&](fs::path value) {
            flag_playback = std::move(value);
            return true;
        });
#if PARAMAC_ENABLE_CONTROL
    options.store("control", controlEndpoint, "expose an agent control socket: auto, unix:<path>, or tcp:<host>:<port>");
#endif
    options.flag("no-suspend-events", send_suspend_resume_events, "do not tell the application that Executor went to the background, so an "
            "agent can keep driving an interactive session without the application "
            "deactivating its windows.  Held keys and the mouse button are still "
            "released, with the key-up and mouse-up events the application would have "
            "received", false);
    options.value<Ratio>("timewarp", "speed up or slow down time",
        [](Ratio value) {
            if(value.numer <= 0 || value.denom <= 0)
                return false;
            ROMlib_SetTimewarp(value.numer, value.denom);
            return true;
        });

    options.group("Debugging");
    options.flag("logtraps", logtraps, "print all operating system and toolbox calls and their arguments");
    options.store("logtraps-filter", logTrapFilter, "with --logtraps, restrict output to trap names matching these comma-separated wildcards (e.g. \"PB*,FS*,HOpen*\")");
#if PARAMAC_ENABLE_CXMON
    options.flag("break", breakOnProcessStart, "break into debugger at program start");
    options.value<std::string>("debug-cmd", "run a debugger command at startup (e.g. \"atb \\\"PBGetFInfo/PBHGetFInfo\\\"\"); may be repeated",
        [](std::string value) {
            debugCommands.push_back(std::move(value));
            return true;
        }, std::nullopt, true);
#endif
    options.value<std::string>("debug", "enable certain debugging output and consistency checks.  This "
            "is primarily used by ARDI developers, but we are making it "
            "available during the pre-beta period to expert users.  The next "
            "argument must be a list of comma-separated words describing which "
            "debug options you want enabled.  You can abbreviate the debug "
            "options as long as the abbreviation is unambiguous.  Here is a "
            "list of the options (some of which may do nothing):  "
            "\"all\" enables all debugging options, "
            "\"fslog\" enables filesystem call logging, "
            "\"memcheck\" enables heap consistency checking (slow!), "
            "\"textcheck\" enables text record consistency checking (slow!), "
            "\"trace\" enables miscellaneous  trace information, "
            "\"sound\" enables miscellaneous sound logging information, "
            "\"trapfailure\" enables warnings when traps return error codes, "
            "\"errno\" enables some C library-related warnings, "
            "\"unexpected\" enables warnings for unexpected events, "
            "\"unimplemented\" enables warnings for unimplemented traps, "
            "\"segfault\" reports the guest address (and, with instruction "
            "tracking, the guest PC) when emulated code faults.  "
            "Example: \"executor -debug unimp,trace\"",
        [](const std::string& value) {
            if(!error_parse_option_string(value.c_str()))
                throw SilentBadArgException();
            return true;
        });


    options.group("Emulation");
    options.flag("ppc", ROMlib_prefer_ppc, "prefer PowerPC code in FAT binaries");
#ifdef GENERATE_NATIVE_CODE
    options.flag("no-jit", use_native_code_p, "enable JIT compiler", false);
#endif
    options.value<MemorySize>("applzone", "specify the memory to allocate for the application being run, "
            "e.g. \"executor -applzone 4M\" would make four megabytes "
            "of RAM available to the application.  \"applzone\" stands for "
            "\"application zone\".",
        [](MemorySize value) {
            ROMlib_applzone_size = value.size;
            return true;
        });
    options.store("syszone", ROMlib_syszone_size, "like -applzone, but specifies the amount of memory to make "
            "available to Executor's internal system software.");
    options.store("stack", ROMlib_stack_size, "like -applzone, but specifies the amount of stack memory to allocate.");
    options.value<VersionNumber>("system", "specify the system version that executor reports to applications",
        [](VersionNumber value) {
            if(value.major >= 10 || value.minor >= 16 || value.patch >= 16)
                return false;
            system_version = CREATE_SYSTEM_VERSION(value.major, value.minor, value.patch);
            return true;
        });

    options.group("Sound");
    options.flag("nosound", sound_disabled_p, "disabe sound output", false);

    options.group("Miscellaneous");
    options.flag("noclock", ROMlib_noclock, "disable timer interrupt");
    options.flag("speech", ROMlib_speech_enabled, "enable speech manager (mac hosts only)");
    options.flag("noautorefresh", do_autorefresh_p, "turns off automatic detection of programs that bypass QuickDraw", false);
    options.store("refresh", ROMlib_refresh, "Handle programs that bypass QuickDraw, at a performance penalty."
            "Follow -refresh with an number indicating how many 60ths of a second "
            "to wait between each screen refresh, e.g. \"executor -refresh 10\".", "10");
    options.value<std::string>("appearance", "(mac or windows) specify the appearance of windows and "
                    "menus.  For example \"executor -appearance windows\" will make each "
                    "window have a blue title bar",
        [](const std::string& value) {
            if(!ROMlib_parse_appearance(value.c_str()))
                throw SilentBadArgException();
            return true;
        });
    options.flag("scancodes", ROMlib_use_scan_codes, "different form of key mapping (may be useful in "
            "conjunction with -keyboard; not supported for all vdrivers)");
    options.store("keyboard", keyboard, "choose a specific keyboard map");
#if defined(__linux__)
    options.flag("nodrivesearch", nodrivesearch_p, "Do not look for a floppy drive, CD-ROM drive or any other drive "
            "except as specified by the MacVolumes environment variable");
#endif
    options.flag("nobrowser", ROMlib_nobrowser, "don't run Browser");
    options.flag("dont-use-inodes", dontUseInodes, "identify files by host name and kind instead of inode");
    options.flag("sticky", ROMlib_sticky_menus_p, "sticky menus");
    options.store("unresponsive-timeout", unresponsive_timeout_ticks, "number of 60ths of a second the application may go without calling "
            "SystemTask or WaitNextEvent before the emulator captures the mouse "
            "(classic-Mac implicit mouse capture; 60 ticks == 1 second)");
    options.flag("no-mouse-capture", mouse_capture_enabled, "do not capture the mouse when the application stops pumping events", false);

    std::vector<std::string> unrecognized;

    try
    {
        unrecognized = options.parse(argc, argv);
#if PARAMAC_NATIVE_68K
        if(requireNative68K && emulate68K)
            throw std::runtime_error("--native-68k and --emulate-68k are mutually exclusive");
#endif

        std::cout << argc << ":";
        for(int i = 0; i < argc; i++)
            std::cout << " " << argv[i];
        std::cout << std::endl;

    }
    catch (const std::runtime_error& err)
    {
        std::cerr << err.what() << '\n';
        exit(1);
    }
    catch (const SilentBadArgException&)
    {
        exit(1);
    }
    for(auto x : unrecognized)
        std::cout << " " << x;
    std::cout << std::endl;
    if(modeHelp)
    {
        options.printHelp(std::cout);
        exit(0);
    }
    else if(modeVersion)
    {
        fprintf(stdout, "%s\n", ROMlib_executor_full_name);
        exit(0);
    }
    else if(modeKeyboards)
    {
        list_keyboards_p = true;
        flag_headless = true;
    }

    return unrecognized;
}

extern std::vector<std::string> argsHack;

#if PARAMAC_PTOS
extern "C"  // The SDK's native ELF startup calls the C entry point.
#endif
int main(int argc, char **argv)
{
#if defined(__linux__) && defined(PERSONALITY_HACK)
    int pers;

    // TODO: figure out how much of this is still necessary.
    // MMAP_PAGE_ZERO should be unnecessary now,
    // but the 32-bit optimized assembly stuff might need READ_IMPLIES_EXEC.
    pers = personality(0xffffffff);
    if((pers & MMAP_PAGE_ZERO) == 0)
    {
        if(personality(pers | MMAP_PAGE_ZERO | READ_IMPLIES_EXEC) == 0)
            execv(argv[0], argv);
    }
#endif

    /* Guarantee various time variables are set up properly. */
    msecs_elapsed();

    ROMlib_appname = fs::path(argv[0]).filename().string();
    auto remainingArgs = parseCommandLine(argc, argv);

    if(flag_playback)
        EventSink::instance = std::make_unique<EventPlayback>(*flag_playback);
    else if(flag_record)
        EventSink::instance = std::make_unique<EventRecorder>(*flag_record);
    else
        EventSink::instance = std::make_unique<EventSink>();

    updateArgcArgv(argc, argv, remainingArgs);

#ifdef HEADLESS_ONLY
    vdriver = std::make_unique<HeadlessVideoDriver>(EventSink::instance.get());
#else
    if(flag_headless)
        vdriver = std::make_unique<HeadlessVideoDriver>(EventSink::instance.get());
    else
        vdriver = std::make_unique<DefaultVDriver>(EventSink::instance.get(), argc, argv);
#endif

    remainingArgs = std::vector<std::string>(argv + 1, argv + argc);

    Responsiveness::instance().setTimeoutTicks(unresponsive_timeout_ticks);
    Responsiveness::instance().setEnabled(mouse_capture_enabled);
    if(std::getenv("EXECUTOR_FORCE_UNRESPONSIVE"))
        Responsiveness::instance().setForceCaptured(true);
    
    checkBadArgs(remainingArgs);
    argsHack = remainingArgs;

    const bool direct = PARAMAC_PTOS || flag_direct;
    if(direct && remainingArgs.empty())
    {
        fprintf(stderr, "%s: a Macintosh application path is required\n", ROMlib_appname.c_str());
        return EXIT_FAILURE;
    }
    ROMlib_exit = direct;

    int exitStatus = EXIT_SUCCESS;
    auto runExecutor = [&] {
        tracy::SetThreadName("emulator");
        try
        {
            if(ERROR_ENABLED_P(ERROR_SEGFAULT))
            {
                // Report guest memory faults (and, with tracking, the faulting
                // guest PC) instead of dying with a bare SIGSEGV.  Tracking must
                // be enabled before any guest code is translated.
                syn68k_track_pc = 1;
                installFaultHandler();
            }

            char thingOnStack; /* used to determine an approximation of the stack base address */
            InitMemory(&thingOnStack);
#if PARAMAC_PTOS && !defined(TWENTYFOUR_BIT_ADDRESSING)
            if(logtraps && ROMlib_offset == 0)
                fprintf(stderr, "ParaMac: Macintosh RAM mapped at address zero\n");
#endif
#if PARAMAC_NATIVE_68K
            if(!emulate68K)
                native68KEnabled = initNative68K(logtraps);
            if(requireNative68K && !native68KEnabled)
            {
                fprintf(stderr, "ParaMac: native 68k requires an identity mapping at address zero\n");
                exitStatus = EXIT_FAILURE;
                return;
            }
#endif

            initialize_68k_emulator(nullptr,
                                    use_native_code_p,
                                    (uint32_t *)SYN68K_TO_US(0),
                                    0);

            EM_A7 = ptr_to_longint(LM(CurStackBase));

            Executor::traps::init(logtraps, logTrapFilter);
            InitLowMem();
            syncint_init(); // timer interrupts: must not be inited before cpu & trapvevtors

            ROMlib_InitGDevices(flag_width, flag_height, flag_bpp, flag_grayscale);
            
            ROMlib_eventinit();
            hle_init();

            Responsiveness::instance().reset();

            ROMlib_fileinit();

            InitUtil();

            InitResources();
            
            ROMlib_set_system_version(system_version);

            {
                bool keyboard_set_failed = false;

                if(!keyboard.empty())
                {
                    keyboard_set_failed = !ROMlib_set_keyboard(keyboard.c_str());
                    if(keyboard_set_failed)
                        printf("``%s'' is not an available keyboard\n", keyboard.c_str());
                }

                if(keyboard_set_failed || list_keyboards_p)
                    display_keyboard_choices();
            }

            if(const auto invalid = InitAppFiles(remainingArgs, direct))
            {
                fprintf(stderr, "%s: cannot open '%s' as a Macintosh %s\n",
                        ROMlib_appname.c_str(), remainingArgs[*invalid].c_str(),
                        *invalid == 0 ? "application" : "document");
                exitStatus = EXIT_FAILURE;
                throw ExitToShellException();
            }

            InitFonts();

        #if !defined(NDEBUG)
            dump_init(nullptr);
        #endif

            ROMlib_color_init();

            wind_color_init();
            image_inits();  // must be called after `ROMlib_color_init ()'
            sb_ctl_init();  //  must be after `image_inits ()'

            AE_init();

            {
                INTEGER env = 0;
                ROMlib_Fsetenv(inout(env), 0);
            }

            sound_init();

            set_refresh_rate(ROMlib_refresh);

#if PARAMAC_ENABLE_CXMON
            InitMonDebugger();
            base::Debugger::instance->setBreakOnProcessEntry(breakOnProcessStart);
            RunDebuggerCommands(debugCommands);
#endif

#if PARAMAC_ENABLE_CONTROL
            /* Start the control socket only now: its existence means the
             * session is usable, so no readiness handshake is needed. */
            control::startServer(controlEndpoint);
#endif

            executor_main();
            ExitToShell();
        }
        catch(const ExitToShellException&)
        {
            if(direct && ROMlib_launch_failure != launch_no_failure)
                exitStatus = EXIT_FAILURE;
        }

#if PARAMAC_ENABLE_CONTROL
        /* Stop answering control requests; queued commands are cancelled, not
         * completed (see docs/ai/2026-11-06-agent-control-design.md). */
        control::requestStop();
#endif

        vdriver->endEventLoop();

        /* Disarm the timer before this thread exits: a SIGALRM that fires
         * afterwards would otherwise be delivered to another thread, whose
         * handler forwards it to our now-dead pthread_t. */
        syncint_shutdown();
    };

    // The headless driver's event loop is empty, so it needs no UI thread.
#if PARAMAC_PTOS
    runExecutor();
#else
    std::thread executorThread(runExecutor);
    vdriver->runEventLoop();
    executorThread.join();
#endif

#if PARAMAC_ENABLE_CONTROL
    /* Join the control io thread before vdriver is destroyed, so no frame read
     * can touch a freed framebuffer. */
    control::join();
#endif

    vdriver.reset();

    return exitStatus;
}
