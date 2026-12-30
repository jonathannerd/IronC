#include "once.h"
#include "./once.h"

#pragma STDC FP_CONTRACT OFF
int main(void) {
    struct Payload p = {42};
    return p.value;
}
