// Deterministic integer operations use unsigned wraparound. Each iteration
// receives fresh data. The eight sums are checked outside the timed program.
#include <stdio.h>
#include <stdlib.h>

static unsigned next(unsigned *s) {
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}

static unsigned matrix(unsigned *s) {
    unsigned a[32][32], b[32][32], sum = 0;
    for (int i = 0; i < 32; ++i)
        for (int j = 0; j < 32; ++j) {
            a[i][j] = next(s);
            b[i][j] = next(s);
        }
    for (int i = 0; i < 32; ++i)
        for (int j = 0; j < 32; ++j) {
            unsigned dot = 0;
            for (int k = 0; k < 32; ++k)
                dot += a[i][k] * b[k][j];
            sum = sum * 31 + dot;
        }
    return sum;
}

static unsigned sort(unsigned *s) {
    unsigned a[2048], sum = 0;
    for (int i = 0; i < 2048; ++i)
        a[i] = next(s);
    for (int gap = 1024; gap; gap /= 2)
        for (int i = gap; i < 2048; ++i) {
            unsigned x = a[i];
            int j = i;
            while (j >= gap && a[j - gap] > x) {
                a[j] = a[j - gap];
                j -= gap;
            }
            a[j] = x;
        }
    for (int i = 0; i < 2048; ++i)
        sum = sum * 33 + a[i];
    return sum;
}

static unsigned fib(unsigned n) {
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

static unsigned graph(unsigned *s) {
    unsigned edges[2048][3], depth[2048] = {0}, q[2048], sum = 0;
    for (unsigned i = 0; i < 2048; ++i) {
        edges[i][0] = (i + 1) % 2048;
        edges[i][1] = next(s) % 2048;
        edges[i][2] = next(s) % 2048;
    }
    q[0] = next(s) % 2048;
    depth[q[0]] = 1;
    unsigned end = 1;
    for (unsigned i = 0; i < end; ++i) {
        unsigned v = q[i];
        sum = sum * 31 + v * depth[v];
        for (int j = 0; j < 3; ++j) {
            unsigned w = edges[v][j];
            if (!depth[w]) {
                depth[w] = depth[v] + 1;
                q[end++] = w;
            }
        }
    }
    return sum;
}

static unsigned hash(unsigned *s) {
    char word[256];
    unsigned h = 2166136261u;
    for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 255; ++j)
            word[j] = 'a' + next(s) % 26;
        word[255] = 0;
        for (char *p = word; *p; ++p)
            h = (h ^ (unsigned)*p) * 16777619u;
    }
    return h;
}

static unsigned heap(unsigned *s) {
    struct Node {
        unsigned n;
        struct Node *next;
    } *head = NULL;
    for (int i = 0; i < 4096; ++i) {
        struct Node *p = malloc(sizeof *p);
        if (!p)
            exit(2);
        p->n = next(s);
        p->next = head;
        head = p;
    }
    unsigned sum = 0;
    while (head) {
        struct Node *p = head;
        sum = sum * 31 + p->n;
        head = p->next;
        free(p);
    }
    return sum;
}

static unsigned squares(unsigned *s) {
    double sum = 0;
    for (int i = 0; i < 65536; ++i) {
        double x = (next(s) % 1024) * 0.125;
        sum += x * x;
    }
    return (unsigned)sum;
}

static unsigned runs(unsigned *s) {
    unsigned char data[16384], encoded[32768];
    int n = 0;
    for (int i = 0; i < 16384; ++i)
        data[i] = next(s) % 3;
    for (int i = 0; i < 16384;) {
        int j = i + 1;
        while (j < 16384 && j - i < 255 && data[i] == data[j])
            ++j;
        encoded[n++] = j - i;
        encoded[n++] = data[i];
        i = j;
    }
    unsigned checksum = n;
    int pos = 0;
    for (int i = 0; i < n; i += 2)
        for (int j = 0; j < encoded[i]; ++j) {
            if (pos == 16384 || data[pos++] != encoded[i + 1])
                exit(3);
            checksum = checksum * 33 + encoded[i + 1];
        }
    if (pos != 16384)
        exit(4);
    return checksum;
}

int main(int argc, char **argv) {
    if (argc != 3)
        return 1;
    unsigned state = atoi(argv[1]), sums[8] = {0};
    int count = atoi(argv[2]);
    for (int i = 0; i < count; ++i) {
        sums[0] += matrix(&state);
        sums[1] += sort(&state);
        sums[2] += fib(21 + next(&state) % 4);
        sums[3] += graph(&state);
        sums[4] += hash(&state);
        sums[5] += heap(&state);
        sums[6] += squares(&state);
        sums[7] += runs(&state);
    }
    for (int i = 0; i < 8; ++i)
        printf("%u\n", sums[i]);
    return 0;
}
