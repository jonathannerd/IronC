#include <time.h>
#include "files.h"
#include <wchar.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

// Small Linux implementation for regular files. Reads use a one-page buffer.
// Raw syscall wrappers return negative errors, checked here before conversion.
long __iron_random(void *, size_t, unsigned);
long __iron_mkdir(char *, int);
long __iron_readlink(const char *, char *, size_t);

// Only streams with pending output potential belong in this list.
// Output is unbuffered by default, including the standard streams.
static FILE *buffered;
static size_t write_bytes(FILE *f, const unsigned char *src, size_t n) {
    size_t done = 0;
    while (done < n) {
        long result = write(f->fd, src + done, n - done);
        if (result <= 0) {
            f->failed = 1;
            break;
        }
        done += result;
    }
    return done;
}
int fflush(FILE *f) {
    if (!f) {
        int status = 0;
        for (FILE *p = buffered; p; p = p->next)
            if (fflush(p))
                status = EOF;
        return status;
    }
    if (!f->used)
        return 0;
    size_t done = write_bytes(f, f->buffer, f->used);
    f->used -= done;
    if (f->used) {
        memmove(f->buffer, f->buffer + done, f->used);
        return EOF;
    }
    return 0;
}
void __iron_flush_streams(void) {
    fflush(NULL);
}
static void unregister_file(FILE *f) {
    if (!f->buffer)
        return;
    if (f->writable) {
        FILE **p = &buffered;
        while (*p && *p != f)
            p = &(*p)->next;
        if (*p)
            *p = f->next;
    }
    f->buffer = NULL;
    f->capacity = f->used = 0;
    f->next = NULL;
}
int setvbuf(FILE *f, char *buf, int mode, size_t n) {
    if ((mode != _IOFBF && mode != _IOLBF && mode != _IONBF) ||
        (mode != _IONBF && (n > LONG_MAX || (buf && !n))) || f->start != f->end || f->pushed ||
        fflush(f))
        return -1;
    unregister_file(f);
    f->mode = mode;
    if (mode != _IONBF) {
        f->buffer = buf ? (unsigned char *)buf : f->input;
        f->capacity = !buf && (!n || n > sizeof f->input) ? sizeof f->input : n;
        if (f->writable) {
            f->next = buffered;
            buffered = f;
        }
    }
    return 0;
}
void setbuf(FILE *f, char *buf) {
    setvbuf(f, buf, buf ? _IOFBF : _IONBF, BUFSIZ);
}

static int open_flags(const char *mode) {
    char access = *mode++;
    if (access != 'r' && access != 'w' && access != 'a')
        return -1;
    int update = 0, binary = 0, exclusive = 0;
    for (; *mode; ++mode) {
        if (*mode == '+' && !update)
            update = 1;
        else if (*mode == 'b' && !binary)
            binary = 1;
        else if (*mode == 'x' && access == 'w' && !mode[1])
            exclusive = 1;
        else
            return -1;
    }
    int flags = update ? O_RDWR : access == 'r' ? O_RDONLY : O_WRONLY;
    if (access == 'a')
        flags |= O_CREAT | O_APPEND;
    if (access == 'w')
        flags |= O_CREAT | O_TRUNC;
    return flags | (exclusive ? O_EXCL : 0);
}
static FILE *stream(int fd, int flags) {
    FILE *f = calloc(1, sizeof(FILE));
    if (f) {
        f->fd = fd;
        f->writable = (flags & (O_WRONLY | O_RDWR)) != 0;
        f->append = (flags & O_APPEND) != 0;
    }
    return f;
}
FILE *fopen(const char *path, const char *mode) {
    int flags = open_flags(mode);
    if (flags < 0) {
        errno = EINVAL;
        return NULL;
    }
    int fd = open(path, flags, 0666);
    if (fd < 0) {
        errno = -fd;
        return NULL;
    }
    FILE *f = stream(fd, flags);
    if (!f)
        close(fd);
    return f;
}
FILE *freopen(const char *path, const char *mode, FILE *f) {
    fflush(f);
    unregister_file(f);
    close(f->fd);
    int standard = f == stdin || f == stdout || f == stderr;
    FILE *opened = path ? fopen(path, mode) : NULL;
    if (!opened) {
        if (standard) {
            f->fd = -1;
            f->failed = 1;
        } else
            free(f);
        return NULL;
    }
    *f = *opened;
    free(opened);
    return f;
}
int fclose(FILE *f) {
    int failed = fflush(f);
    unregister_file(f);
    int rc = close(f->fd);
    if (f != stdin && f != stdout && f != stderr)
        free(f);
    return failed || rc < 0 ? EOF : 0;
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
// Orientation belongs to the stream, independent of positioning and EOF.
// freopen replaces the entire FILE with a newly opened, unoriented stream.
int fwide(FILE *f, int mode) {
    if (!f->orientation)
        f->orientation = (mode > 0) - (mode < 0);
    return f->orientation;
}
static size_t read_items(void *ptr, size_t size, size_t n, FILE *f) {
    if (!size || !n || n > SIZE_MAX / size)
        return 0;
    size_t done = 0, left = size * n;
    char *dst = ptr;
    unsigned char *buffer = f->buffer ? f->buffer : f->input;
    size_t capacity = f->mode == _IONBF ? 0 : f->buffer ? f->capacity : sizeof f->input;
    if (f->pushed) {
        dst[done++] = f->pushed - 1;
        f->pushed = 0;
        left--;
    }
    while (left) {
        size_t pending = f->end - f->start;
        if (pending) {
            size_t take = left < pending ? left : pending;
            memcpy(dst + done, buffer + f->start, take);
            f->start += take;
            left -= take;
            done += take;
            continue;
        }
        if (f->mode == _IONBF || f->mode == _IOLBF)
            for (FILE *p = buffered; p; p = p->next)
                if (p->mode == _IOLBF && p->used)
                    fflush(p);
        int small = left < capacity;
        long got = small ? read(f->fd, buffer, capacity) : read(f->fd, dst + done, left);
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
size_t fread(void *ptr, size_t size, size_t n, FILE *f) {
    return fwide(f, -1) < 0 ? read_items(ptr, size, n, f) : 0;
}
static int push_byte(int c, FILE *f) {
    if (c == EOF || f->pushed)
        return EOF;
    // Zero denotes an empty slot, leaving all 256 byte values usable.
    f->pushed = 1 + (unsigned char)c;
    f->eof = 0;
    return (unsigned char)c;
}
int ungetc(int c, FILE *f) {
    return fwide(f, -1) < 0 ? push_byte(c, f) : EOF;
}
static int read_byte(FILE *f) {
    if (!f->pushed && f->start < f->end)
        return (f->buffer ? f->buffer : f->input)[f->start++];
    unsigned char c;
    return read_items(&c, 1, 1, f) == 1 ? c : EOF;
}
int fgetc(FILE *f) {
    return fwide(f, -1) < 0 ? read_byte(f) : EOF;
}
int getc(FILE *f) {
    return fgetc(f);
}
int getchar(void) {
    return fgetc(stdin);
}
char *fgets(char *buf, int n, FILE *f) {
    if (fwide(f, -1) > 0 || n <= 0)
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
size_t __iron_write_items(const void *ptr, size_t size, size_t n, FILE *f) {
    if (!size || !n || n > SIZE_MAX / size)
        return 0;
    if (!f->writable) {
        f->failed = 1;
        return 0;
    }
    const unsigned char *src = ptr;
    // The kernel enforces O_APPEND on actual writes. Account for a
    // pending buffered append in ftell even after an intervening seek.
    if (f->append && f->buffer && !f->used)
        lseek(f->fd, 0, SEEK_END);
    size_t bytes = size * n, done = 0;
    if (!f->buffer)
        return write_bytes(f, src, bytes) / size;
    while (done < bytes) {
        size_t remaining = bytes - done;
        if (f->mode != _IOLBF && !f->used && remaining >= f->capacity) {
            done += write_bytes(f, src + done, remaining);
            break;
        }
        size_t space = f->capacity - f->used;
        size_t take = remaining < space ? remaining : space;
        // Never write a partial line past the last newline just because
        // the caller supplied a large block in one fwrite.
        const unsigned char *newline = f->mode == _IOLBF ? memchr(src + done, '\n', take) : NULL;
        if (newline)
            take = newline - (src + done) + 1;
        memcpy(f->buffer + f->used, src + done, take);
        f->used += take;
        if ((newline || f->used == f->capacity) && fflush(f))
            break;
        done += take;
    }
    return done / size;
}
size_t fwrite(const void *ptr, size_t size, size_t n, FILE *f) {
    return fwide(f, -1) < 0 ? __iron_write_items(ptr, size, n, f) : 0;
}
int fputc(int c, FILE *f) {
    unsigned char ch = c;
    return fwrite(&ch, 1, 1, f) == 1 ? ch : EOF;
}
int putc(int c, FILE *f) {
    return fputc(c, f);
}
int fputs(const char *text, FILE *f) {
    size_t len = strlen(text);
    return fwrite(text, 1, len, f) == len ? 0 : EOF;
}
// The C locale maps each encodable wide character to exactly one byte.
// Reuse buffering and pushback below the orientation checks, so a saved
// position counts the same bytes as the underlying file descriptor.
static wint_t wide_error(FILE *f) {
    f->failed = 1;
    errno = EILSEQ;
    return WEOF;
}
wint_t fgetwc(FILE *f) {
    if (fwide(f, 1) < 0)
        return WEOF;
    int c = read_byte(f);
    if (c == EOF)
        return WEOF;
    wint_t wc = btowc(c);
    return wc == WEOF ? wide_error(f) : wc;
}
wint_t getwc(FILE *f) {
    return fgetwc(f);
}
wint_t getwchar(void) {
    return fgetwc(stdin);
}
wint_t ungetwc(wint_t c, FILE *f) {
    if (fwide(f, 1) < 0 || c == WEOF)
        return WEOF;
    return push_byte(wctob(c), f) == EOF ? WEOF : c;
}
wchar_t *fgetws(wchar_t *dst, int n, FILE *f) {
    if (fwide(f, 1) < 0 || n <= 0)
        return NULL;
    int i = 0;
    while (i + 1 < n) {
        wint_t c = fgetwc(f);
        if (c == WEOF) {
            if (!i || f->failed)
                return NULL;
            break;
        }
        dst[i++] = c;
        if (c == '\n')
            break;
    }
    dst[i] = 0;
    return dst;
}
wint_t fputwc(wchar_t c, FILE *f) {
    if (fwide(f, 1) < 0)
        return WEOF;
    int byte = wctob(c);
    if (byte == EOF)
        return wide_error(f);
    unsigned char ch = byte;
    return __iron_write_items(&ch, 1, 1, f) == 1 ? (wint_t)c : WEOF;
}
wint_t putwc(wchar_t c, FILE *f) {
    return fputwc(c, f);
}
wint_t putwchar(wchar_t c) {
    return fputwc(c, stdout);
}
int fputws(const wchar_t *s, FILE *f) {
    if (fwide(f, 1) < 0)
        return -1;
    for (; *s; s++)
        if (fputwc(*s, f) == WEOF)
            return -1;
    return 0;
}
static long unread(FILE *f) {
    return f->end - f->start + (f->pushed != 0);
}
long ftell(FILE *f) {
    long value = lseek(f->fd, 0, SEEK_CUR);
    if (value < 0 || value > LONG_MAX - (long)f->used)
        return -1;
    return value + (long)f->used - unread(f);
}
int fseek(FILE *f, long offset, int whence) {
    if (fflush(f))
        return -1;
    if (whence == SEEK_CUR) {
        if (offset < LONG_MIN + unread(f))
            return -1;
        offset -= unread(f);
    }
    if (lseek(f->fd, offset, whence) < 0)
        return -1;
    f->start = f->end = f->pushed = f->eof = 0;
    return 0;
}
int fgetpos(FILE *f, fpos_t *pos) {
    long offset = ftell(f);
    if (offset < 0)
        return -1;
    pos->offset = offset;
    pos->state = 0;
    return 0;
}
int fsetpos(FILE *f, const fpos_t *pos) {
    return fseek(f, pos->offset, SEEK_SET);
}
void rewind(FILE *f) {
    fseek(f, 0, SEEK_SET);
    clearerr(f);
}

int remove(const char *path) {
    int rc = unlink(path);
    if (rc == -21) // Linux EISDIR
        rc = rmdir(path);
    if (rc < 0)
        errno = -rc;
    return rc < 0 ? -1 : 0;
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
    int flags = open_flags(mode);
    // Changing an existing descriptor's append flag requires fcntl.
    if (fd < 0 || flags < 0 || (flags & (O_APPEND | O_EXCL)))
        return NULL;
    return stream(fd, flags);
}
// C17 tmpnam returns an unreserved path. Use tmpfile or mkstemp when
// the caller needs to keep exclusive ownership after this call.
char *tmpnam(char *buffer) {
    static char internal[L_tmpnam];
    char name[] = "/tmp/iron.XXXXXX";
    int fd = mkstemp(name);
    if (fd < 0)
        return NULL;
    int rc = unlink(name);
    if (close(fd) < 0 || rc < 0)
        return NULL;
    return strcpy(buffer ? buffer : internal, name);
}
FILE *tmpfile(void) {
    char name[] = "/tmp/iron.XXXXXX";
    int fd = mkstemp(name);
    if (fd < 0)
        return NULL;
    // Remove the directory entry immediately. The descriptor owns the
    // file until the last close, including abnormal process termination.
    int rc = unlink(name);
    if (rc < 0) {
        close(fd);
        errno = -rc;
        return NULL;
    }
    FILE *f = fdopen(fd, "w+b");
    if (!f)
        close(fd);
    return f;
}

long __iron_clock_gettime(int id, long *stamp);
int timespec_get(struct timespec *result, int base) {
    long stamp[2];
    if (base != TIME_UTC || __iron_clock_gettime(0, stamp))
        return 0;
    result->tv_sec = stamp[0];
    result->tv_nsec = stamp[1];
    return TIME_UTC;
}
time_t time(time_t *dst) {
    long stamp[2];
    time_t result = __iron_clock_gettime(0, stamp) ? -1 : stamp[0];
    if (dst)
        *dst = result;
    return result;
}
clock_t clock(void) {
    long stamp[2];
    if (__iron_clock_gettime(2, stamp))
        return -1;
    return (unsigned long)stamp[0] * CLOCKS_PER_SEC + stamp[1] / 1000;
}
double difftime(time_t end, time_t start) {
    return (double)end - (double)start;
}
