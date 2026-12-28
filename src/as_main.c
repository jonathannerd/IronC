#define _POSIX_C_SOURCE 200809L
#include "iron.h"
#include <unistd.h>
static char *pending;
static void cleanup(void) {
    if(pending) unlink(pending);
}
int main(int argc,char **argv) {
    char *input=NULL,*output="a.o";
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"-o") && i+1<argc) output=argv[++i];
        else if(!input && argv[i][0]!='-') input=argv[i];
        else fail("usage: iron-as input.s [-o output.o]");
    }
    if(!input || !strcmp(input,output)) fail("expected distinct input and output files");
    char *tmp=fmt("%s.XXXXXX",output);
    int fd=mkstemp(tmp);
    if(fd<0) fail("cannot create output file");
    pending=tmp;
    atexit(cleanup);
    close(fd);
    assemble_elf(input,tmp);
    if(rename(tmp,output)) { unlink(tmp); fail("cannot install %s",output); }
    pending=NULL;
    return 0;
}
