typedef struct {
    double d;
    int i;
} Mixed;
typedef struct {
    float a, b;
    double c;
} Vec;
typedef struct {
    long x, y, z;
} Triple;
typedef struct {
    long a, b;
} Two;
Mixed adjust(Mixed p, double scale, int inc);
Vec vector(Vec v, float scale);
Triple big(Triple v, int k);
Two reverse(Two v);
double sum(int n, ...);
long overflow(long a, long b, long c, long d, long e, Two v, long k);
double sse(double a, double b, double c, double d, double e, double f, double g, double h,
           double i);
typedef struct {
    unsigned a : 3;
    signed b : 5;
    unsigned c : 9;
    char d;
} Flags;
Flags flip(Flags f);
int records(int count, ...);
typedef struct {
    union {
        long id;
        struct {
            int lo, hi;
        };
    };
    double value;
} Entry;
Entry change(Entry v);
long grid_sum(int rows, int cols, int data[static restrict rows][cols]);
typedef struct {
    long double x;
} Wrapped;
typedef union {
    long double x;
    long n;
} Overlay;
typedef union {
    long double x;
    long words[2];
} PairOverlay;
long double wide(int a, int b, int c, int d, int e, int f, int g, long double x, int h,
                 long double y);
long double varied(int n, ...);
Wrapped wrap(Wrapped v);
Overlay overlay(Overlay v);
PairOverlay pair_overlay(PairOverlay v);
float _Complex complex_narrow(double _Complex x, float _Complex y);
double _Complex complex_sum(int n, ...);
long double _Complex complex_wide(long double _Complex z, int n, ...);
typedef struct {
    long double _Complex z;
} WideComplex;
WideComplex wrapped_complex(WideComplex x);
extern int 变量;
int \u03c0(int \u03bb);
inline int shared_increment(int x) {
    return x + 1;
}
int (*get_increment(void))(int);

typedef struct {
    int a, b;
} AtomPair;
AtomPair change_pair(_Atomic(AtomPair) *shared, AtomPair next);

typedef struct {
    unsigned char a : 3;
    signed short b : 9;
    unsigned long long c : 42;
    unsigned long d : 10;
    double z;
} BitPair;
typedef struct {
    signed long long a : 64;
    unsigned long long b : 64;
    unsigned short c : 16;
} BitStack;
BitPair alter_bits(BitPair value);
BitStack alter_stack(BitStack value);
