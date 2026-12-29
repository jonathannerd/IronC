extern _Thread_local int counter;
extern int ordinary;
int _Thread_local extern *shared_address;
extern _Thread_local unsigned char large[5003];
static _Thread_local int private_value = 23;
int next(void);
int *address(void);
int main(int argc, char **argv) {
    if (argc < 1 || !argv[0] || argv[argc])
        return 1;
    if (counter != 40 || private_value != 23 || address() != &counter)
        return 2;
    if ((unsigned long)large % 16 || large[0] || large[5002])
        return 3;
    if (shared_address != &ordinary || *shared_address != 17)
        return 4;
    large[5002] = 7;
    if (next() != 46 || next() != 48 || *address() != 42 || large[5002] != 7)
        return 5;
    return 0;
}
