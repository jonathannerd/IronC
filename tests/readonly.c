#include <stddef.h>
#ifdef COUNT
#include <stdio.h>
#endif
char writable[] = "RW-marker";
const char *literal = "RO-marker" + 1;
const wchar_t *wide = L"\x1234\x5678";
#ifdef WITH_TLS
_Thread_local int initialized = 1;
_Thread_local int cleared;
int empty;
#endif
int main(void) {
    writable[0] = '!';
    if (writable[0] != '!' || literal[-1] != 'R' || literal[0] != 'O' || wide[1] != 0x5678 ||
        __func__[0] != 'm')
        return 1;
#ifdef WITH_TLS
    if (cleared || empty || initialized != 1)
        return 2;
#endif
#ifdef COUNT
    char text[8];
    int count = -1;
    if (snprintf(text, sizeof text, "abc%n", &count) != 3 || count != 3)
        return 3;
#endif
    return 42;
}
