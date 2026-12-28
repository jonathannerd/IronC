#include <stdio.h>
#include <string.h>
int main(void) {
    char buf[32];
    memset(buf, 0, sizeof buf);
    strcpy(buf, "hello");
    memmove(buf + 2, buf, 6);
    if (strcmp(buf, "hehello")) return 1;
    memmove(buf, buf + 2, 6);
    if (strlen(buf) != 5 || strchr(buf, 'e') != buf + 1 || strrchr(buf, 'l') != buf + 3) return 2;
    if (memcmp(buf, "hello", 6) || strncmp(buf, "help", 3) || strchr(buf, 0) != buf + 5) return 3;
    if (strchr(buf, 'z') || strrchr(buf, 'z')) return 4;
    if (memcmp("\377", "\001", 1) <= 0 || strcmp("\200", "x") <= 0) return 5;
    puts(buf);
    return 0;
}
