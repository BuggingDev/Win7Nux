// SPDX-License-Identifier: MIT

#include "calc.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    const char *p;
    bool error;
    int operators;  // a bare number is no calculation
} Parser;

static double expression(Parser *ps);

static void spaces(Parser *ps)
{
    while (*ps->p == ' ')
        ++ps->p;
}

// The next character, with × ÷ − as * / -
static int peek(Parser *ps)
{
    spaces(ps);
    const unsigned char *u = (const unsigned char *)ps->p;
    if (u[0] == 0xc3 && u[1] == 0x97)
        return '*';
    if (u[0] == 0xc3 && u[1] == 0xb7)
        return '/';
    if (u[0] == 0xe2 && u[1] == 0x88 && u[2] == 0x92)
        return '-';
    return *ps->p;
}

static void take(Parser *ps)
{
    const unsigned char *u = (const unsigned char *)ps->p;
    if (u[0] == 0xc3 && (u[1] == 0x97 || u[1] == 0xb7))
        ps->p += 2;
    else if (u[0] == 0xe2 && u[1] == 0x88 && u[2] == 0x92)
        ps->p += 3;
    else
        ps->p += 1;
}

static double number(Parser *ps)
{
    // A decimal comma is a decimal point: 1,5 is 1.5
    char digits[64];
    size_t n = 0;
    bool point = false;
    // Room is left for an exponent's 'e' and sign, and the NUL; what does not
    // fit stays in the text, which then does not parse
    while (n < sizeof digits - 3 && (g_ascii_isdigit(*ps->p) || ((*ps->p == '.' || *ps->p == ',') && !point)))
    {
        if (*ps->p == '.' || *ps->p == ',')
        {
            point = true;
            digits[n++] = '.';
        }
        else
        {
            digits[n++] = *ps->p;
        }
        ++ps->p;
    }
    // 1e3, 2.5E-4
    if ((*ps->p == 'e' || *ps->p == 'E') && (g_ascii_isdigit(ps->p[1]) || ((ps->p[1] == '-' || ps->p[1] == '+') && g_ascii_isdigit(ps->p[2]))))
    {
        digits[n++] = 'e';
        ++ps->p;
        if (*ps->p == '-' || *ps->p == '+')
            digits[n++] = *ps->p++;
        while (n < sizeof digits - 1 && g_ascii_isdigit(*ps->p))
            digits[n++] = *ps->p++;
    }
    digits[n] = '\0';
    if (n == 0 || strcmp(digits, ".") == 0)
    {
        ps->error = true;
        return 0;
    }
    return g_ascii_strtod(digits, NULL);
}

typedef double (*Function)(double);

static const struct
{
    const char *name;
    Function function;
} Functions[] = {
    { "sqrt", sqrt }, { "sin", sin }, { "cos", cos }, { "tan", tan }, { "asin", asin }, { "acos", acos }, { "atan", atan },
    { "ln", log }, { "log", log10 }, { "exp", exp }, { "abs", fabs }, { "round", round }, { "floor", floor }, { "ceil", ceil },
};

static double primary(Parser *ps)
{
    int c = peek(ps);
    if (c == '(')
    {
        take(ps);
        double v = expression(ps);
        if (peek(ps) == ')')
            take(ps);  // a missing last ) is forgiven while typing
        return v;
    }
    if (g_ascii_isdigit(c) || c == '.' || c == ',')
        return number(ps);
    if (g_ascii_isalpha(c))
    {
        char name[16];
        size_t n = 0;
        while (g_ascii_isalpha(*ps->p) && n < sizeof name - 1)
            name[n++] = g_ascii_tolower(*ps->p++);
        name[n] = '\0';
        if (strcmp(name, "pi") == 0)
            return G_PI;
        if (strcmp(name, "e") == 0)
            return G_E;
        for (size_t i = 0; i < G_N_ELEMENTS(Functions); ++i)
        {
            if (strcmp(name, Functions[i].name) != 0)
                continue;
            ps->operators++;
            if (peek(ps) != '(')
            {
                ps->error = true;
                return 0;
            }
            take(ps);
            double v = expression(ps);
            if (peek(ps) == ')')
                take(ps);
            return Functions[i].function(v);
        }
    }
    ps->error = true;
    return 0;
}

static double unary(Parser *ps);

static double power(Parser *ps)
{
    double base = primary(ps);
    if (peek(ps) == '^')
    {
        take(ps);
        ps->operators++;
        return pow(base, unary(ps));  // right to left: 2^3^2 is 2^9
    }
    return base;
}

static double unary(Parser *ps)
{
    int c = peek(ps);
    if (c == '-' || c == '+')
    {
        take(ps);
        double v = unary(ps);
        return c == '-' ? -v : v;
    }
    return power(ps);
}

static double term(Parser *ps)
{
    double v = unary(ps);
    while (!ps->error)
    {
        int c = peek(ps);
        if (c != '*' && c != '/' && c != '%')
            break;
        take(ps);
        ps->operators++;
        double right = unary(ps);
        v = c == '*' ? v * right : (c == '/' ? v / right : fmod(v, right));
    }
    return v;
}

static double expression(Parser *ps)
{
    double v = term(ps);
    while (!ps->error)
    {
        int c = peek(ps);
        if (c != '+' && c != '-')
            break;
        take(ps);
        ps->operators++;
        double right = term(ps);
        v = c == '+' ? v + right : v - right;
    }
    return v;
}

static char *format(double v)
{
    if (v == 0)
        return g_strdup("0");
    if (fabs(v) < 1e15 && v == floor(v))
        return g_strdup_printf("%.0f", v);
    char text[64];
    g_ascii_formatd(text, sizeof text, "%.12g", v);
    return g_strdup(text);
}

bool calc_eval(const char *text, char **result)
{
    const char *start = text;
    while (*start == ' ')
        ++start;
    bool forced = *start == '=';
    if (forced)
        ++start;
    if (!*start || (!strpbrk(start, "0123456789") && !strstr(start, "pi")))
        return false;
    Parser ps = { .p = start };
    double v = expression(&ps);
    spaces(&ps);
    if (ps.error || *ps.p || (!forced && ps.operators == 0) || isnan(v))
        return false;
    *result = isinf(v) ? g_strdup(v > 0 ? "∞" : "-∞") : format(v);
    return true;
}
