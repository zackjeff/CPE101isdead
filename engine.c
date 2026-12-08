/* Learning Level Ordering Engine - Mastering C   (engine v4)
 * One C source, two targets:
 *   native : gcc -O2 -Wall -o engine engine.c && ./engine <seed> <track> <tier> [topic]
 *            track 0 = theory, 1 = coding, 2 = coding + solution; topic 0 = all, 1..8 = module; tier 0..5 = Basic..Expert++ ; no arguments = level table
 *   wasm   : zig cc -target wasm32-freestanding -nostdlib -Wl,--no-entry -Wl,--export=gen
 *            -Wl,--export=meta -o engine.wasm engine.c      (embedded in index.html)
 * Every question is built from random parameters. The correct answers, and the expected output of
 * every coding test, are computed by this code, so no two attempts are ever the same. Output: JSON. */
#include <stdarg.h>
#ifndef __wasm__
#include <stdio.h>
#include <stdlib.h>
#endif

static unsigned long long S;                       /* xorshift64 state */
static unsigned nx(void) { S ^= S << 13; S ^= S >> 7; S ^= S << 17; return (unsigned)(S >> 16); }
static int rnd(int a, int b) { return a + (int)(nx() % (unsigned)(b - a + 1)); }

static char OUT[1 << 20], Q[3072], CODE[1024], SOL[6144], I[1536], O[1536], TI[6][1536], TO[6][1536];
static int on, nt;

static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void cp(char *d, const char *s) { while ((*d++ = *s++)) {} }
static void put(const char *s) { while (*s && on < (int)sizeof OUT - 2) OUT[on++] = *s++; OUT[on] = 0; }
static void putj(const char *s) {                  /* JSON string */
    put("\"");
    for (; *s; s++) {
        char b[3] = {*s, 0, 0};
        if (*s == '"' || *s == '\\') { b[0] = '\\'; b[1] = *s; }
        else if (*s == '\n') { b[0] = '\\'; b[1] = 'n'; }
        put(b);
    }
    put("\"");
}
static void sf(char *d, const char *f, ...) {      /* tiny printf: %d %s %% */
    va_list ap; va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { *d++ = *f; continue; }
        f++;
        if (*f == 'd') {
            int v = va_arg(ap, int); char t[12]; int n = 0; unsigned u = v < 0 ? -(unsigned)v : (unsigned)v;
            if (v < 0) *d++ = '-';
            do t[n++] = (char)('0' + u % 10); while (u /= 10);
            while (n) *d++ = t[--n];
        } else if (*f == 's') { const char *s = va_arg(ap, const char *); while (*s) *d++ = *s++; }
        else *d++ = '%';
    }
    *d = 0; va_end(ap);
}
#define AP(d, ...) sf((d) + len(d), __VA_ARGS__)

/* ---------- theory: each template writes a snippet into c and returns the value it prints ---------- */
static int t_arith(char *c, int v) { int a = rnd(2, 9 + v), b = rnd(2, 9), d = rnd(2, 5);
    sf(c, "int a = %d, b = %d, c = %d;\nprintf(\"%%d\", a + b * c - a %% c);", a, b, d); return a + b * d - a % d; }
static int t_size(char *c, int v) { static const char *N_[] = {"char", "short", "int", "long", "double", "float"}; static const int Z[] = {1, 2, 4, 8, 8, 4};
    int x = rnd(0, 5), y = rnd(0, 5), k = rnd(2, 4 + v);
    sf(c, "/* 64-bit Linux */\nprintf(\"%%d\", (int)(sizeof(%s) + %d * sizeof(%s)));", N_[x], k, N_[y]); return Z[x] + k * Z[y]; }
static int t_wrap(char *c, int v) { int a = rnd(200, 250), b = rnd(10, 60 + v);
    sf(c, "unsigned char x = %d;\nx += %d;\nprintf(\"%%d\", x);", a, b); return (unsigned char)(a + b); }
static int t_loop(char *c, int v) { int a = rnd(1, 5), s = rnd(2, 4), b = a + s * rnd(3, 6 + v / 2), t = 0;
    sf(c, "int s = 0;\nfor (int i = %d; i <= %d; i += %d)\n    s += i;\nprintf(\"%%d\", s);", a, b, s); for (int i = a; i <= b; i += s) t += i; return t; }
static int t_inc(char *c, int v) { int a = rnd(2, 9 + v), b = rnd(2, 9);
    sf(c, "int a = %d, b = %d;\nint r = a++ + ++b;\nprintf(\"%%d\", r * 10 + a);", a, b); return (a + b + 1) * 10 + a + 1; }
static int t_while(char *c, int v) { int n = rnd(20, 200 + 40 * v), k = 0, m = n;
    sf(c, "int n = %d, k = 0;\nwhile (n > 1) {\n    n /= 2;\n    k++;\n}\nprintf(\"%%d\", k);", n); while (m > 1) { m /= 2; k++; } return k; }
static int t_arr(char *c, int v) { int a[5], i, j; for (i = 0; i < 5; i++) a[i] = rnd(1, 9 + v); i = rnd(0, 4); j = rnd(0, 4);
    sf(c, "int a[] = {%d, %d, %d, %d, %d};\nprintf(\"%%d\", a[%d] * 2 + a[%d]);", a[0], a[1], a[2], a[3], a[4], i, j); return a[i] * 2 + a[j]; }
static int t_ptrf(char *c, int v) { int a = rnd(2, 9 + v), b = rnd(2, 9), k = rnd(2, 5);
    sf(c, "void f(int x, int *y) {\n    x += %d;\n    *y += %d;\n}\n\nint a = %d, b = %d;\nf(a, &b);\nprintf(\"%%d\", a * 100 + b);", k, k, a, b); return a * 100 + b + k; }
static int t_rec(char *c, int v) { int n = rnd(3, 6 + v / 3), k = rnd(1, 3), t = k;
    sf(c, "int f(int n) {\n    if (n <= 1) return %d;\n    return n + f(n - 1);\n}\n\nprintf(\"%%d\", f(%d));", k, n); for (int i = 2; i <= n; i++) t += i; return t; }
static int t_str(char *c, int v) { static const char *W[] = {"compiler", "pointer", "buffer", "linker", "syntax", "integer", "function", "variable"};
    const char *w = W[rnd(0, 7)]; int k = rnd(0, 5);
    sf(c, "char s[] = \"%s\";\nprintf(\"%%d\", (int)strlen(s) + (s[%d] - 'a'));", w, k); return len(w) + (w[k] - 'a'); }
static int t_parith(char *c, int v) { int a[6], i, s = rnd(1, 2), k = rnd(0, 2); for (i = 0; i < 6; i++) a[i] = rnd(1, 20 + v);
    sf(c, "int a[] = {%d, %d, %d, %d, %d, %d};\nint *p = a + %d;\np++;\nprintf(\"%%d\", *(p + %d) - p[-1]);", a[0], a[1], a[2], a[3], a[4], a[5], s, k); return a[s + 1 + k] - a[s]; }
static int t_struct(char *c, int v) { static const char *N_[] = {"char", "short", "int", "double"}; static const int Z[] = {1, 2, 4, 8};
    int i, m, off = 0, mx = 1; sf(c, "/* 64-bit Linux */\nstruct S {\n");
    for (i = 0; i < 4; i++) { m = rnd(0, 3); AP(c, "    %s f%d;\n", N_[m], i); off = (off + Z[m] - 1) / Z[m] * Z[m] + Z[m]; if (Z[m] > mx) mx = Z[m]; }
    AP(c, "};\nprintf(\"%%d\", (int)sizeof(struct S));"); return (off + mx - 1) / mx * mx; }
static int t_static(char *c, int v) { int k = rnd(2, 5), n = rnd(3, 5 + v / 4), s = 0, t = 0;
    sf(c, "int next(void) {\n    static int n = 0;\n    n += %d;\n    return n;\n}\n\nint r = 0;\nfor (int i = 0; i < %d; i++)\n    r += next();\nprintf(\"%%d\", r);", k, n); for (int i = 0; i < n; i++) { s += k; t += s; } return t; }
static int t_decay(char *c, int v) { int n = rnd(3, 12 + v);
    sf(c, "/* 64-bit Linux */\nint a[%d];\nint *p = a;\nprintf(\"%%d\", (int)(sizeof(a) + sizeof(p)));", n); return 4 * n + 8; }
static int t_bits(char *c, int v) { int a = rnd(5, 60 + 8 * v), b = rnd(5, 60 + 8 * v), k = rnd(1, 3);
    sf(c, "unsigned a = %d, b = %d;\nprintf(\"%%u\", ((a ^ b) & (a | b)) >> %d);", a, b, k); return ((a ^ b) & (a | b)) >> k; }
static int t_macro(char *c, int v) { int a = rnd(2, 6 + v / 3), b = rnd(1, 5);
    sf(c, "#define SQ(x) x * x\nint a = %d, b = %d;\nprintf(\"%%d\", SQ(a + b));", a, b); return a + b * a + b; }
static int t_gcd(char *c, int v) { int g = rnd(2, 9), a = g * rnd(2, 8 + v), b = g * rnd(2, 8 + v), x = a, y = b;
    sf(c, "int f(int a, int b) {\n    return b ? f(b, a %% b) : a;\n}\n\nprintf(\"%%d\", f(%d, %d));", a, b); while (y) { int t = x % y; x = y; y = t; } return x; }
static int t_fptr(char *c, int v) { int a = rnd(2, 9 + v), b = rnd(2, 9), i = rnd(0, 2);
    sf(c, "int add(int x, int y) { return x + y; }\nint mul(int x, int y) { return x * y; }\nint sub(int x, int y) { return x - y; }\n\nint (*op[])(int, int) = {add, mul, sub};\nprintf(\"%%d\", op[%d](%d, %d));", i, a, b); return i == 0 ? a + b : i == 1 ? a * b : a - b; }
static int t_sign(char *c, int v) { int a = rnd(-9, 9); unsigned b = (unsigned)rnd(1, 9);
    sf(c, "int a = %d;\nunsigned b = %d;\nprintf(\"%%d\", (a < b) * 10 + (a > b) * 2 + (a == b));", a, (int)b); return (a < b) * 10 + (a > b) * 2 + (a == b); }
static int t_comma(char *c, int v) { int a = rnd(2, 9 + v), b = rnd(2, 9);
    sf(c, "int a = %d, b = %d;\nint x = (a++, b += a, a * b);\nprintf(\"%%d\", x + a);", a, b); return (a + 1) * (b + a + 1) + a + 1; }
static int t_low(char *c, int v) { int x = rnd(12, 200 + 80 * v); sf(c, "int x = %d;\nprintf(\"%%d\", x & -x);", x); return x & -x; }

static int t_switch(char *c, int v) { int x = rnd(1, 4), r = 0;
    sf(c, "int x = %d, r = 0;\nswitch (x) {\n    case 1: r += 1;\n    case 2: r += 10;\n    case 3: r += 100; break;\n    default: r += 1000;\n}\nprintf(\"%%d\", r);", x);
    switch (x) { case 1: r += 1; case 2: r += 10; case 3: r += 100; break; default: r += 1000; } return r; }
static int t_acount(char *c, int v) { int n = rnd(5, 9), x = rnd(1, 9 + v), y = rnd(1, 9 + v);
    sf(c, "int a[%d] = {%d, %d};\nprintf(\"%%d\", a[1] + a[%d] + (int)(sizeof(a) / sizeof(a[0])));", n, x, y, n - 1); return y + n; }
static int t_scount(char *c, int v) { static const char *W[] = {"banana", "mississippi", "programming", "recursion", "assembly", "elephant", "pointer", "committee"};
    const char *w = W[rnd(0, 7)]; char t[2] = {w[rnd(0, len(w) - 1)], 0}; int i, n = 0; for (i = 0; w[i]; i++) n += w[i] == t[0];
    sf(c, "char s[] = \"%s\";\nint c = 0;\nfor (int i = 0; s[i]; i++)\n    if (s[i] == '%s')\n        c++;\nprintf(\"%%d\", c);", w, t); return n; }
static int t_sdiff(char *c, int v) { static const char *W[] = {"compiler", "pointer", "buffer", "linker", "syntax", "integer", "function", "variable"};
    const char *w = W[rnd(0, 7)]; int a = rnd(0, 5), b = rnd(0, 5); while (b == a) b = rnd(0, 5);
    sf(c, "char s[] = \"%s\";\nprintf(\"%%d\", s[%d] - s[%d]);", w, a, b); return w[a] - w[b]; }
static int t_union(char *c, int v) { static const char *N_[] = {"char", "short", "int", "double"}; static const int Z[] = {1, 2, 4, 8};
    int i, m, mx = 1; sf(c, "/* 64-bit Linux */\nunion U {\n");
    for (i = 0; i < 3; i++) { m = rnd(0, 3); AP(c, "    %s f%d;\n", N_[m], i); if (Z[m] > mx) mx = Z[m]; }
    AP(c, "};\nprintf(\"%%d\", (int)sizeof(union U));"); return mx; }

/* ---------- coding: a template states a task, builds 3 tests with a reference solution,
 * and writes that solution (as readable C) into c; the Battle AI types it out ---------- */
static void add(void) { cp(TI[nt], I); cp(TO[nt], O); nt++; }
#define HD "#include <stdio.h>\n\nint main(void) {\n"
#define TL "    return 0;\n}\n"
static int k_form(char *c, int v) { int k = rnd(2, 9), s = rnd(1, 9);
    sf(Q, "Read two integers a and b. Print the value of a * %d + b - %d.", k, s);
    for (int t = 0; t < 3; t++) { int a = rnd(-20, 40 + 5 * v), b = rnd(-20, 40); sf(I, "%d %d\n", a, b); sf(O, "%d\n", a * k + b - s); add(); }
    sf(c, HD "    int a, b;\n    scanf(\"%%d %%d\", &a, &b);\n    printf(\"%%d\\n\", a * %d + b - %d);\n" TL, k, s); return 0; }
static int k_divmod(char *c, int v) { int k = rnd(2, 9);
    sf(Q, "Read an integer n. Print n / %d and n %% %d, separated by a space (C integer division and remainder).", k, k);
    for (int t = 0; t < 3; t++) { int n = rnd(-60 - 10 * v, 90 + 10 * v); sf(I, "%d\n", n); sf(O, "%d %d\n", n / k, n % k); add(); }
    sf(c, HD "    int n;\n    scanf(\"%%d\", &n);\n    printf(\"%%d %%d\\n\", n / %d, n %% %d);\n" TL, k, k); return 0; }
static int k_digit(char *c, int v) { sf(Q, "Read a positive integer n. Print the sum of its decimal digits.");
    for (int t = 0; t < 3; t++) { int n = rnd(10, 999 + 900 * v), x = n, s = 0; while (x) { s += x % 10; x /= 10; } sf(I, "%d\n", n); sf(O, "%d\n", s); add(); }
    sf(c, HD "    int n, s = 0;\n    scanf(\"%%d\", &n);\n    while (n > 0) {\n        s += n %% 10;\n        n /= 10;\n    }\n    printf(\"%%d\\n\", s);\n" TL); return 0; }
static int k_mult(char *c, int v) { int k = rnd(2, 9);
    sf(Q, "Read an integer n. Print the sum of all multiples of %d from 1 to n (inclusive).", k);
    for (int t = 0; t < 3; t++) { int n = rnd(k, 50 + 30 * v), s = 0; for (int i = k; i <= n; i += k) s += i; sf(I, "%d\n", n); sf(O, "%d\n", s); add(); }
    sf(c, HD "    int n, i, s = 0;\n    scanf(\"%%d\", &n);\n    for (i = %d; i <= n; i += %d)\n        s += i;\n    printf(\"%%d\\n\", s);\n" TL, k, k); return 0; }
static int k_pop(char *c, int v) { sf(Q, "Read a non-negative integer n. Print how many 1 bits its binary form contains.");
    for (int t = 0; t < 3; t++) { int n = t == 2 ? 0 : rnd(1, 200 + 300 * v), x = n, k = 0; while (x) { k += x & 1; x >>= 1; } sf(I, "%d\n", n); sf(O, "%d\n", k); add(); }
    sf(c, HD "    int n, c = 0;\n    scanf(\"%%d\", &n);\n    while (n > 0) {\n        c += n & 1;\n        n >>= 1;\n    }\n    printf(\"%%d\\n\", c);\n" TL); return 0; }
static int k_count(char *c, int v) { int k = rnd(2, 7);
    sf(Q, "Read n, then n integers. Print how many of them are divisible by %d.", k);
    for (int t = 0; t < 3; t++) { int n = rnd(3, 6 + v), m = 0; sf(I, "%d\n", n);
        for (int i = 0; i < n; i++) { int x = rnd(-30, 90); AP(I, "%d ", x); m += x % k == 0; }
        AP(I, "\n"); sf(O, "%d\n", m); add(); }
    sf(c, HD "    int n, i, x, c = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++) {\n        scanf(\"%%d\", &x);\n        if (x %% %d == 0)\n            c++;\n    }\n    printf(\"%%d\\n\", c);\n" TL, k); return 0; }
static int k_vow(char *c, int v) { static const char *W[] = {"compiler", "pointer", "buffer", "linker", "syntax", "integer", "function", "variable", "operator", "recursion", "algorithm", "assembly"};
    sf(Q, "Read one lowercase word. Print how many of its letters are vowels (a, e, i, o, u).");
    for (int t = 0; t < 3; t++) { const char *w = W[rnd(0, 11)]; int n = 0;
        for (const char *p = w; *p; p++) n += *p == 'a' || *p == 'e' || *p == 'i' || *p == 'o' || *p == 'u';
        sf(I, "%s\n", w); sf(O, "%d\n", n); add(); }
    sf(c, HD "    char w[100];\n    int i, c = 0;\n    scanf(\"%%s\", w);\n    for (i = 0; w[i]; i++) {\n        char h = w[i];\n        if (h == 'a' || h == 'e' || h == 'i' || h == 'o' || h == 'u')\n            c++;\n    }\n    printf(\"%%d\\n\", c);\n" TL); return 0; }
static int k_kth(char *c, int v) { int k = rnd(1, 3);
    sf(Q, "Read n, then n integers. If they were sorted in ascending order, print number %d (counting from 1).", k);
    for (int t = 0; t < 3; t++) { int n = rnd(4, 7 + v), a[32]; sf(I, "%d\n", n);
        for (int i = 0; i < n; i++) { a[i] = rnd(-50, 99); AP(I, "%d ", a[i]); }
        AP(I, "\n");
        for (int i = 1; i < n; i++) { int x = a[i], j = i - 1; while (j >= 0 && a[j] > x) { a[j + 1] = a[j]; j--; } a[j + 1] = x; }
        sf(O, "%d\n", a[k - 1]); add(); }
    sf(c, HD "    int n, a[64], i, j, t;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &a[i]);\n    for (i = 0; i < n; i++)\n        for (j = i + 1; j < n; j++)\n            if (a[j] < a[i]) {\n                t = a[i];\n                a[i] = a[j];\n                a[j] = t;\n            }\n    printf(\"%%d\\n\", a[%d - 1]);\n" TL, k); return 0; }
static int k_seq(char *c, int v) { int a = rnd(1, 5), b = rnd(1, 5), k3 = rnd(2, 4), m = rnd(50, 99) + 100 * (v > 5);
    sf(Q, "A sequence has a(1) = %d, a(2) = %d and a(k) = (a(k-1) * %d + a(k-2)) mod %d for k >= 3. Read n and print a(n).", a, b, k3, m);
    for (int t = 0; t < 3; t++) { int n = rnd(1, 8 + 2 * v), p = a, q = b, r = a; if (n == 2) r = b;
        for (int k = 3; k <= n; k++) { r = (q * k3 + p) % m; p = q; q = r; }
        sf(I, "%d\n", n); sf(O, "%d\n", r); add(); }
    sf(c, HD "    int n, k, p = %d, q = %d, r = %d;\n    scanf(\"%%d\", &n);\n    if (n == 2)\n        r = q;\n    for (k = 3; k <= n; k++) {\n        r = (q * %d + p) %% %d;\n        p = q;\n        q = r;\n    }\n    printf(\"%%d\\n\", r);\n" TL, a, b, a, k3, m); return 0; }
static int k_run(char *c, int v) { sf(Q, "Read n, then n integers. Print the length of the longest strictly increasing run of consecutive numbers.");
    for (int t = 0; t < 3; t++) { int n = rnd(5, 8 + v), best = 1, cur = 1, prev = 0; sf(I, "%d\n", n);
        for (int i = 0; i < n; i++) { int x = rnd(0, 9); AP(I, "%d ", x); if (i && x > prev) cur++; else cur = 1; if (cur > best) best = cur; prev = x; }
        AP(I, "\n"); sf(O, "%d\n", best); add(); }
    sf(c, HD "    int n, i, x, prev = 0, cur = 1, best = 1;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++) {\n        scanf(\"%%d\", &x);\n        if (i > 0 && x > prev)\n            cur++;\n        else\n            cur = 1;\n        if (cur > best)\n            best = cur;\n        prev = x;\n    }\n    printf(\"%%d\\n\", best);\n" TL); return 0; }
static int k_brk(char *c, int v) {
    sf(Q, "Read a string made only of the characters ( ) [ ]. Print YES if the brackets are correctly nested and balanced, otherwise print NO.");
    for (int t = 0; t < 3; t++) {
        char s[48], st[48]; int n = 0, sp = 0, ok = 1, L = rnd(2, 6 + v / 2);
        if (t == 0) for (int i = 0; i < L; i++) s[n++] = "()[]"[rnd(0, 3)];
        else {
            for (int i = 0; i < L; i++) {
                if (sp && rnd(0, 2) == 0) s[n++] = st[--sp] == '(' ? ')' : ']';
                else { st[sp] = rnd(0, 1) ? '(' : '['; s[n++] = st[sp++]; }
            }
            while (sp) s[n++] = st[--sp] == '(' ? ')' : ']';
            if (t == 2) s[0] = s[0] == '(' ? '[' : '(';
        }
        s[n] = 0; sp = 0;
        for (int i = 0; s[i] && ok; i++) {
            if (s[i] == '(' || s[i] == '[') st[sp++] = s[i];
            else if (!sp || st[--sp] != (s[i] == ')' ? '(' : '[')) ok = 0;
        }
        if (sp) ok = 0;
        sf(I, "%s\n", s); sf(O, "%s\n", ok ? "YES" : "NO"); add();
    }
    sf(c, HD "    char s[64], st[64];\n    int i, sp = 0, ok = 1;\n    scanf(\"%%s\", s);\n    for (i = 0; s[i] && ok; i++) {\n        char c = s[i];\n        if (c == '(' || c == '[')\n            st[sp++] = c;\n        else if (sp == 0)\n            ok = 0;\n        else {\n            char o = st[--sp];\n            if ((c == ')' && o != '(') || (c == ']' && o != '['))\n                ok = 0;\n        }\n    }\n    if (sp)\n        ok = 0;\n    printf(\"%%s\\n\", ok ? \"YES\" : \"NO\");\n" TL); return 0; }
static int k_gcd(char *c, int v) { sf(Q, "Read two positive integers a and b. Print their greatest common divisor and their least common multiple, separated by a space.");
    for (int t = 0; t < 3; t++) { int a = rnd(2, 40 + 8 * v), b = rnd(2, 40 + 8 * v), x = a, y = b; while (y) { int r = x % y; x = y; y = r; }
        sf(I, "%d %d\n", a, b); sf(O, "%d %d\n", x, a / x * b); add(); }
    sf(c, HD "    int a, b, x, y, t;\n    scanf(\"%%d %%d\", &a, &b);\n    x = a;\n    y = b;\n    while (y) {\n        t = x %% y;\n        x = y;\n        y = t;\n    }\n    printf(\"%%d %%d\\n\", x, a / x * b);\n" TL); return 0; }
static int k_bitk(char *c, int v) { sf(Q, "Read two integers n and k (k >= 0). Print the value, 0 or 1, of bit k of n, where bit 0 is the lowest bit.");
    for (int t = 0; t < 3; t++) { int n = rnd(0, 255 + 200 * v), k = rnd(0, 7 + v / 2); sf(I, "%d %d\n", n, k); sf(O, "%d\n", (n >> k) & 1); add(); }
    sf(c, HD "    int n, k;\n    scanf(\"%%d %%d\", &n, &k);\n    printf(\"%%d\\n\", (n >> k) & 1);\n" TL); return 0; }

/* ---------- curriculum-style problems: story statements, input/output specs, boundary-focused tests ---------- */
#define INC "#include <stdio.h>\n\n"
#define INC2 "#include <stdio.h>\n#include <string.h>\n\n"
#define MAIN "int main(void) {\n"
static void arr(char *d, const int *a, int n) { for (int i = 0; i < n; i++) AP(d, i ? " %d" : "%d", a[i]); }
static int wins(char b[3][4], char ch) { int i;
    for (i = 0; i < 3; i++) { if (b[i][0] == ch && b[i][1] == ch && b[i][2] == ch) return 1; if (b[0][i] == ch && b[1][i] == ch && b[2][i] == ch) return 1; }
    return b[1][1] == ch && ((b[0][0] == ch && b[2][2] == ch) || (b[0][2] == ch && b[2][0] == ch)); }

static int k_grade(char *c, int v) { int a = rnd(78, 90), b = a - 10, e = a - 20, d = a - 30;
    sf(Q, "The Academic Office grades every exam score from 0 to 100 with these rules: A for %d to 100, B for %d to %d, C for %d to %d, D for %d to %d, and F for anything below %d.\n\nRead one integer score. If it lies outside 0..100 print INVALID, otherwise print the grade letter.\n\nInput: one integer.\nOutput: A, B, C, D, F or INVALID.\nChallenge: be exactly right at every boundary.", a, b, a - 1, e, b - 1, d, e - 1, d);
    int s[5] = {a, a - 1, d, d - 1, rnd(0, 1) ? 101 + rnd(0, 20) : -rnd(1, 20)};
    for (int t = 0; t < 5; t++) { int x = s[t]; sf(I, "%d\n", x); sf(O, "%s\n", x < 0 || x > 100 ? "INVALID" : x >= a ? "A" : x >= b ? "B" : x >= e ? "C" : x >= d ? "D" : "F"); add(); }
    sf(c, HD "    int s;\n    scanf(\"%%d\", &s);\n    if (s < 0 || s > 100)\n        printf(\"INVALID\\n\");\n    else if (s >= %d)\n        printf(\"A\\n\");\n    else if (s >= %d)\n        printf(\"B\\n\");\n    else if (s >= %d)\n        printf(\"C\\n\");\n    else if (s >= %d)\n        printf(\"D\\n\");\n    else\n        printf(\"F\\n\");\n" TL, a, b, e, d); return 0; }
static int k_bill(char *c, int v) { int b1 = rnd(1, 3) * 50, b2 = rnd(1, 3) * 50, r1 = rnd(2, 4), r2 = r1 + rnd(1, 2), r3 = r2 + rnd(1, 3), fee = rnd(1, 5) * 10;
    sf(Q, "Lumina City charges electricity progressively: the first %d units cost %d per unit, the next %d units cost %d per unit, and every unit above that costs %d per unit. A service fee of %d is added to every bill, even when no electricity is used.\n\nRead the number of units a household used and print its total bill as an integer.\n\nInput: one integer units (0 to 1000).\nOutput: the total bill.\nChallenge: charge each block at its own rate; never apply one rate to all units.", b1, r1, b2, r2, r3, fee);
    int u[5] = {0, b1, b1 + 1, b1 + b2, b1 + b2 + rnd(1, 300)};
    for (int t = 0; t < 5; t++) { int x = u[t], bill = x <= b1 ? x * r1 : x <= b1 + b2 ? b1 * r1 + (x - b1) * r2 : b1 * r1 + b2 * r2 + (x - b1 - b2) * r3; sf(I, "%d\n", x); sf(O, "%d\n", bill + fee); add(); }
    sf(c, HD "    int u, bill;\n    scanf(\"%%d\", &u);\n    if (u <= %d)\n        bill = u * %d;\n    else if (u <= %d)\n        bill = %d * %d + (u - %d) * %d;\n    else\n        bill = %d * %d + %d * %d + (u - %d) * %d;\n    printf(\"%%d\\n\", bill + %d);\n" TL, b1, r1, b1 + b2, b1, r1, b1, r2, b1, r1, b2, r2, b1 + b2, r3, fee); return 0; }
static int k_tri(char *c, int v) { int k = rnd(1, 6), T[5][3] = {{1, 2, 3 + rnd(0, 2)}, {k + 3, k + 3, k + 3}, {k + 4, k + 4, 2 * k + 3}, {3 * k, 4 * k, 5 * k}, {k + 5, k + 6, k + 8}};
    sf(Q, "A geometry app must decide what three side lengths describe. Read three positive integers a, b and c.\n\nIf they cannot form a triangle (the two shorter sides must add up to MORE than the longest side) print INVALID. Otherwise print EQUILATERAL, ISOSCELES or SCALENE according to the sides and, if the triangle also contains a right angle, add a space and the word RIGHT.\n\nInput: three integers.\nOutput: INVALID, or the type optionally followed by RIGHT.\nChallenge: reject invalid triangles before classifying.");
    for (int t = 0; t < 5; t++) { int *s = T[t], u[3], i, j, tmp;
        for (i = 2; i > 0; i--) { j = rnd(0, i); tmp = s[i]; s[i] = s[j]; s[j] = tmp; }
        sf(I, "%d %d %d\n", s[0], s[1], s[2]);
        for (i = 0; i < 3; i++) u[i] = s[i];
        for (i = 0; i < 2; i++) for (j = 0; j < 2 - i; j++) if (u[j] > u[j + 1]) { tmp = u[j]; u[j] = u[j + 1]; u[j + 1] = tmp; }
        if (u[0] + u[1] <= u[2]) sf(O, "INVALID\n");
        else sf(O, "%s%s\n", u[0] == u[2] ? "EQUILATERAL" : u[0] == u[1] || u[1] == u[2] ? "ISOSCELES" : "SCALENE", u[0] * u[0] + u[1] * u[1] == u[2] * u[2] ? " RIGHT" : "");
        add(); }
    sf(c, HD "    int a, b, c, t;\n    scanf(\"%%d %%d %%d\", &a, &b, &c);\n    if (a > b) { t = a; a = b; b = t; }\n    if (b > c) { t = b; b = c; c = t; }\n    if (a > b) { t = a; a = b; b = t; }\n    if (a + b <= c)\n        printf(\"INVALID\\n\");\n    else {\n        if (a == c)\n            printf(\"EQUILATERAL\");\n        else if (a == b || b == c)\n            printf(\"ISOSCELES\");\n        else\n            printf(\"SCALENE\");\n        if (a * a + b * b == c * c)\n            printf(\" RIGHT\");\n        printf(\"\\n\");\n    }\n" TL); return 0; }
static int k_atm(char *c, int v) { static const int M[] = {50, 100, 200, 500}; int m = M[rnd(0, 3)];
    sf(Q, "An ATM only dispenses a positive multiple of %d. It starts with the customer's balance and then serves requests one by one. For each requested amount print: INVALID if the amount is not positive; MULTIPLE if it is not a multiple of %d; INSUFFICIENT if it is larger than the balance; otherwise withdraw it and print OK followed by a space and the new balance. The checks are made in exactly this order, and a failed request never changes the balance.\n\nInput: the starting balance, the number of requests n, then the n amounts.\nOutput: one line per request.\nChallenge: give every kind of failure its own message.", m, m);
    for (int t = 0; t < 5; t++) { int bal = m * rnd(4, 14), n = 6, req[6], i; sf(I, "%d %d\n", bal, n);
        for (i = 0; i < n; i++) { int ty = rnd(0, 4), x = m * rnd(1, 3); req[i] = ty == 1 ? -m * rnd(0, 2) : ty == 2 ? x + rnd(1, m - 1) : ty == 3 ? bal + m * rnd(1, 3) : x; AP(I, i ? " %d" : "%d", req[i]); }
        AP(I, "\n"); sf(O, "");
        for (i = 0; i < n; i++) { if (req[i] <= 0) AP(O, "INVALID\n"); else if (req[i] % m) AP(O, "MULTIPLE\n"); else if (req[i] > bal) AP(O, "INSUFFICIENT\n"); else { bal -= req[i]; AP(O, "OK %d\n", bal); } }
        add(); }
    sf(c, HD "    int bal, n, i, x;\n    scanf(\"%%d %%d\", &bal, &n);\n    for (i = 0; i < n; i++) {\n        scanf(\"%%d\", &x);\n        if (x <= 0)\n            printf(\"INVALID\\n\");\n        else if (x %% %d != 0)\n            printf(\"MULTIPLE\\n\");\n        else if (x > bal)\n            printf(\"INSUFFICIENT\\n\");\n        else {\n            bal -= x;\n            printf(\"OK %%d\\n\", bal);\n        }\n    }\n" TL, m); return 0; }
static int k_digits(char *c, int v) {
    sf(Q, "Read a positive integer n. Using only division and remainder (do not convert it to a string), print three numbers on one line separated by spaces: how many digits n has, the sum of its digits and its largest digit.\n\nInput: one integer n (1 to 2000000000).\nOutput: count sum largest.\nChallenge: peel off one digit at a time with n %% 10 and n / 10.");
    for (int t = 0; t < 5; t++) { int L = t == 0 ? 1 : t == 1 ? 9 : rnd(2, 8), n = 0, x, cnt = 0, sum = 0, mx = 0;
        for (int i = 0; i < L; i++) n = n * 10 + (i ? rnd(0, 9) : rnd(1, 9));
        sf(I, "%d\n", n); for (x = n; x; x /= 10) { cnt++; sum += x % 10; if (x % 10 > mx) mx = x % 10; } sf(O, "%d %d %d\n", cnt, sum, mx); add(); }
    sf(c, HD "    int n, cnt = 0, sum = 0, mx = 0, d;\n    scanf(\"%%d\", &n);\n    while (n > 0) {\n        d = n %% 10;\n        cnt++;\n        sum += d;\n        if (d > mx)\n            mx = d;\n        n /= 10;\n    }\n    printf(\"%%d %%d %%d\\n\", cnt, sum, mx);\n" TL); return 0; }
static int k_euclid(char *c, int v) {
    sf(Q, "Euclid's algorithm finds the greatest common divisor by repeating: while b is not zero, replace the pair (a, b) by (b, a mod b). Read two positive integers a and b (a may be smaller than b).\n\nPrint the pair a and b at the start of EVERY iteration of the while loop, one pair per line as \"a b\". Finally print GCD = g.\n\nInput: two integers.\nOutput: the trace lines, then the GCD line.\nChallenge: trace every iteration, including the first.");
    for (int t = 0; t < 5; t++) { int a = rnd(1, 60 + 12 * v), b = rnd(1, 60 + 12 * v), x, y, r;
        if (t == 1) { b = rnd(1, 12); a = b * rnd(2, 9); }
        if (t == 2 && a > b) { r = a; a = b; b = r; }
        sf(I, "%d %d\n", a, b); sf(O, ""); x = a; y = b; while (y) { AP(O, "%d %d\n", x, y); r = x % y; x = y; y = r; } AP(O, "GCD = %d\n", x); add(); }
    sf(c, HD "    int a, b, t;\n    scanf(\"%%d %%d\", &a, &b);\n    while (b != 0) {\n        printf(\"%%d %%d\\n\", a, b);\n        t = a %% b;\n        a = b;\n        b = t;\n    }\n    printf(\"GCD = %%d\\n\", a);\n" TL); return 0; }
static int k_stars(char *c, int v) { int T[5] = {1, 2, 3, 3, rnd(1, 3)};
    sf(Q, "A teacher wants three kinds of star patterns. Read a pattern type t and a height n.\n\nType 1: a right-angled triangle, row i has i stars. Type 2: an inverted triangle, row i has n - i + 1 stars. Type 3: a centred pyramid, row i has 2i - 1 stars preceded by n - i spaces. Print exactly n rows and never print trailing spaces.\n\nInput: t and n (t is 1, 2 or 3; 1 <= n <= 8).\nOutput: the pattern.\nChallenge: build all three with nested loops.");
    for (int t = 0; t < 5; t++) { int ty = T[t], n = t == 3 ? 1 : rnd(2, 6); sf(I, "%d %d\n", ty, n); sf(O, "");
        for (int i = 1; i <= n; i++) { int sp = ty == 3 ? n - i : 0, st = ty == 1 ? i : ty == 2 ? n - i + 1 : 2 * i - 1; for (int k = 0; k < sp; k++) AP(O, " "); for (int k = 0; k < st; k++) AP(O, "*"); AP(O, "\n"); }
        add(); }
    sf(c, HD "    int t, n, i, j, stars;\n    scanf(\"%%d %%d\", &t, &n);\n    for (i = 1; i <= n; i++) {\n        if (t == 3)\n            for (j = 0; j < n - i; j++)\n                printf(\" \");\n        stars = (t == 1) ? i : (t == 2) ? n - i + 1 : 2 * i - 1;\n        for (j = 0; j < stars; j++)\n            printf(\"*\");\n        printf(\"\\n\");\n    }\n" TL); return 0; }
static int k_primes(char *c, int v) {
    sf(Q, "A cryptography club needs the prime numbers inside an interval. Read two integers L and R (1 <= L <= R <= 300).\n\nPrint every prime number in the inclusive interval [L, R] in increasing order, separated by single spaces (print NONE if there is no prime). On the second line print the number of primes and their sum, separated by a space.\n\nInput: L and R.\nOutput: two lines.\nChallenge: test divisors only up to the square root of the candidate.");
    for (int t = 0; t < 5; t++) { int L = rnd(1, 120), R = L + rnd(5, 90), cnt = 0, sum = 0; if (t == 1) { L = 24; R = 28; } if (t == 2) { L = 1; R = rnd(2, 30); } if (R > 300) R = 300;
        sf(I, "%d %d\n", L, R); sf(O, "");
        for (int x = L; x <= R; x++) { int p = x > 1; for (int d = 2; d * d <= x; d++) if (x % d == 0) p = 0; if (p) { AP(O, cnt ? " %d" : "%d", x); cnt++; sum += x; } }
        if (!cnt) { AP(O, "NONE"); }
        AP(O, "\n%d %d\n", cnt, sum); add(); }
    sf(c, HD "    int L, R, x, d, p, cnt = 0, sum = 0;\n    scanf(\"%%d %%d\", &L, &R);\n    for (x = L; x <= R; x++) {\n        p = x > 1;\n        for (d = 2; d * d <= x; d++)\n            if (x %% d == 0)\n                p = 0;\n        if (p) {\n            if (cnt > 0)\n                printf(\" \");\n            printf(\"%%d\", x);\n            cnt++;\n            sum += x;\n        }\n    }\n    if (cnt == 0)\n        printf(\"NONE\");\n    printf(\"\\n%%d %%d\\n\", cnt, sum);\n" TL); return 0; }
static int k_guess(char *c, int v) { int S0 = rnd(1, 100), A = rnd(5, 8);
    sf(Q, "A guessing game keeps the secret number %d and allows %d attempts. Read the player's guesses in order. After each guess print HIGH if it is above the secret or LOW if it is below. If a guess equals the secret, print WIN in k guesses (k is the number of guesses used) and stop. If all %d attempts are used without a correct guess, print LOSE, the number was %d.\n\nInput: the number n of guesses supplied, then the guesses (n is always large enough to finish the game).\nOutput: one line per processed guess, then the final line.\nChallenge: stop reading as soon as the game is over.", S0, A, A, S0);
    for (int t = 0; t < 5; t++) { int n = A + rnd(0, 2), g[12], win = t % 2 == 0 ? rnd(1, A) : 0, i, used = 0, done = 0;
        for (i = 0; i < n; i++) { do g[i] = rnd(1, 100); while (g[i] == S0); if (win && i == win - 1) g[i] = S0; }
        sf(I, "%d\n", n); for (i = 0; i < n; i++) AP(I, "%d\n", g[i]);
        sf(O, ""); for (i = 0; i < n && !done; i++) { used++; if (g[i] == S0) { AP(O, "WIN in %d guesses\n", used); done = 1; } else { AP(O, g[i] > S0 ? "HIGH\n" : "LOW\n"); if (used == A) { AP(O, "LOSE, the number was %d\n", S0); done = 1; } } }
        add(); }
    sf(c, HD "    int n, g, k;\n    scanf(\"%%d\", &n);\n    for (k = 1; k <= n; k++) {\n        scanf(\"%%d\", &g);\n        if (g == %d) {\n            printf(\"WIN in %%d guesses\\n\", k);\n            return 0;\n        }\n        if (g > %d)\n            printf(\"HIGH\\n\");\n        else\n            printf(\"LOW\\n\");\n        if (k == %d)\n            break;\n    }\n    printf(\"LOSE, the number was %%d\\n\", %d);\n" TL, S0, S0, A, S0); return 0; }
static int k_stats(char *c, int v) { static const int N[] = {2, 4, 5, 10, 20, 25};
    sf(Q, "A teacher records the test scores of one class (each 0 to 100). Read the number of students n and then the n scores.\n\nOn the first line print four values separated by spaces: the sum, the average with exactly two decimals, the highest score and the lowest score. On the second line print how many students scored strictly above the average.\n\nInput: n, then n integers.\nOutput: two lines.\nChallenge: compare each score with the exact average, not a rounded one.");
    for (int t = 0; t < 5; t++) { int n = t == 4 ? 5 : N[rnd(0, 5)], a[32], sum = 0, mx = 0, mn = 100, up = 0, i;
        sf(I, "%d\n", n); for (i = 0; i < n; i++) { a[i] = t == 3 ? 70 : rnd(30, 100); sum += a[i]; if (a[i] > mx) mx = a[i]; if (a[i] < mn) mn = a[i]; AP(I, i ? " %d" : "%d", a[i]); } AP(I, "\n");
        for (i = 0; i < n; i++) up += a[i] * n > sum;
        { int cents = sum * 100 / n; sf(O, "%d %d.%s%d %d %d\n%d\n", sum, cents / 100, cents % 100 < 10 ? "0" : "", cents % 100, mx, mn, up); }
        add(); }
    sf(c, HD "    int n, a[32], i, sum = 0, mx = 0, mn = 100, up = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++) {\n        scanf(\"%%d\", &a[i]);\n        sum += a[i];\n        if (a[i] > mx)\n            mx = a[i];\n        if (a[i] < mn)\n            mn = a[i];\n    }\n    for (i = 0; i < n; i++)\n        if (a[i] * n > sum)\n            up++;\n    printf(\"%%d %%.2f %%d %%d\\n%%d\\n\", sum, (double)sum / n, mx, mn, up);\n" TL); return 0; }
static int k_search(char *c, int v) {
    sf(Q, "An inventory clerk searches a list of product codes. Read n, then n integers, then a target value.\n\nIf the target does not occur print NOT FOUND. Otherwise print FOUND first=p count=k, where p is the first position (counting from 1) and k is the number of occurrences, and then, on the next line, every position where the target occurs, separated by spaces.\n\nInput: n, the n integers, then the target.\nOutput: one or two lines.\nChallenge: report positions from 1, but use zero-based indexes inside your program.");
    for (int t = 0; t < 5; t++) { int n = rnd(5, 10), a[16], tg, cnt = 0, first = 0, i;
        for (i = 0; i < n; i++) a[i] = rnd(1, 5);
        tg = t == 4 ? 9 : a[rnd(0, n - 1)];
        sf(I, "%d\n", n); arr(I, a, n); AP(I, "\n%d\n", tg);
        for (i = 0; i < n; i++) if (a[i] == tg) { if (!cnt) first = i + 1; cnt++; }
        if (!cnt) sf(O, "NOT FOUND\n"); else { int k = 0; sf(O, "FOUND first=%d count=%d\n", first, cnt); for (i = 0; i < n; i++) if (a[i] == tg) AP(O, k++ ? " %d" : "%d", i + 1); AP(O, "\n"); }
        add(); }
    sf(c, HD "    int n, a[32], t, i, cnt = 0, first = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &a[i]);\n    scanf(\"%%d\", &t);\n    for (i = 0; i < n; i++)\n        if (a[i] == t) {\n            if (cnt == 0)\n                first = i + 1;\n            cnt++;\n        }\n    if (cnt == 0) {\n        printf(\"NOT FOUND\\n\");\n        return 0;\n    }\n    printf(\"FOUND first=%%d count=%%d\\n\", first, cnt);\n    cnt = 0;\n    for (i = 0; i < n; i++)\n        if (a[i] == t) {\n            if (cnt++ > 0)\n                printf(\" \");\n            printf(\"%%d\", i + 1);\n        }\n    printf(\"\\n\");\n" TL); return 0; }
static int k_dedupe(char *c, int v) {
    sf(Q, "A mailing list contains repeated customer numbers. Read n and then n integers. Remove the duplicates IN PLACE so that only the first occurrence of every value remains, keeping the surviving values in their original order.\n\nPrint the new length on the first line and the remaining values on the second line, separated by spaces.\n\nInput: n, then n integers.\nOutput: two lines.\nChallenge: update the logical length of the array instead of building a second array.");
    for (int t = 0; t < 5; t++) { int n = t == 3 ? 6 : rnd(7, 12), a[16], b[16], m = 0, i, j, dup; for (i = 0; i < n; i++) a[i] = t == 3 ? 4 : t == 4 ? i + 1 : rnd(1, 5);
        sf(I, "%d\n", n); arr(I, a, n); AP(I, "\n");
        for (i = 0; i < n; i++) { dup = 0; for (j = 0; j < m; j++) if (b[j] == a[i]) dup = 1; if (!dup) b[m++] = a[i]; }
        sf(O, "%d\n", m); arr(O, b, m); AP(O, "\n"); add(); }
    sf(c, HD "    int n, a[64], i, j, len = 0, x, dup;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++) {\n        scanf(\"%%d\", &x);\n        dup = 0;\n        for (j = 0; j < len; j++)\n            if (a[j] == x)\n                dup = 1;\n        if (!dup)\n            a[len++] = x;\n    }\n    printf(\"%%d\\n\", len);\n    for (i = 0; i < len; i++) {\n        if (i > 0)\n            printf(\" \");\n        printf(\"%%d\", a[i]);\n    }\n    printf(\"\\n\");\n" TL); return 0; }
static int k_rotate(char *c, int v) {
    sf(Q, "A carousel of n numbered seats rotates k positions to the right: the last value moves to the front, k times. Read n and k, then the n values, and print the array after the rotation on one line. k can be larger than n (k >= 0).\n\nInput: n and k, then n integers.\nOutput: the rotated array.\nChallenge: rotate with three reversals (the whole array, the first k mod n values, then the rest) instead of shifting k times.");
    for (int t = 0; t < 5; t++) { int n = rnd(4, 9), k = t == 0 ? 0 : t == 1 ? n : t == 2 ? n + rnd(1, n) : rnd(1, 2 * n), a[16], b[16], i;
        for (i = 0; i < n; i++) a[i] = rnd(1, 99);
        sf(I, "%d %d\n", n, k); arr(I, a, n); AP(I, "\n");
        for (i = 0; i < n; i++) b[(i + k) % n] = a[i];
        sf(O, ""); arr(O, b, n); AP(O, "\n"); add(); }
    sf(c, INC "void rev(int a[], int i, int j) {\n    int t;\n    while (i < j) {\n        t = a[i];\n        a[i] = a[j];\n        a[j] = t;\n        i++;\n        j--;\n    }\n}\n\n" MAIN "    int n, k, a[64], i;\n    scanf(\"%%d %%d\", &n, &k);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &a[i]);\n    k %%= n;\n    rev(a, 0, n - 1);\n    rev(a, 0, k - 1);\n    rev(a, k, n - 1);\n    for (i = 0; i < n; i++) {\n        if (i > 0)\n            printf(\" \");\n        printf(\"%%d\", a[i]);\n    }\n    printf(\"\\n\");\n" TL); return 0; }
static int k_bubble(char *c, int v) {
    sf(Q, "A school sorts n scores with a bubble sort that stops early. Perform at most n - 1 passes. In pass p compare each adjacent pair a[j], a[j+1] for j = 0 .. n-p-1 and swap them when a[j] > a[j+1]. Stop right after a pass in which no swap happened (that pass still counts).\n\nRead n and the n integers. Print the sorted array on the first line, then passes=P comparisons=C swaps=S on the second line.\n\nInput: n (2 to 10), then n integers.\nOutput: two lines.\nChallenge: count passes, comparisons and swaps exactly as described.");
    for (int t = 0; t < 5; t++) { int n = rnd(3, 8), a[16], i, j, p, tmp, sw, passes = 0, comps = 0, swaps = 0;
        for (i = 0; i < n; i++) a[i] = t == 3 ? i * 2 + 1 : t == 4 ? 100 - i * 3 : rnd(1, 50);
        sf(I, "%d\n", n); arr(I, a, n); AP(I, "\n");
        for (p = 1; p <= n - 1; p++) { sw = 0; for (j = 0; j < n - p; j++) { comps++; if (a[j] > a[j + 1]) { tmp = a[j]; a[j] = a[j + 1]; a[j + 1] = tmp; swaps++; sw = 1; } } passes++; if (!sw) break; }
        sf(O, ""); arr(O, a, n); AP(O, "\npasses=%d comparisons=%d swaps=%d\n", passes, comps, swaps); add(); }
    sf(c, HD "    int n, a[32], i, j, p, t, sw, passes = 0, comps = 0, swaps = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &a[i]);\n    for (p = 1; p <= n - 1; p++) {\n        sw = 0;\n        for (j = 0; j < n - p; j++) {\n            comps++;\n            if (a[j] > a[j + 1]) {\n                t = a[j];\n                a[j] = a[j + 1];\n                a[j + 1] = t;\n                swaps++;\n                sw = 1;\n            }\n        }\n        passes++;\n        if (!sw)\n            break;\n    }\n    for (i = 0; i < n; i++) {\n        if (i > 0)\n            printf(\" \");\n        printf(\"%%d\", a[i]);\n    }\n    printf(\"\\n\");\n    printf(\"passes=%%d comparisons=%%d swaps=%%d\\n\", passes, comps, swaps);\n" TL); return 0; }
static int k_kadane(char *c, int v) {
    sf(Q, "A shop records its profit or loss for each of n days. Find the contiguous, non-empty stretch of days with the largest total and print SUM=s FROM=i TO=j (days counted from 1). If several stretches share the largest total, choose the one with the smallest start day and, for that start, the smallest end day. The data may contain only losses.\n\nInput: n, then n integers (positive or negative).\nOutput: SUM=s FROM=i TO=j.\nChallenge: handle all-negative data correctly.");
    for (int t = 0; t < 5; t++) { int n = rnd(5, 10), a[16], i, j, best, bi = 0, bj = 0, s;
        for (i = 0; i < n; i++) a[i] = t == 4 ? -rnd(1, 9) : rnd(-9, 9);
        sf(I, "%d\n", n); arr(I, a, n); AP(I, "\n");
        best = a[0]; for (i = 0; i < n; i++) { s = 0; for (j = i; j < n; j++) { s += a[j]; if (s > best) { best = s; bi = i; bj = j; } } }
        sf(O, "SUM=%d FROM=%d TO=%d\n", best, bi + 1, bj + 1); add(); }
    sf(c, HD "    int n, a[32], i, j, s, best, bi = 0, bj = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &a[i]);\n    best = a[0];\n    for (i = 0; i < n; i++) {\n        s = 0;\n        for (j = i; j < n; j++) {\n            s += a[j];\n            if (s > best) {\n                best = s;\n                bi = i;\n                bj = j;\n            }\n        }\n    }\n    printf(\"SUM=%%d FROM=%%d TO=%%d\\n\", best, bi + 1, bj + 1);\n" TL); return 0; }
static int k_caesar(char *c, int v) { static const char *W[] = {"Hello", "World", "Programming", "is", "Fun", "Zebra", "xylophone", "Quick", "brown", "fox", "Jumps", "lazy", "dog", "Code", "Array"};
    sf(Q, "A secret club hides messages with a Caesar cipher. Read one line of text and then a shift k (0 to 50). Move every letter k places forward in the alphabet, wrapping from z back to a (and Z back to A), keep its upper or lower case, and leave every other character (spaces, digits, punctuation) unchanged. Print the encrypted line.\n\nInput: first the text line, then the integer k on the next line.\nOutput: the encrypted text.\nChallenge: use fgets to read the whole line, spaces included.");
    for (int t = 0; t < 5; t++) { char s[80]; int w = rnd(2, 4), k = t == 0 ? 0 : t == 1 ? 26 : rnd(1, 50), i; s[0] = 0;
        for (i = 0; i < w; i++) { if (i) AP(s, " "); AP(s, "%s", W[rnd(0, 14)]); }
        AP(s, rnd(0, 1) ? "!" : ".");
        sf(I, "%s\n%d\n", s, k); sf(O, "");
        for (i = 0; s[i]; i++) { char ch = s[i], one[2]; if (ch >= 'a' && ch <= 'z') ch = (char)('a' + (ch - 'a' + k) % 26); else if (ch >= 'A' && ch <= 'Z') ch = (char)('A' + (ch - 'A' + k) % 26); one[0] = ch; one[1] = 0; AP(O, "%s", one); }
        AP(O, "\n"); add(); }
    sf(c, HD "    char s[200];\n    int k, i;\n    fgets(s, 200, stdin);\n    scanf(\"%%d\", &k);\n    for (i = 0; s[i] != '\\0' && s[i] != '\\n'; i++) {\n        char ch = s[i];\n        if (ch >= 'a' && ch <= 'z')\n            ch = 'a' + (ch - 'a' + k) %% 26;\n        else if (ch >= 'A' && ch <= 'Z')\n            ch = 'A' + (ch - 'A' + k) %% 26;\n        putchar(ch);\n    }\n    putchar('\\n');\n" TL); return 0; }
static int k_diag(char *c, int v) { int N[5] = {1, 2, 3, 4, rnd(5, 6)};
    sf(Q, "An engineer inspects an n x n sensor grid. Read n (1 to 6) and then the n x n matrix of readings. Print three sums on one line separated by spaces: the main diagonal (top-left to bottom-right), the secondary diagonal (top-right to bottom-left) and the boundary (every cell in the first row, last row, first column or last column).\n\nNever add a cell twice to the same sum: in the middle of an odd grid the two diagonals share a cell, but each diagonal sum contains it once, and a boundary cell counts once even if it lies on two boundary lines.\n\nInput: n, then n rows of n integers.\nOutput: main secondary boundary.\nChallenge: do not double-count cells.");
    for (int t = 0; t < 5; t++) { int n = N[t], a[6][6], i, j, md = 0, sd = 0, bd = 0; sf(I, "%d\n", n);
        for (i = 0; i < n; i++) { for (j = 0; j < n; j++) { a[i][j] = rnd(1, 9); AP(I, j ? " %d" : "%d", a[i][j]); if (i == 0 || j == 0 || i == n - 1 || j == n - 1) bd += a[i][j]; } AP(I, "\n"); md += a[i][i]; sd += a[i][n - 1 - i]; }
        sf(O, "%d %d %d\n", md, sd, bd); add(); }
    sf(c, HD "    int n, a[8][8], i, j, md = 0, sd = 0, bd = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        for (j = 0; j < n; j++)\n            scanf(\"%%d\", &a[i][j]);\n    for (i = 0; i < n; i++) {\n        md += a[i][i];\n        sd += a[i][n - 1 - i];\n        for (j = 0; j < n; j++)\n            if (i == 0 || j == 0 || i == n - 1 || j == n - 1)\n                bd += a[i][j];\n    }\n    printf(\"%%d %%d %%d\\n\", md, sd, bd);\n" TL); return 0; }
static int k_spiral(char *c, int v) { static const int SH[5][2] = {{3, 3}, {1, 5}, {4, 1}, {3, 5}, {5, 4}};
    sf(Q, "A robot vacuum cleans an m x n room in a clockwise spiral that starts at the top-left cell. Read m and n and then the m x n matrix row by row (the dust amount of each cell). Print the values in the order the robot visits the cells, on one line separated by spaces.\n\nInput: m and n, then m rows of n integers.\nOutput: the spiral order.\nChallenge: handle single rows, single columns and rectangles without visiting any cell twice.");
    for (int t = 0; t < 5; t++) { int m = SH[t][0], n = SH[t][1], a[6][6], top = 0, bot, left = 0, right, i, j, k = 0;
        if (t > 2 && rnd(0, 1)) { int z = m; m = n; n = z; }
        bot = m - 1; right = n - 1; sf(I, "%d %d\n", m, n);
        for (i = 0; i < m; i++) { for (j = 0; j < n; j++) { a[i][j] = rnd(1, 99); AP(I, j ? " %d" : "%d", a[i][j]); } AP(I, "\n"); }
        sf(O, "");
        while (top <= bot && left <= right) {
            for (j = left; j <= right; j++) AP(O, k++ ? " %d" : "%d", a[top][j]);
            top++;
            for (i = top; i <= bot; i++) AP(O, k++ ? " %d" : "%d", a[i][right]);
            right--;
            if (top <= bot) { for (j = right; j >= left; j--) AP(O, k++ ? " %d" : "%d", a[bot][j]); bot--; }
            if (left <= right) { for (i = bot; i >= top; i--) AP(O, k++ ? " %d" : "%d", a[i][left]); left++; }
        }
        AP(O, "\n"); add(); }
    sf(c, HD "    int m, n, a[8][8], i, j, top, bot, left, right, k = 0;\n    scanf(\"%%d %%d\", &m, &n);\n    for (i = 0; i < m; i++)\n        for (j = 0; j < n; j++)\n            scanf(\"%%d\", &a[i][j]);\n    top = 0;\n    bot = m - 1;\n    left = 0;\n    right = n - 1;\n    while (top <= bot && left <= right) {\n        for (j = left; j <= right; j++) {\n            if (k++ > 0)\n                printf(\" \");\n            printf(\"%%d\", a[top][j]);\n        }\n        top++;\n        for (i = top; i <= bot; i++) {\n            if (k++ > 0)\n                printf(\" \");\n            printf(\"%%d\", a[i][right]);\n        }\n        right--;\n        if (top <= bot) {\n            for (j = right; j >= left; j--) {\n                if (k++ > 0)\n                    printf(\" \");\n                printf(\"%%d\", a[bot][j]);\n            }\n            bot--;\n        }\n        if (left <= right) {\n            for (i = bot; i >= top; i--) {\n                if (k++ > 0)\n                    printf(\" \");\n                printf(\"%%d\", a[i][left]);\n            }\n            left++;\n        }\n    }\n    printf(\"\\n\");\n" TL); return 0; }
static int k_ttt(char *c, int v) { static const char *BAD[3][3] = {{"XXX", "OOO", "X.."}, {"XX.", "...", "..."}, {"O..", "...", "..."}};
    sf(Q, "A referee checks a Tic-Tac-Toe board. Read three lines of three characters each: X, O or . (empty).\n\nPrint INVALID if the board cannot occur in a real game: O has more marks than X, X has more than one extra mark, both players have a winning line, X has a line but X marks are not exactly one more than O marks, or O has a line while X has more marks than O. Otherwise print X WINS, O WINS, DRAW (full board, no winner) or INCOMPLETE (empty cells remain, no winner).\n\nInput: three rows.\nOutput: one result.\nChallenge: detect invalid boards and simultaneous winners.");
    for (int t = 0; t < 5; t++) { char b[3][4]; int i, j, x = 0, o = 0, xw, ow;
        if (t == 3) { int z = rnd(0, 2); for (i = 0; i < 3; i++) cp(b[i], BAD[z][i]); }
        else { int moves = t == 1 ? rnd(3, 5) : 9, turn = 0, done = 0; for (i = 0; i < 3; i++) cp(b[i], "...");
            for (int mv = 0; mv < moves && !done; mv++) { int cell; do cell = rnd(0, 8); while (b[cell / 3][cell % 3] != '.'); char mk = turn ? 'O' : 'X'; b[cell / 3][cell % 3] = mk; turn ^= 1; if (wins(b, mk)) done = 1; } }
        for (i = 0; i < 3; i++) { sf(I, ""); }
        sf(I, "%s\n%s\n%s\n", b[0], b[1], b[2]);
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) { x += b[i][j] == 'X'; o += b[i][j] == 'O'; }
        xw = wins(b, 'X'); ow = wins(b, 'O');
        sf(O, "%s\n", o > x || x > o + 1 || (xw && ow) || (xw && x != o + 1) || (ow && x != o) ? "INVALID" : xw ? "X WINS" : ow ? "O WINS" : x + o == 9 ? "DRAW" : "INCOMPLETE"); add(); }
    sf(c, HD "    char r[3][4];\n    int i, j, x = 0, o = 0, xw = 0, ow = 0;\n    for (i = 0; i < 3; i++)\n        scanf(\"%%s\", r[i]);\n    for (i = 0; i < 3; i++)\n        for (j = 0; j < 3; j++) {\n            if (r[i][j] == 'X')\n                x++;\n            if (r[i][j] == 'O')\n                o++;\n        }\n    for (i = 0; i < 3; i++) {\n        if (r[i][0] != '.' && r[i][0] == r[i][1] && r[i][1] == r[i][2]) {\n            if (r[i][0] == 'X') xw = 1; else ow = 1;\n        }\n        if (r[0][i] != '.' && r[0][i] == r[1][i] && r[1][i] == r[2][i]) {\n            if (r[0][i] == 'X') xw = 1; else ow = 1;\n        }\n    }\n    if (r[1][1] != '.' && ((r[0][0] == r[1][1] && r[1][1] == r[2][2]) || (r[0][2] == r[1][1] && r[1][1] == r[2][0]))) {\n        if (r[1][1] == 'X') xw = 1; else ow = 1;\n    }\n    if (o > x || x > o + 1 || (xw && ow) || (xw && x != o + 1) || (ow && x != o))\n        printf(\"INVALID\\n\");\n    else if (xw)\n        printf(\"X WINS\\n\");\n    else if (ow)\n        printf(\"O WINS\\n\");\n    else if (x + o == 9)\n        printf(\"DRAW\\n\");\n    else\n        printf(\"INCOMPLETE\\n\");\n" TL); return 0; }
static int k_stock(char *c, int v) {
    sf(Q, "A trader may buy one share on one day and sell it on a LATER day. Read n and the n daily prices and print the best possible deal as BUY day=b SELL day=s PROFIT=p (days counted from 1). If no deal makes a positive profit print NO PROFIT. When several deals earn the same maximum profit choose the one with the earliest buy day and then the earliest sell day.\n\nInput: n, then n prices.\nOutput: one line.\nChallenge: solve it with a single pass over the prices if you can.");
    for (int t = 0; t < 5; t++) { int n = rnd(5, 9), a[16], i, j, best = 0, bi = 0, bj = 0;
        for (i = 0; i < n; i++) a[i] = t == 3 ? 30 - i * 2 : t == 4 ? 7 : rnd(1, 20);
        sf(I, "%d\n", n); arr(I, a, n); AP(I, "\n");
        for (i = 0; i < n; i++) for (j = i + 1; j < n; j++) if (a[j] - a[i] > best) { best = a[j] - a[i]; bi = i; bj = j; }
        if (best > 0) sf(O, "BUY day=%d SELL day=%d PROFIT=%d\n", bi + 1, bj + 1, best); else sf(O, "NO PROFIT\n"); add(); }
    sf(c, HD "    int n, a[32], i, j, best = 0, bi = 0, bj = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &a[i]);\n    for (i = 0; i < n; i++)\n        for (j = i + 1; j < n; j++)\n            if (a[j] - a[i] > best) {\n                best = a[j] - a[i];\n                bi = i;\n                bj = j;\n            }\n    if (best > 0)\n        printf(\"BUY day=%%d SELL day=%%d PROFIT=%%d\\n\", bi + 1, bj + 1, best);\n    else\n        printf(\"NO PROFIT\\n\");\n" TL); return 0; }
static int k_twosum(char *c, int v) {
    sf(Q, "A cashier wants two different banknotes that add up to a target. Read n, the n note values and the target. Find positions i < j (counting from 1) with value[i] + value[j] = target. If several pairs exist, print the pair with the smallest i and, for that i, the smallest j. Print the two positions separated by a space, or NONE.\n\nInput: n, the values, then the target.\nOutput: i j or NONE.\nChallenge: first write the nested-loop solution, then think about a faster one.");
    for (int t = 0; t < 5; t++) { int n = rnd(5, 9), a[16], i, j, tg, fi = -1, fj = -1;
        for (i = 0; i < n; i++) a[i] = rnd(1, 9);
        i = rnd(0, n - 2); j = rnd(i + 1, n - 1); tg = t == 4 ? 99 : a[i] + a[j];
        sf(I, "%d\n", n); arr(I, a, n); AP(I, "\n%d\n", tg);
        for (i = 0; i < n && fi < 0; i++) for (j = i + 1; j < n; j++) if (a[i] + a[j] == tg) { fi = i; fj = j; break; }
        if (fi < 0) sf(O, "NONE\n"); else sf(O, "%d %d\n", fi + 1, fj + 1); add(); }
    sf(c, HD "    int n, a[32], t, i, j, found = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &a[i]);\n    scanf(\"%%d\", &t);\n    for (i = 0; i < n && !found; i++)\n        for (j = i + 1; j < n && !found; j++)\n            if (a[i] + a[j] == t) {\n                printf(\"%%d %%d\\n\", i + 1, j + 1);\n                found = 1;\n            }\n    if (!found)\n        printf(\"NONE\\n\");\n" TL); return 0; }
static int k_rain(char *c, int v) {
    sf(Q, "After a storm, rain water collects between city walls of different heights. Read n and the n wall heights (non-negative integers, each wall 1 unit wide). The water above a position can rise up to the lower of the highest wall at or to its left and the highest wall at or to its right. Print how many units of water are trapped in total.\n\nInput: n, then n heights.\nOutput: one integer.\nChallenge: first use two helper arrays holding the best wall on each side; then try two moving pointers.");
    for (int t = 0; t < 5; t++) { int n = rnd(6, 12), h[16], L[16], R[16], i, w = 0;
        for (i = 0; i < n; i++) h[i] = t == 4 ? i : rnd(0, 6);
        sf(I, "%d\n", n); arr(I, h, n); AP(I, "\n");
        for (i = 0; i < n; i++) L[i] = i && L[i - 1] > h[i] ? L[i - 1] : h[i];
        for (i = n - 1; i >= 0; i--) R[i] = i < n - 1 && R[i + 1] > h[i] ? R[i + 1] : h[i];
        for (i = 0; i < n; i++) w += (L[i] < R[i] ? L[i] : R[i]) - h[i];
        sf(O, "%d\n", w); add(); }
    sf(c, HD "    int n, h[32], lm[32], rm[32], i, water = 0;\n    scanf(\"%%d\", &n);\n    for (i = 0; i < n; i++)\n        scanf(\"%%d\", &h[i]);\n    lm[0] = h[0];\n    for (i = 1; i < n; i++)\n        lm[i] = h[i] > lm[i - 1] ? h[i] : lm[i - 1];\n    rm[n - 1] = h[n - 1];\n    for (i = n - 2; i >= 0; i--)\n        rm[i] = h[i] > rm[i + 1] ? h[i] : rm[i + 1];\n    for (i = 0; i < n; i++)\n        water += (lm[i] < rm[i] ? lm[i] : rm[i]) - h[i];\n    printf(\"%%d\\n\", water);\n" TL); return 0; }
static int k_queue(char *c, int v) {
    sf(Q, "A print server keeps jobs in a circular queue with a fixed capacity. Read the capacity C and then commands, one per line, until END:\nENQ x - add job x at the rear and print OK, or print FULL when the queue is full;\nDEQ - remove the front job and print its number, or print EMPTY;\nFRONT - print the front job without removing it, or EMPTY;\nSHOW - print all jobs from front to rear separated by spaces, or EMPTY.\n\nInput: C, then the commands, then END.\nOutput: one line per command (END prints nothing).\nChallenge: wrap the indexes around the array, and tell a full queue from an empty one.");
    for (int t = 0; t < 5; t++) { int cap = rnd(3, 5), buf[8], head = 0, cnt = 0, n = rnd(12, 16), i;
        sf(I, "%d\n", cap); sf(O, "");
        for (i = 0; i < n; i++) { int r = rnd(0, 9), op = (t == 0 && i <= cap) ? 0 : r < 5 ? 0 : r < 8 ? 1 : r < 9 ? 2 : 3, x = rnd(1, 99);
            if (op == 0) { AP(I, "ENQ %d\n", x); if (cnt == cap) AP(O, "FULL\n"); else { buf[(head + cnt) % cap] = x; cnt++; AP(O, "OK\n"); } }
            else if (op == 1) { AP(I, "DEQ\n"); if (!cnt) AP(O, "EMPTY\n"); else { AP(O, "%d\n", buf[head]); head = (head + 1) % cap; cnt--; } }
            else if (op == 2) { AP(I, "FRONT\n"); if (!cnt) AP(O, "EMPTY\n"); else AP(O, "%d\n", buf[head]); }
            else { AP(I, "SHOW\n"); if (!cnt) AP(O, "EMPTY\n"); else { for (int k = 0; k < cnt; k++) AP(O, k ? " %d" : "%d", buf[(head + k) % cap]); AP(O, "\n"); } } }
        AP(I, "END\n"); add(); }
    sf(c, INC2 MAIN "    int cap, q[16], head = 0, cnt = 0, i, x;\n    char cmd[16];\n    scanf(\"%%d\", &cap);\n    while (scanf(\"%%s\", cmd) == 1 && strcmp(cmd, \"END\") != 0) {\n        if (strcmp(cmd, \"ENQ\") == 0) {\n            scanf(\"%%d\", &x);\n            if (cnt == cap)\n                printf(\"FULL\\n\");\n            else {\n                q[(head + cnt) %% cap] = x;\n                cnt++;\n                printf(\"OK\\n\");\n            }\n        } else if (strcmp(cmd, \"DEQ\") == 0) {\n            if (cnt == 0)\n                printf(\"EMPTY\\n\");\n            else {\n                printf(\"%%d\\n\", q[head]);\n                head = (head + 1) %% cap;\n                cnt--;\n            }\n        } else if (strcmp(cmd, \"FRONT\") == 0) {\n            if (cnt == 0)\n                printf(\"EMPTY\\n\");\n            else\n                printf(\"%%d\\n\", q[head]);\n        } else {\n            if (cnt == 0)\n                printf(\"EMPTY\\n\");\n            else {\n                for (i = 0; i < cnt; i++) {\n                    if (i > 0)\n                        printf(\" \");\n                    printf(\"%%d\", q[(head + i) %% cap]);\n                }\n                printf(\"\\n\");\n            }\n        }\n    }\n" TL); return 0; }
static int k_roster(char *c, int v) {
    sf(Q, "The registrar keeps a roster of at most 20 students, each with an id and a score. Read commands, one per line, until END:\nADD id score - store a new student and print ADDED, or print DUPLICATE if the id already exists;\nAVG - print the average score rounded down (integer division), or NONE if the roster is empty;\nTOP - print the id and score of the best student (the smaller id wins a tie), or NONE;\nFIND id - print that student's score, or NOT FOUND;\nFAIL t - print the ids of all students with a score below t, in the order they were added, separated by spaces (or NONE).\n\nInput: the commands, then END.\nOutput: one line per command.\nChallenge: keep the id and score arrays consistent, and handle every command.");
    for (int t = 0; t < 5; t++) { int id[24], sc[24], m = 0, nc = rnd(14, 18), i, k; sf(I, ""); sf(O, "");
        for (k = 0; k < nc; k++) { int r = k < 5 ? 0 : rnd(0, 9), op = r < 4 ? 0 : r < 5 ? 1 : r < 6 ? 2 : r < 8 ? 3 : 4;
            if (op == 0) { int x = (m && rnd(0, 4) == 0) ? id[rnd(0, m - 1)] : rnd(101, 130), s = rnd(6, 20) * 5, dup = 0; AP(I, "ADD %d %d\n", x, s); for (i = 0; i < m; i++) if (id[i] == x) dup = 1; if (dup) AP(O, "DUPLICATE\n"); else { id[m] = x; sc[m] = s; m++; AP(O, "ADDED\n"); } }
            else if (op == 1) { AP(I, "AVG\n"); if (!m) AP(O, "NONE\n"); else { int sum = 0; for (i = 0; i < m; i++) sum += sc[i]; AP(O, "%d\n", sum / m); } }
            else if (op == 2) { AP(I, "TOP\n"); if (!m) AP(O, "NONE\n"); else { int b = 0; for (i = 1; i < m; i++) if (sc[i] > sc[b] || (sc[i] == sc[b] && id[i] < id[b])) b = i; AP(O, "%d %d\n", id[b], sc[b]); } }
            else if (op == 3) { int x = (m && rnd(0, 2)) ? id[rnd(0, m - 1)] : 999, f = -1; AP(I, "FIND %d\n", x); for (i = 0; i < m; i++) if (id[i] == x) f = i; if (f < 0) AP(O, "NOT FOUND\n"); else AP(O, "%d\n", sc[f]); }
            else { int th = rnd(8, 18) * 5, cnt = 0; AP(I, "FAIL %d\n", th); for (i = 0; i < m; i++) if (sc[i] < th) AP(O, cnt++ ? " %d" : "%d", id[i]); if (!cnt) AP(O, "NONE\n"); else AP(O, "\n"); } }
        AP(I, "END\n"); add(); }
    sf(c, INC2 MAIN "    int id[32], sc[32], m = 0, i, x, s, b, f, cnt, sum;\n    char cmd[16];\n    while (scanf(\"%%s\", cmd) == 1 && strcmp(cmd, \"END\") != 0) {\n        if (strcmp(cmd, \"ADD\") == 0) {\n            scanf(\"%%d %%d\", &x, &s);\n            f = 0;\n            for (i = 0; i < m; i++)\n                if (id[i] == x)\n                    f = 1;\n            if (f)\n                printf(\"DUPLICATE\\n\");\n            else {\n                id[m] = x;\n                sc[m] = s;\n                m++;\n                printf(\"ADDED\\n\");\n            }\n        } else if (strcmp(cmd, \"AVG\") == 0) {\n            if (m == 0)\n                printf(\"NONE\\n\");\n            else {\n                sum = 0;\n                for (i = 0; i < m; i++)\n                    sum += sc[i];\n                printf(\"%%d\\n\", sum / m);\n            }\n        } else if (strcmp(cmd, \"TOP\") == 0) {\n            if (m == 0)\n                printf(\"NONE\\n\");\n            else {\n                b = 0;\n                for (i = 1; i < m; i++)\n                    if (sc[i] > sc[b] || (sc[i] == sc[b] && id[i] < id[b]))\n                        b = i;\n                printf(\"%%d %%d\\n\", id[b], sc[b]);\n            }\n        } else if (strcmp(cmd, \"FIND\") == 0) {\n            scanf(\"%%d\", &x);\n            f = -1;\n            for (i = 0; i < m; i++)\n                if (id[i] == x)\n                    f = i;\n            if (f < 0)\n                printf(\"NOT FOUND\\n\");\n            else\n                printf(\"%%d\\n\", sc[f]);\n        } else {\n            scanf(\"%%d\", &x);\n            cnt = 0;\n            for (i = 0; i < m; i++)\n                if (sc[i] < x) {\n                    if (cnt++ > 0)\n                        printf(\" \");\n                    printf(\"%%d\", id[i]);\n                }\n            if (cnt == 0)\n                printf(\"NONE\");\n            printf(\"\\n\");\n        }\n    }\n" TL); return 0; }

/* ---------- topics and levels. Every template belongs to a topic and suits a range of levels [lo, hi]. ---------- */
typedef struct { int (*f)(char *, int); int topic, lo, hi; const char *title; } TT;
static const TT TTH[] = {
    {t_arith, 1, 0, 0}, {t_size, 1, 0, 0}, {t_wrap, 1, 0, 0}, {t_inc, 1, 1, 1}, {t_comma, 1, 5, 5}, {t_sign, 1, 5, 5},
    {t_loop, 2, 1, 1}, {t_while, 2, 1, 1}, {t_switch, 2, 1, 1},
    {t_arr, 3, 2, 2}, {t_acount, 3, 2, 2},
    {t_str, 4, 2, 2}, {t_scount, 4, 2, 2}, {t_sdiff, 4, 3, 3},
    {t_rec, 5, 2, 2}, {t_static, 5, 3, 3}, {t_gcd, 5, 4, 5},
    {t_ptrf, 6, 2, 2}, {t_parith, 6, 3, 3}, {t_decay, 6, 3, 3}, {t_fptr, 6, 4, 5},
    {t_struct, 7, 3, 3}, {t_union, 7, 3, 3},
    {t_bits, 8, 4, 5}, {t_macro, 8, 4, 5}, {t_low, 8, 5, 5}};
static const TT TCD[] = {
    {k_form, 1, 0, 0, "Linear Formula"}, {k_divmod, 1, 0, 1, "Division and Remainder"},
    {k_digit, 2, 0, 1, "Digit Sum"}, {k_mult, 2, 1, 1, "Sum of Multiples"},
    {k_pop, 8, 1, 3, "Counting Set Bits"}, {k_bitk, 8, 3, 4, "Bit Inspector"},
    {k_count, 3, 2, 2, "Divisible Count"}, {k_kth, 3, 2, 4, "K-th Smallest"}, {k_run, 3, 3, 5, "Longest Increasing Run"},
    {k_vow, 4, 2, 3, "Vowel Counter"}, {k_brk, 4, 4, 5, "Bracket Checker"},
    {k_gcd, 5, 2, 3, "GCD and LCM"}, {k_seq, 5, 3, 5, "Recurrence Sequence"},
    {k_grade, 9, 0, 1, "Student Grade Classification"}, {k_bill, 9, 1, 2, "Electricity Bill Calculator"},
    {k_atm, 9, 1, 3, "ATM Withdrawal Validator"}, {k_tri, 9, 2, 3, "Triangle Classification"},
    {k_digits, 10, 0, 1, "Digit Analysis"}, {k_stars, 10, 1, 2, "Star Patterns"}, {k_euclid, 10, 1, 2, "Euclid's Algorithm Trace"},
    {k_primes, 10, 2, 3, "Primes in a Range"}, {k_guess, 10, 2, 3, "Guess the Secret Number"},
    {k_stats, 3, 2, 3, "Class Test Statistics"}, {k_search, 3, 2, 3, "Linear Search with Counting"}, {k_dedupe, 3, 2, 4, "Remove Duplicates"},
    {k_rotate, 3, 3, 4, "Rotate an Array"}, {k_bubble, 3, 3, 5, "Bubble Sort with Early Exit"}, {k_kadane, 3, 4, 5, "Maximum Subarray Sum"},
    {k_caesar, 4, 2, 3, "Caesar Cipher"},
    {k_diag, 11, 3, 4, "Matrix Diagonal Analysis"}, {k_spiral, 11, 3, 5, "Spiral Traversal"}, {k_ttt, 11, 4, 5, "Tic-Tac-Toe Referee"},
    {k_stock, 12, 3, 5, "Stock Price Analysis"}, {k_twosum, 12, 4, 5, "Two-Sum"}, {k_rain, 12, 4, 5, "Rainwater Trapping"},
    {k_queue, 12, 4, 5, "Circular Queue"}, {k_roster, 12, 5, 5, "Student Analytics System"}};
#define NTH ((int)(sizeof TTH / sizeof TTH[0]))
#define NCD ((int)(sizeof TCD / sizeof TCD[0]))
#define NTOPIC 12
static const char *TOPIC[NTOPIC] = {"Operators & Types", "Control Flow", "Arrays", "Strings", "Functions & Recursion", "Pointers",
    "Structs & Layout", "Bitwise & Macros", "Conditions & Decisions", "Loops & Patterns", "Matrices & Grids", "Algorithms & DP"};
static const char *TN[6] = {"Basic", "Easy", "Medium", "Hard", "Expert", "Expert++"};
static const int TLO[6] = {1, 11, 21, 41, 61, 81}, THI[6] = {10, 20, 40, 60, 80, 100}, TLIM[6] = {600, 600, 1200, 7200, 7200, 7200};

/* templates usable for (tier, topic), easiest first. topic 0 = whole curriculum: only templates made for that level.
 * A single topic: every template within LEVEL_WINDOW levels of the tier; if the topic has nothing that close, just its
 * closest templates, so every module still has questions at every level.
 * (The window used to be measured from the closest template instead of from the tier. In a topic with no template near the
 * tier it kept growing and pulled in problems from far below, so Expert++ opened with a Basic problem and neighbouring
 * levels ended up with the same pool, hence the same questions. Use 1 instead of 2 to separate the levels even more.) */
#define LEVEL_WINDOW 2
static int pool(const TT *t, int n, int tier, int topic, int *out) {
    int i, j, k = 0, best = 99, d[64];
    for (i = 0; i < n; i++) { d[i] = tier < t[i].lo ? t[i].lo - tier : tier > t[i].hi ? tier - t[i].hi : 0; if ((!topic || t[i].topic == topic) && d[i] < best) best = d[i]; }
    for (i = 0; i < n; i++) if ((!topic || t[i].topic == topic) && d[i] <= (topic ? (best > LEVEL_WINDOW ? best : LEVEL_WINDOW) : 0)) out[k++] = i;
    for (i = 1; i < k; i++) { int x = out[i]; for (j = i - 1; j >= 0 && t[out[j]].lo > t[x].lo; j--) out[j + 1] = out[j]; out[j + 1] = x; }
    return k;
}

const char *meta(void) {                           /* levels and topics as JSON */
    char b[96]; int i;
    on = 0; OUT[0] = 0; put("{\"tiers\":[");
    for (i = 0; i < 6; i++) { sf(b, "%s{\"name\":\"%s\",\"from\":%d,\"to\":%d,\"limit\":%d}", i ? "," : "", TN[i], TLO[i], THI[i], TLIM[i]); put(b); }
    put("],\"topics\":[");
    for (int m = 0; m < NTOPIC; m++) { int a = 0, k = 0; for (i = 0; i < NTH; i++) a += TTH[i].topic == m + 1; for (i = 0; i < NCD; i++) k += TCD[i].topic == m + 1;
        sf(b, "%s{\"name\":\"%s\",\"t\":%d,\"c\":%d}", m ? "," : "", TOPIC[m], a, k); put(b); }
    put("]}"); return OUT;
}

/* all questions of one level, as a JSON array. track 0 = theory, 1 = coding, 2 = coding with the reference solution (Battle AI) */
const char *gen(int seed, int track, int tier, int topic) {
    const TT *tab = track == 0 ? TTH : TCD; int idx[64], n, cnt = THI[tier] - TLO[tier] + 1;
    S = (unsigned long long)(unsigned)seed * 2654435761ULL + 88172645463325252ULL;
    on = 0; OUT[0] = 0; put("[");
    n = pool(tab, track == 0 ? NTH : NCD, tier, topic, idx);
    for (int j = 0; n && j < cnt; j++) {
        int q = TLO[tier] + j, v = (q - 1) / 5, p = (j * n + rnd(0, cnt - 1)) / cnt; char b[48];
        const TT *tt = &tab[idx[p < n ? p : n - 1]];
        if (j) put(",");
        sf(b, "{\"n\":%d,\"topic\":%d,", q, tt->topic); put(b);
        if (track == 0) {
            int a = tt->f(CODE, v), pos = rnd(0, 3), d[3], k = 0;
            int c[10] = {a + 1, a - 1, a * 2, a + rnd(2, 9), a - rnd(2, 9), a + 10, a / 2, a + 3, a - 3, a + 100};
            for (int i = 0; i < 10 && k < 3; i++) { int ok = c[i] != a; for (int m = 0; m < k; m++) ok &= c[i] != d[m]; if (ok) d[k++] = c[i]; }
            put("\"kind\":\"theory\",\"text\":\"What does the program print? Assume all headers are included, a 64-bit Linux system, and well-defined code.\",\"code\":");
            putj(CODE); put(",\"opts\":[");
            for (int i = 0, m = 0; i < 4; i++) { char t[16]; sf(t, "%d", i == pos ? a : d[m++]); if (i) put(","); putj(t); }
            sf(b, "],\"ans\":%d}", pos); put(b);
        } else {
            nt = 0; tt->f(SOL, v);
            put("\"title\":"); putj(tt->title ? tt->title : ""); put(",\"kind\":\"code\",\"text\":"); putj(Q); put(",\"tests\":[");
            for (int i = 0; i < nt; i++) { if (i) put(","); put("{\"i\":"); putj(TI[i]); put(",\"o\":"); putj(TO[i]); put("}"); }
            put("]");
            if (track == 2) { put(",\"sol\":"); putj(SOL); }
            put("}");
        }
    }
    put("]"); return OUT;
}

#ifndef __wasm__
int main(int argc, char **argv) {
    if (argc < 4) { puts(meta()); return 0; }
    puts(gen(atoi(argv[1]), atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0));
    return 0;
}
#endif
