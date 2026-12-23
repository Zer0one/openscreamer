#include "s4x4_launcher.h"
#include "port.h"
#include <SDL.h>

#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#include <errno.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static char content[4096], runtime[4096];
static int available=-1;

static int locate(const char *directory, const char *binary_directory)
{
    char exe[4096];
    snprintf(exe,sizeof exe,"%s/Screamer4x4_gl.exe",directory);
    FILE *file=fopen(exe,"rb");
    if (!file) return 0;
    CC_SHA256_CTX context;
    CC_SHA256_Init(&context);
    unsigned char buffer[16384],digest[CC_SHA256_DIGEST_LENGTH];
    size_t length;
    while ((length=fread(buffer,1,sizeof buffer,file)))
        CC_SHA256_Update(&context,buffer,(CC_LONG)length);
    int failed=ferror(file);
    fclose(file);
    if (failed) return 0;
    CC_SHA256_Final(digest,&context);
    char hex[65];
    for (unsigned i=0;i<sizeof digest;i++) snprintf(hex+2*i,3,"%02x",digest[i]);
    const char *edition=NULL;
    if (!strcmp(hex,"66a2904c37ae3235bde4406d2f88e2d4b28e6f76be1d0a9f542e934fd4ef775a")) edition="gog";
    if (!strcmp(hex,"274e417f014244a6e4e58b2be2178bdbe656623b24df1f4f7ec15ab20d9c2cbc")) edition="cd";
    if (!edition) return 0;
    snprintf(runtime,sizeof runtime,"%s/../Helpers/Screamer4x4.app/Contents/MacOS/screamer4x4-%s",binary_directory,edition);
    if (access(runtime,X_OK)) return 0;
    return realpath(exe,content)!=NULL;
}

int os_s4x4_available(void)
{
    if (available>=0) return available;
    char executable[4096],base[4096];
    uint32_t capacity=sizeof executable;
    if (_NSGetExecutablePath(executable,&capacity) || !realpath(executable,base)) return 0;
    char *slash=strrchr(base,'/');
    if (!slash) return 0;
    *slash=0;
    const char *configured=getenv("OS_SCREAMER4X4_DATA");
    if (configured && *configured) {
        available=locate(configured,base);
        return available;
    }
    int found=0;
    const char *paths[]={"%s/../../../screamer4x4","%s/../../../screamer4x4-cd",
                         "%s/screamer4x4","%s/screamer4x4-cd"};
    for (size_t i=0;!found && i<sizeof paths/sizeof paths[0];i++) {
        char candidate[4096];
        snprintf(candidate,sizeof candidate,paths[i],base);
        found=locate(candidate,base);
    }
    available=found;
    return found;
}

int os_s4x4_launch(void)
{
    if (!os_s4x4_available()) return -1;
    char log_path[4096];
    snprintf(log_path,sizeof log_path,"%s/screamer4x4.log",os_home_dir());
    FILE *log=fopen(log_path,"w");
    if (!log) return -1;
    pid_t child=fork();
    if (child==0) {
        dup2(fileno(log),STDOUT_FILENO);
        dup2(fileno(log),STDERR_FILENO);
        close(fileno(log));
        execl(runtime,runtime,content,"play",(char *)NULL);
        _exit(127);
    }
    fclose(log);
    if (child<0) return -1;
    int status;
    for (;;) {
        pid_t result=waitpid(child,&status,WNOHANG);
        if (result==child) return WIFEXITED(status)?WEXITSTATUS(status):-1;
        if (result<0 && errno!=EINTR) return -1;
        SDL_PumpEvents();
        SDL_Delay(20);
    }
}
#else
int os_s4x4_available(void) { return 0; }
int os_s4x4_launch(void) { return -1; }
#endif
