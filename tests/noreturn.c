#include <stdnoreturn.h>
#include <stdlib.h>
static void stop(int);
static int dispatch(int k) {
    if (k) {
        stop(k);
        return 8675309;
    }
    return 23;
}
noreturn static void stop(int k) {
    exit(k);
}
int main(void) {
    if (dispatch(0) != 23)
        return 2;
    return dispatch(42);
}
