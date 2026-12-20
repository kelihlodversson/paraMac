#include <mint/osbind.h>
#include <stdio.h>

static long launch(char *application, char *document, int native)
{
    char *args[] = {"C:\\PARAMAC.ELF", "--headless", "--logtraps",
                    "--logtraps-filter=SysBeep,Delay,ExitToShell", application, document, NULL, NULL};
    char *env[] = {NULL};
    if(native) {
        args[4] = "--native-68k";
        args[5] = application;
        args[6] = document;
    }
    return Pexecve(0, args[0], args, env);
}

int main(void)
{
    puts("ParaMac smoke: BEGIN");
    long smoke = launch("C:\\SMOKE.BIN", NULL,
#if defined(__m68k__)
                        1
#else
                        0
#endif
    );
    printf("ParaMac smoke: guest exit %ld\n", smoke);
    if(smoke != 0)
        return 1;

#if defined(__m68k__)
    puts("ParaMac smoke: PPC BEGIN");
    long ppc = launch("C:\\PPC.BIN", NULL, 0);
    printf("ParaMac smoke: PPC exit %ld\n", ppc);
    if(ppc != 0)
        return 1;
#endif

    long missing = launch("MISSING.BIN", NULL, 0);
    long document = launch("DOCUMENT.TXT", NULL, 0);
    long damaged = launch("DAMAGED.BIN", NULL, 0);
    long missing_document = launch("SMOKE.BIN", "MISSING.TXT", 0);
    printf("ParaMac smoke: rejected exits %ld %ld %ld %ld\n",
           missing, document, damaged, missing_document);
    return missing != 1 || document != 1 || damaged != 1 || missing_document != 1;
}
