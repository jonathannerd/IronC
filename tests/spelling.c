??=include <string.h>
%:include <iso646.h>
%:define JOIN(a,b) a %:%: b
%:define AS_STRING(x) %:x
%:define TWICE(x) ((x) + (x))
??=define SUM(x,y) ((x) ??/
    + (y))
%:if SUM(20, 22) != 42
%:error spliced macro
%:endif
int main(void) <%
    int values<:2:> = ??< 7, 18 ??>;
    int JOIN(co,unt) = TWICE(values??(0??));
    int spl??/
it = SUM(count, values<:1:>);
    // Spliced comment ??/
    return 1;
    if (split != 32 ??!??! (0x2 ??' 3) != 1 ??!??! ??-0 != -1) return 2;
    if (strcmp(AS_STRING(<: %: :> <% %> %:%:), "<: %: :> <% %> %:%:")) return 3;
    if (strcmp(AS_STRING(??( ??)), "[ ]")) return 4;
    if (strcmp("a??/nb", "a\nb")) return 5;
    int bits = 0;
    bits or_eq 7;
    bits xor_eq 1;
    bits and_eq 3;
    if (not (bits == 2 and (bits bitand 1) == 0) or (bits bitor 1) not_eq 3) return 6;
    if ((compl bits xor bits) not_eq -1) return 7;
    return values JOIN(<,:) 1 JOIN(:,>) != 18;
%>
