// Single-threaded Linux x86-64 process services.
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

// _start supplies the original environment vector when this object is linked.
char **__iron_environ;
char *getenv(const char *name) {
    if (!*name || strchr(name, '='))
        return NULL;
    size_t len = strlen(name);
    for (char **p = __iron_environ; p && *p; p++)
        if (!strncmp(name, *p, len) && (*p)[len] == '=')
            return *p + len + 1;
    return NULL;
}

// The freestanding environment has no command processor.
int system(const char *command) {
    if (!command)
        return 0;
    errno = ENOSYS;
    return -1;
}

// Kernel rt_sigaction layout, including the userspace return trampoline.
typedef struct {
    _iron_sighandler handler;
    unsigned long flags;
    void (*restorer)(void);
    unsigned long mask;
} Action;

long __iron_sigaction(int, const Action *, Action *);
void __iron_restore(void);
_iron_sighandler signal(int sig, _iron_sighandler handler) {
    if (handler == SIG_ERR) {
        errno = EINVAL;
        return SIG_ERR;
    }
    Action old, action = {handler, 0x14000000UL, __iron_restore, 0}; // SA_RESTART | SA_RESTORER
    long rc = __iron_sigaction(sig, &action, &old);
    if (rc < 0) {
        errno = -rc;
        return SIG_ERR;
    }
    return old.handler;
}
