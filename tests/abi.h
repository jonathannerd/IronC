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
