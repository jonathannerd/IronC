#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void catch_signal(int n) {
    (void)n;
}

int main(int argc, char **argv) {
    if (argc != 3 || strcmp(argv[1], "space test") || strcmp(argv[2], "42") || argv[argc])
        return 1;
    const char *v = getenv("TEST"), *empty = getenv("EMPTY");
    if (!v || strcmp(v, "left=right") || !empty || *empty || getenv("TE") || getenv("") ||
        getenv("TEST=") || getenv("ABSENT"))
        return 2;
    if (signal(SIGINT, catch_signal) != SIG_DFL || signal(SIGINT, SIG_IGN) != catch_signal ||
        signal(SIGINT, SIG_DFL) != SIG_IGN || signal(SIGTERM, SIG_DFL) != SIG_DFL)
        return 3;
    if (signal(0, catch_signal) != SIG_ERR || errno != EINVAL ||
        signal(SIGTERM, SIG_ERR) != SIG_ERR || errno != EINVAL)
        return 4;
    if (system(NULL) != 0 || system("unused") != -1 || errno != ENOSYS)
        return 5;
    char name[L_tmpnam];
    if (tmpnam(name) != name || !tmpnam(NULL))
        return 6;
    FILE *f = fopen(name, "wx");
    if (!f || fclose(f) || remove(name))
        return 7;
    return 0;
}
