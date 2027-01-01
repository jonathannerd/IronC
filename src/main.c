#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#define _POSIX_C_SOURCE 200809L
#include "iron.h"
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

int darwin, verbose, void_return, long_double64, cx16, freestanding, common_symbols;
FILE *out;
char *header_dir = IRON_HEADERS;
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
    assemble(fmt("%s/../runtime/start.s", header_dir), obj);
    return obj;
}

typedef struct {
    int mode, user_only, phony, count, quote[128];
    char *file, *targets[128];
} Dependencies;

static int dependency_option(Dependencies *d, char *a, int *index, int argc, char **argv) {
    if (!strcmp(a, "-M") || !strcmp(a, "-MM") || !strcmp(a, "-MD") || !strcmp(a, "-MMD")) {
        int mode = a[strlen(a) - 1] == 'D' ? 2 : 1;
        if (d->mode && d->mode != mode)
            fail("incompatible dependency modes");
        d->mode = mode;
        d->user_only = a[2] == 'M';
    } else if (!strcmp(a, "-MP"))
        d->phony = 1;
    else if (!strncmp(a, "-MF", 3) || !strncmp(a, "-MT", 3) || !strncmp(a, "-MQ", 3)) {
        char *arg = a + 3;
        if (!*arg) {
            if (*index + 1 == argc)
                fail("missing option argument for %s", a);
            arg = argv[++*index];
        }
        if (!*arg || strchr(arg, '\n') || strchr(arg, '\r'))
            fail("invalid dependency argument");
        if (a[2] == 'F')
            d->file = arg;
        else {
            if (d->count == 128)
                fail("too many dependency targets");
            d->quote[d->count] = a[2] == 'Q';
            d->targets[d->count++] = arg;
        }
    } else
        return 0;
    return 1;
}

static void make_word(FILE *stream, char *word, int target) {
    int slashes = 0;
    for (char *p = word; *p; p++) {
        if (*p == '\n' || *p == '\r')
            fail("newline in dependency path");
        if (*p == '$')
            fputc('$', stream);
        if (*p == ' ' || *p == '\t' || *p == '#' || *p == ':' || (target && *p == '%')) {
            // Preserve any backslashes immediately before this escape.
            for (int i = 0; i <= slashes; i++)
                fputc('\\', stream);
        }
        fputc(*p, stream);
        slashes = *p == '\\' ? slashes + 1 : 0;
    }
    while (slashes--)
        fputc('\\', stream);
}

static void emit_dependencies(FILE *stream, Dependencies *d, Dependency *files, char *target) {
    if (!d->count)
        make_word(stream, target, 1);
    for (int i = 0; i < d->count; i++) {
        if (i)
            fputc(' ', stream);
        if (d->quote[i])
            make_word(stream, d->targets[i], 1);
        else
            fputs(d->targets[i], stream);
    }
    fputc(':', stream);
    for (Dependency *f = files; f; f = f->next) {
        if (d->user_only && f->system)
            continue;
        fputc(' ', stream);
        make_word(stream, f->path, 0);
    }
    fputc('\n', stream);
    if (d->phony)
        for (Dependency *f = files->next; f; f = f->next) {
            if (d->user_only && f->system)
                continue;
            make_word(stream, f->path, 1);
            fputs(":\n", stream);
        }
}

static int same_path(char *a, char *b) {
    if (!strcmp(a, b))
        return 1;
    char *x = realpath(a, NULL);
    if (!x)
        return 0;
    char *y = realpath(b, NULL);
    int same = y && !strcmp(x, y);
    free(x);
    free(y);
    return same;
}

static char *output_name(char *path) {
    // A not-yet-created output has no realpath. Resolve its parent to
    // catch "a.o" and "dir/../a.o" naming the same destination.
    char *slash = strrchr(path, '/');
    char *base = slash ? slash + 1 : path;
    char *dir = slash ? (slash == path ? "/" : slice(path, slash - path)) : ".";
    char *parent = realpath(dir, NULL);
    char *name = fmt("%s/%s", parent ? parent : dir, base);
    free(parent);
    return name;
}

static char *dependency_name(char *dest) {
    char *slash = strrchr(dest, '/');
    char *base = slash ? slash + 1 : dest;
    char *dot = strrchr(base, '.');
    return fmt("%s.d", dot && dot != base ? slice(dest, dot - dest) : dest);
}

// Both files have been fully written and closed before this commit.
// If installing the main result fails, restore the previous dependency
// file. The backup is a unique regular file in the same directory.
static void install_pair(char *obj, char *dest, char *dep, char *path) {
    char *backup = temp(path);
    int saved = rename(path, backup);
#ifdef IRON_COMPILE_ONLY
    int absent = saved == -ENOENT;
#else
    int absent = saved && errno == ENOENT;
#endif
    if (saved && !absent)
        fail("cannot replace %s", path);
    int installed = !rename(dep, path);
    if (installed && !rename(obj, dest))
        return;
    if (!saved) {
        if (rename(backup, path)) {
            // Leave the original in place for recovery.
            ntemp--;
            fail("cannot restore %s, original saved at %s", path, backup);
        }
    } else if (installed && unlink(path))
        fail("cannot remove incomplete output %s", path);
    fail("cannot install %s", installed ? dest : path);
}

int main(int argc, char **argv) {
    atexit(release_arena);
#ifdef __APPLE__
    darwin = 1;
#endif
    atexit(cleanup);
#ifndef IRON_COMPILE_ONLY
    char *resources = getenv("IRONC_RESOURCE_DIR");
    if (resources && *resources)
        header_dir = fmt("%s/include", resources);
#endif
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        puts("IronC 0.1.0-rc.1 (x86-64)");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--help")) {
        puts("Usage: ironc [options] file.c ... [-o output]\n"
             "  -std=c99|c11|c17  -O0  -O1  -Ipath  -Dname=value  -Uname\n"
             "  -E  -S  -c  -fintegrated-as  --verify-each  --optimization-report\n"
             "  --dump-tokens  --dump-ast  --dump-ir  --emit-ssa  --dump-cfg  --dump-asm\n"
             "  --target=x86_64-linux-gnu  --linux-static --ld=path/to/iron-ld");
        return 0;
    }
    Dependencies deps = {0};
    int mode = 0, count = 0, standalone = 0, libm = 0, mac_arch = 0;
    char *ld = NULL;
    int nmac = 0;
    char *mac_link[8];
    char *input[512], *dest = NULL;
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (dependency_option(&deps, a, &i, argc, argv) || pp_option(a, &i, argc, argv))
            continue;
        if (!strcmp(a, "-v"))
            verbose = 1;
        else if (!strncmp(a, "-std=", 5)) {
            const char *name = a + 5;
            if (!strcmp(name, "c99") || !strcmp(name, "iso9899:1999"))
                language_version = C99;
            else if (!strcmp(name, "c11") || !strcmp(name, "iso9899:2011"))
                language_version = C11;
            else if (!strcmp(name, "c17") || !strcmp(name, "c18") ||
                     !strcmp(name, "iso9899:2017") || !strcmp(name, "iso9899:2018"))
                language_version = C17;
            else
                fail("unsupported C standard %s", name);
        } else if (!strcmp(a, "-arch")) {
            if (++i == argc || strcmp(argv[i], "x86_64"))
                fail("only -arch x86_64 is supported");
            mac_arch = 1;
        } else if (!strcmp(a, "-Wl,-search_paths_first") ||
                   !strcmp(a, "-Wl,-headerpad_max_install_names")) {
            if (nmac == 8)
                fail("too many Darwin linker options");
            mac_link[nmac++] = a;
        } else if (!strcmp(a, "--linux-static")) {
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
        else if (!strcmp(a, "--dump-tokens"))
            mode = 8;
        else if (!strcmp(a, "--emit-ssa")) {
            emit_ssa = 1;
            mode = 2;
        } else if (!strcmp(a, "--emit-cfg") || !strcmp(a, "--dump-cfg"))
            mode = 5;
        else if (!strcmp(a, "--emit-ast") || !strcmp(a, "--dump-ast"))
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
        else if (!strcmp(a, "--opt-report") || !strcmp(a, "--optimization-report"))
            report = 1;
        else if (!strcmp(a, "-S") || !strcmp(a, "--dump-asm"))
            mode = 1;
        else if (!strcmp(a, "--emit-ir") || !strcmp(a, "--dump-ir"))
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
    if (deps.mode == 1) {
        if ((mode && mode != 4) || (dest && deps.file))
            fail("incompatible dependency output options");
        mode = 7;
        if (deps.file)
            dest = deps.file;
        if (dest && !strcmp(dest, "-"))
            dest = NULL;
    } else if (deps.mode == 2) {
        if (mode != 1 && mode != 3)
            fail("-MD and -MMD require -c or -S");
        if (deps.file && !strcmp(deps.file, "-"))
            fail("dependency side output requires a file");
    } else if (!deps.mode && (deps.file || deps.count || deps.phony))
        fail("missing dependency generation option");
#ifdef IRON_COMPILE_ONLY
    integrated = 1;
    freestanding = 1;
    if (!mode)
        fail("freestanding build requires a compile-only mode such as -c or -S");
#endif
    if (nmac && (!darwin || mode))
        fail("Darwin linker options require a Darwin link");
    if (mac_arch && !darwin)
        fail("-arch requires the Darwin target");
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
    for (int i = 0; i < nmac; i++)
        link[n++] = mac_link[i];
    char *target = NULL;
    if (mode == 7 || (!dest && (mode == 1 || mode == 3))) {
        char *p = strrchr(input[0], '/');
        p = p ? p + 1 : input[0];
        if (strlen(p) < 3)
            fail("invalid input");
        target = fmt("%s.%s", slice(p, strlen(p) - 2), mode == 1 ? "s" : "o");
    }
    if (!dest && (!mode || mode == 1 || mode == 3))
        dest = mode ? target : "a.out";
    if (dest)
        for (int i = 0; i < count; i++)
            if (same_path(input[i], dest))
                fail("output matches input");
    char *side = NULL;
    if (deps.mode == 2) {
        if (!deps.file)
            deps.file = dependency_name(dest);
        if (same_path(dest, deps.file) || !strcmp(output_name(dest), output_name(deps.file)))
            fail("dependency output matches primary output");
        side = temp(deps.file);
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
        Dependency *files = NULL;
        // Protect forced and nested headers even without a dependency rule.
        Token *tokens = preprocess(file, (dest || deps.mode) ? &files : NULL);
        if (dest)
            for (Dependency *f = files; f; f = f->next)
                if (same_path(dest, f->path) || (side && same_path(deps.file, f->path)))
                    fail("output matches input %s", f->path);
        if (side) {
            FILE *dep = fopen(side, "w");
            if (!dep)
                fail("cannot open dependency output");
            emit_dependencies(dep, &deps, files, dest);
            int failed = ferror(dep);
            if (fclose(dep) || failed)
                fail("dependency write failed");
        }
        out = path ? fopen(path, "w") : stdout;
        if (!out)
            fail("cannot open output");
#ifdef IRON_COMPILE_ONLY
        if (path && setvbuf(out, NULL, _IOFBF, BUFSIZ))
            fail("cannot buffer compiler output");
#endif
        if (mode == 7)
            emit_dependencies(out, &deps, files, target);
        else if (mode == 8) {
            static char *kinds[] = {"end", "identifier", "number", "string",
                                    "character", "punctuator", "header"};
            for (Token *t = tokens; t->kind; t = t->next)
                fprintf(out, "%s:%d:%d\t%s\t%s\n", t->file, t->line, t->col, kinds[t->kind],
                        spelling(t));
        } else if (mode == 4) {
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
    if (side)
        install_pair(final, dest, side, deps.file);
    else if (final && rename(final, dest))
        fail("cannot install %s", dest);
#ifdef IRON_COMPILE_ONLY
    exit(0);
#endif
    return 0;
}
