#ifndef _IRON_STDARG
#define _IRON_STDARG
typedef struct {
    unsigned gp_offset, fp_offset;
    void *overflow_arg_area, *reg_save_area;
} va_list[1];
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_end(ap) ((void)(ap))
#define va_arg(ap, T) __builtin_va_arg(ap, T)
#define va_copy(dst, src) (*(dst) = *(src))
#endif
