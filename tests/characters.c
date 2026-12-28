#include <uchar.h>
#include <wchar.h>

#define PREFIX(p, s) p##s
#define L 7
#if L'\u03bb' != 955 || U'\U0001f642' != 0x1f642 || L != 7
#error character in conditional
#endif

static wchar_t wide[] = {"π" L"\U0001f642" "\n"};
static char16_t middle[] = u"X🙂" "\u03bb";
static char32_t full[] = PREFIX(U, "A\0\U0001f642");
static unsigned char bytes[] = u8"π\u03bb🙂";
static const char16_t *ptr = &u"λ🙂"[1];
_Static_assert(sizeof(L"A") == 8, "wide " "width");
_Static_assert(sizeof(u"🙂") == 6, "surrogate pair");
_Static_assert(sizeof(U"🙂") == 8, "UTF-32");
_Static_assert(sizeof(u8"🙂") == 5, "UTF-8");
_Static_assert(_Generic(u'\u20ac', char16_t:1, default:0), "char16_t");
_Static_assert(_Generic(U'X', char32_t:1, default:0), "char32_t");
int main(void) {
    wchar_t a[2] = L"λπ";
    char16_t b[5] = u"\x1234" u"\101";
    struct Pair { unsigned x; char32_t t[3]; } e = { 9, U"λπ" };
    if (sizeof wide != 16 || wide[0] != 0x3c0 || wide[1] != 0x1f642 ||
        wide[2] != L'\n' || wide[3] || L != 7)
        return 1;
    if (sizeof middle != 10 || middle[0] != 'X' || middle[1] != 0xd83d ||
        middle[2] != 0xde42 || middle[3] != u'λ' || middle[4])
        return 2;
    if (sizeof full != 16 || full[1] || full[2] != U'🙂' || full[3])
        return 3;
    if (sizeof bytes != 9 || bytes[0] != 0xcf || bytes[3] != 0xbb ||
        bytes[4] != 0xf0 || bytes[7] != 0x82 || bytes[8])
        return 4;
    if (ptr[0] != 0xd83d || ptr[1] != 0xde42 || ptr[2])
        return 5;
    if (a[1] != L'π' || a[0] != L'\u03bb' || b[0] != 0x1234 ||
        b[1] != 'A' || b[2] || b[4])
        return 6;
    if (e.x != 9 || e.t[1] != U'π' || e.t[2] || '\xff' != -1 || '\377' != -1)
        return 7;
    if (wcslen(wide) != 3 || wcscmp(wide,L"π🙂\n") || wcscmp(L"λ",L"π") >= 0)
        return 8;
    int values[] = { "Hello"[3], L"X"[0] };
    if (values[0] != 'l' || values[1] != 'X')
        return 9;
    return 0;
}
