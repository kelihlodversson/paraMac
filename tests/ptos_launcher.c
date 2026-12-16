#include <mint/osbind.h>
#include <stdio.h>

static long launch(char *application)
{
    char *args[] = {"C:\\PARAMAC.ELF", "--headless", "--logtraps",
                    "--logtraps-filter=SysBeep,Delay,ExitToShell", application, NULL};
    char *env[] = {NULL};
    return Pexecve(0, args[0], args, env);
}

int main(void)
{
    puts("ParaMac smoke: BEGIN");
    long smoke = launch("C:\\SMOKE.BIN");
    printf("ParaMac smoke: guest exit %ld\n", smoke);
    if(smoke != 0)
        return 1;

    long missing = launch("MISSING.BIN");
    long document = launch("DOCUMENT.TXT");
    long damaged = launch("DAMAGED.BIN");
    printf("ParaMac smoke: rejected exits %ld %ld %ld\n", missing, document, damaged);
    return missing != 1 || document != 1 || damaged != 1;
}
