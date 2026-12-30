#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#define _POSIX_C_SOURCE 200809L
#include "iron.h"
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

int darwin, verbose, void_return, long_double64, cx16, freestanding, common_symbols;
FILE *out;
static char *temps[1024];
static int ntemp, integrated;
static char *output_dir;

static void cleanup(void) {
    if (out && out != stdout)
        fclose(out);
    while (ntemp)
        unlink(temps[--ntemp]);
    if (output_dir)
        rmdir(output_dir);
}

static char *temp(char *base) {
    if (ntemp == 1024)
        fail("too many files");
    char *p = fmt("%s.XXXXXX", base);
    int fd = mkstemp(p);
    if (fd < 0)
        fail("cannot create temporary file for %s", base);
    close(fd);
    temps[ntemp++] = p;
    return p;
}

static void run(char **args) {
    if (verbose) {
        for (int i = 0; args[i]; i++)
            fprintf(stderr, " %s", args[i]);
        fprintf(stderr, "\n");
    }
#ifdef IRON_COMPILE_ONLY
    fail("this freestanding build cannot start external tools");
#else
    int pid = fork();
    if (pid < 0)
        fail("fork failed");
    if (!pid) {
        execvp(args[0], args);
        _exit(127);
    }
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            fail("waitpid failed");
    if (status != 0)
        fail("%s failed (wait status %d)", args[0], status);
#endif
}

static int prefix(char **av) {
#ifdef __APPLE__
    av[0] = "clang";
    if (darwin) {
        av[1] = "-arch";
        av[2] = "x86_64";
        return 3;
    }
    av[1] = "--target=x86_64-linux-gnu";
    return 2;
#else
    av[0] = "cc";
    return 1;
#endif
}

static void assemble(char *path, char *obj) {
    if (integrated) {
        if (verbose)
            fprintf(stderr, " iron-as %s -o %s\n", path, obj);
        assemble_object(path, obj, darwin);
        return;
    }
    char *av[16];
    int j = prefix(av);
    av[j++] = "-x";
    av[j++] = "assembler";
    av[j++] = "-c";
    av[j++] = path;
    av[j++] = "-o";
    av[j++] = obj;
    av[j] = NULL;
    run(av);
}

// Share the same entry code with the freestanding bootstrap.
static char *startup(void) {
    char *obj = temp("/tmp/ironc");
    assemble(IRON_HEADERS "/../runtime/start.s", obj);
    return obj;
}

int main(int argc, char **argv) {
    atexit(release_arena);
#ifdef __APPLE__
    darwin = 1;
#endif
    atexit(cleanup);
    int mode = 0, count = 0, standalone = 0, libm = 0;
    char *ld = NULL;
    char *input[512], *dest = NULL;
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (!strcmp(a, "-v"))
            verbose = 1;
        else if (!strcmp(a, "--linux-static")) {
            standalone = 1;
            freestanding = 1;
            darwin = 0;
        } else if (!strncmp(a, "--ld=", 5) && a[5])
            ld = a + 5;
        else if (!strcmp(a, "-fintegrated-as"))
            integrated = 1;
        else if (!strcmp(a, "-fcommon"))
            common_symbols = 1;
        else if (!strcmp(a, "-fno-common"))
            common_symbols = 0;
        else if (!strcmp(a, "-ffreestanding"))
            freestanding = 1;
        else if (!strcmp(a, "-E"))
            mode = 4;
        else if (a[0] == '-' && (a[1] == 'I' || a[1] == 'D')) {
            if (!a[2] && i + 1 == argc)
                fail("missing option argument");
            option(a, a[2] ? a + 2 : argv[++i]);
        } else if (!strcmp(a, "--emit-ssa")) {
            emit_ssa = 1;
            mode = 2;
        } else if (!strcmp(a, "--emit-cfg"))
            mode = 5;
        else if (!strcmp(a, "--emit-ast"))
            mode = 6;
        else if (!strcmp(a, "-lm"))
            libm = 1;
        else if (!strcmp(a, "-mlong-double-64"))
            long_double64 = 1;
        else if (!strcmp(a, "-mcx16"))
            cx16 = 1;
        else if (!strcmp(a, "-mno-cx16"))
            cx16 = 0;
        else if (!strcmp(a, "-fvoid-return"))
            void_return = 1;
        else if (!strcmp(a, "-O0"))
            opt = 0;
        else if (!strcmp(a, "-O1"))
            opt = 1;
        else if (!strcmp(a, "--verify-each"))
            verify_each = 1;
        else if (!strcmp(a, "--opt-report"))
            report = 1;
        else if (!strcmp(a, "-S"))
            mode = 1;
        else if (!strcmp(a, "--emit-ir"))
            mode = 2;
        else if (!strcmp(a, "-c"))
            mode = 3;
        else if (!strcmp(a, "--target=x86_64-linux-gnu"))
            darwin = 0;
        else if (!strcmp(a, "-o") && i + 1 < argc)
            dest = argv[++i];
        else if (*a == '-')
            fail("unknown or incomplete option %s", a);
        else if (count < 500)
            input[count++] = a;
        else
            fail("too many inputs");
    }
#ifdef IRON_COMPILE_ONLY
    integrated = 1;
    freestanding = 1;
    if (!mode)
        fail("freestanding build requires a compile-only mode such as -c or -S");
#endif
    if (common_symbols && darwin)
        fail("-fcommon requires ELF output");
    if (libm && (mode || standalone))
        fail("-lm requires a hosted link");
    if (!count || (mode && count != 1))
        fail("expected input .c files (one for compile-only modes)");
    if (emit_ssa && mode != 2)
        fail("incompatible output modes");
    if (emit_ssa)
        opt = 1;
    char *link[520];
    if ((standalone && mode) || (ld && !standalone))
        fail("--ld requires --linux-static linking");
    if (integrated && mode && mode != 3 && verbose)
        fprintf(stderr, "stopping before integrated assembly\n");
    int n = 0;
    if (standalone) {
        link[n++] = ld ? ld : "ld.lld";
        link[n++] = "-m";
        link[n++] = "elf_x86_64";
        link[n++] = "-static";
        link[n++] = "-e";
        link[n++] = "_start";
        link[n++] = startup();
    } else
        n = prefix(link);
    if (!dest && (!mode || mode == 3 || mode == 1)) {
        dest = "a.out";
        if (mode) {
            char *p = strrchr(input[0], '/');
            p = p ? p + 1 : input[0];
            if (strlen(p) < 3)
                fail("invalid input");
            dest = fmt("%s.%s", slice(p, strlen(p) - 2), mode == 1 ? "s" : "o");
        }
    }
    for (int i = 0; i < count; i++) {
        if (dest) {
            char *a = realpath(input[i], NULL), *b = realpath(dest, NULL);
            if (!strcmp(input[i], dest) || (a && b && !strcmp(a, b)))
                fail("output matches input");
            free(a);
            free(b);
        }
    }
    char *final = NULL;
    if (dest) {
        char *slash = strrchr(dest, '/');
        char *dir = slash ? slice(dest, slash - dest) : ".";
        output_dir = mkdtemp(fmt("%s/.ironc.XXXXXX", dir));
        if (!output_dir)
            fail("cannot create output directory for %s", dest);
        // Mach-O link UUIDs depend on the basename. Keep it stable.
        final = fmt("%s/output", output_dir);
        temps[ntemp++] = final;
    }
    for (int i = 0; i < count; i++) {
        char *file = input[i], *ext = strrchr(file, '.');
        if (!mode && ext && (!strcmp(ext, ".o") || !strcmp(ext, ".a"))) {
            link[n++] = *file == '/' ? file : fmt("./%s", file);
            continue;
        }
        if (!ext || strcmp(ext, ".c"))
            fail("expected .c, .o or .a file: %s", file);
        char *path = mode && mode != 3 ? final : temp("/tmp/ironc");
        char *obj = mode ? final : temp("/tmp/ironc");
        // Temporary names and linker arguments must outlive all units.
        ArenaMark unit;
        mark_arena(&unit);
        Token *tokens = preprocess(file);
        out = path ? fopen(path, "w") : stdout;
        if (!out)
            fail("cannot open output");
#ifdef IRON_COMPILE_ONLY
        if (path && setvbuf(out, NULL, _IOFBF, BUFSIZ))
            fail("cannot buffer compiler output");
#endif
        if (mode == 4) {
            for (Token *t = tokens; t->kind; t = t->next)
                fprintf(out, "%s%s", t == tokens ? "" : t->bol ? "\n" : " ", spelling(t));
            fprintf(out, "\n");
        } else {
            Function *fn = parse(tokens);
            lower(fn);
            optimize(fn);
            if (mode != 6)
                fn = retain_definitions(fn);
            if (mode == 2)
                dump(fn);
            else if (mode == 5)
                dump_cfg(fn);
            else if (mode == 6)
                dump_ast(fn);
            else
                assembly(fn);
        }
        int failed = ferror(out);
        if (path && fclose(out))
            failed = 1;
        out = NULL;
        if (failed)
            fail("output write failed");
        // Only the two paths cross the assembly boundary. Reclaim tokens,
        // trees, IR and optimizer data before allocating the object image.
        rewind_arena(&unit);
        if (!mode || mode == 3) {
            assemble(path, obj);
            link[n++] = obj;
            rewind_arena(&unit);
        }
    }
    if (!mode) {
#ifdef __APPLE__
        if (!darwin && !standalone)
            fail("Linux linking requires a Linux toolchain; use -c for ELF");
#endif
        if (libm)
            link[n++] = "-lm";
        link[n++] = "-o";
        link[n++] = final;
        link[n] = NULL;
        run(link);
    }
    if (final && rename(final, dest))
        fail("cannot install %s", dest);
#ifdef IRON_COMPILE_ONLY
    exit(0);
#endif
    return 0;
}
