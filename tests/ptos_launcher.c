#include <mint/osbind.h>
#include <stdio.h>

static long launch(char *application, char *document, char *backend)
{
    char *args[] = {"C:\\paramac-headless.ttp", "--headless", "--logtraps",
                    "--logtraps-filter=SysBeep,Delay,ExitToShell", application, document, NULL, NULL};
    char *env[] = {NULL};
    if(backend) {
        args[4] = backend;
        args[5] = application;
        args[6] = document;
    }
    return Pexecve(0, args[0], args, env);
}

int main(void)
{
    puts("ParaMac smoke: BEGIN");
    long smoke = launch("C:\\toolbox-smoke.bin", NULL, NULL);
    printf("ParaMac smoke: guest exit %ld\n", smoke);
    if(smoke != 0)
        return 1;

#if defined(__m68k__)
    puts("ParaMac smoke: PPC BEGIN");
    long ppc = launch("C:\\ppc.bin", NULL, NULL);
    printf("ParaMac smoke: PPC exit %ld\n", ppc);
    if(ppc != 0)
        return 1;

    puts("ParaMac smoke: EMULATED BEGIN");
    long emulated = launch("C:\\toolbox-smoke.bin", NULL, "--emulate-68k");
    printf("ParaMac smoke: emulated exit %ld\n", emulated);
    if(emulated != 0)
        return 1;
#endif

    long missing = launch("missing.bin", NULL, NULL);
    long document = launch("document.txt", NULL, NULL);
    long damaged = launch("damaged.bin", NULL, NULL);
    long missing_document = launch("toolbox-smoke.bin", "missing.txt", NULL);
    printf("ParaMac smoke: rejected exits %ld %ld %ld %ld\n",
           missing, document, damaged, missing_document);
    return missing != 1 || document != 1 || damaged != 1 || missing_document != 1;
}
