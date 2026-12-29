_Thread_local int counter = 40;
static _Thread_local int private_value = 4;
int ordinary = 17;
_Thread_local int *shared_address = &ordinary;
_Thread_local _Alignas(16) unsigned char large[5003];
int next(void) {
    static int _Thread_local calls;
    calls++;
    counter++;
    return counter + calls + private_value;
}
int *address(void) {
    extern _Thread_local int counter;
    return &counter;
}
