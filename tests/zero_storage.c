// Both endpoints straddle page boundaries. Use a data relocation to
// reach the last byte and keep thread storage in the same object.
_Alignas(16) unsigned char storage[8388611];
unsigned char *end = storage + 8388610;
_Thread_local int thread = 6;
static unsigned long zeros[1025] = {0};
int main(void) {
    if ((unsigned long)storage % 16 || thread != 6 || end != storage + 8388610)
        return 1;
    for (unsigned long i = 0; i < sizeof storage; i += 4096)
        if (storage[i])
            return 2;
    if (*end || zeros[0] || zeros[1024])
        return 3;
    *end = 36;
    zeros[1024] = thread;
    return storage[8388610] + zeros[1024];
}
