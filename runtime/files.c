#include "files.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>

// Small Linux implementation for regular files. Reads use a one-page buffer.
// Raw syscall wrappers return negative errors, checked here before conversion.
long __iron_random(void *, size_t, unsigned);
long __iron_mkdir(char *, int);
long __iron_readlink(const char *, char *, size_t);

FILE *fopen(const char *path, const char *mode) {
    int flags;
    if (!strcmp(mode, "rb") || !strcmp(mode, "r"))
        flags = O_RDONLY;
    else if (!strcmp(mode, "wb") || !strcmp(mode, "w"))
        flags = O_WRONLY | O_CREAT | O_TRUNC;
    else
        return NULL;
    int fd = open(path, flags, 0666);
    if (fd < 0)
        return NULL;
    FILE *f = calloc(1, sizeof(FILE));
    if (!f) {
        close(fd);
        return NULL;
    }
    f->fd = fd;
    return f;
}
int fclose(FILE *f) {
    int rc = close(f->fd);
    if (f != stdin && f != stdout && f != stderr)
        free(f);
    return rc < 0 ? EOF : 0;
}
int ferror(FILE *f) {
    return f->failed;
}
int feof(FILE *f) {
    return f->eof;
}
void clearerr(FILE *f) {
    f->failed = 0;
    f->eof = 0;
}
int fileno(FILE *f) {
    return f->fd;
}
size_t fread(void *ptr, size_t size, size_t n, FILE *f) {
    if (!size || !n || n > SIZE_MAX / size)
        return 0;
    size_t done = 0, left = size * n;
    char *dst = ptr;
    while (left) {
        size_t pending = f->end - f->start;
        if (pending) {
            size_t take = left < pending ? left : pending;
            memcpy(dst + done, f->input + f->start, take);
            f->start += take;
            left -= take;
            done += take;
            continue;
        }
        int small = left < sizeof f->input;
        long got = small ? read(f->fd, f->input, sizeof f->input) : read(f->fd, dst + done, left);
        if (got <= 0) {
            if (got < 0)
                f->failed = 1;
            else
                f->eof = 1;
            break;
        }
        if (small) {
            f->start = 0;
            f->end = got;
        } else {
            done += got;
            left -= got;
        }
    }
    return done / size;
}
int fgetc(FILE *f) {
    if (f->start < f->end)
        return f->input[f->start++];
    unsigned char c;
    return fread(&c, 1, 1, f) == 1 ? c : EOF;
}
char *fgets(char *buf, int n, FILE *f) {
    if (n <= 0)
        return NULL;
    int i = 0;
    while (i + 1 < n) {
        int c = fgetc(f);
        if (c == EOF) {
            if (!i || f->failed)
                return NULL;
            break;
        }
        buf[i++] = c;
        if (c == '\n')
            break;
    }
    buf[i] = 0;
    return buf;
}
size_t fwrite(const void *ptr, size_t size, size_t n, FILE *f) {
    if (!size || !n || n > SIZE_MAX / size)
        return 0;
    const char *src = ptr;
    size_t done = 0;
    while (done < size * n) {
        long written = write(f->fd, src + done, size * n - done);
        if (written <= 0) {
            f->failed = 1;
            break;
        }
        done += written;
    }
    return done / size;
}
int fputc(int c, FILE *f) {
    unsigned char ch = c;
    return fwrite(&ch, 1, 1, f) == 1 ? ch : EOF;
}
int fputs(const char *text, FILE *f) {
    size_t len = strlen(text);
    return fwrite(text, 1, len, f) == len ? 0 : EOF;
}
long ftell(FILE *f) {
    long value = lseek(f->fd, 0, SEEK_CUR);
    return value < 0 ? -1 : value - (f->end - f->start);
}
int fseek(FILE *f, long offset, int whence) {
    if (whence == SEEK_CUR)
        offset -= f->end - f->start;
    if (lseek(f->fd, offset, whence) < 0)
        return -1;
    f->start = f->end = f->eof = 0;
    return 0;
}
void rewind(FILE *f) {
    fseek(f, 0, SEEK_SET);
    clearerr(f);
}

static int temporary(char *path, int dir) {
    size_t len = strlen(path);
    if (len < 6 || strcmp(path + len - 6, "XXXXXX"))
        return -1;
    for (int j = 0; j < 64; j++) {
        unsigned char bytes[6];
        if (__iron_random(bytes, 6, 0) != 6)
            return -1;
        for (int i = 0; i < 6; i++)
            path[len - 6 + i] =
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[bytes[i] % 62];
        int r = dir ? __iron_mkdir(path, 0700) : open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
        if (r != -17)
            return r;
    }
    return -1;
}
int mkstemp(char *path) {
    return temporary(path, 0);
}
char *mkdtemp(char *path) {
    return temporary(path, 1) < 0 ? NULL : path;
}
char *realpath(const char *path, char *buffer) {
    int fd = open(path, 0x200000, 0); // Linux O_PATH
    if (fd < 0)
        return NULL;
    char name[64];
    snprintf(name, sizeof name, "/proc/self/fd/%d", fd);
    char *out = buffer ? buffer : malloc(4096);
    long n = out ? __iron_readlink(name, out, 4095) : -1;
    close(fd);
    if (n < 0 || n >= 4095) {
        if (!buffer)
            free(out);
        return NULL;
    }
    out[n] = 0;
    return out;
}
FILE *fdopen(int fd, const char *mode) {
    if (fd < 0 ||
        (strcmp(mode, "wb") && strcmp(mode, "w") && strcmp(mode, "rb") && strcmp(mode, "r")))
        return NULL;
    FILE *f = calloc(1, sizeof(FILE));
    if (f)
        f->fd = fd;
    return f;
}
