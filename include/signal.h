#ifndef _IRON_SIGNAL
#define _IRON_SIGNAL
typedef int sig_atomic_t;
typedef void (*_iron_sighandler)(int);
#define SIGINT 2
#define SIGTERM 15
#define SIG_DFL ((_iron_sighandler)0)
#define SIG_IGN ((_iron_sighandler)1)
#define SIG_ERR ((_iron_sighandler) - 1)
_iron_sighandler signal(int, _iron_sighandler);
int raise(int);
#endif
