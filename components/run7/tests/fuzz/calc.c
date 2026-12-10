// SPDX-License-Identifier: MIT
// Fuzz target: the calculator, with what can be typed into the field.

#include "engine.h"

#include "../../src/calc.c"

const char *const fuzz_seeds[] = { "2+3*4", "=sqrt(2)", "(1,5+2)^2", "sin(pi/2)", "-(-3)!", "2^-0.5", "1e308*10", "10/0",
                                   "((((((1))))))", "3 mod 2", "0x1F", "pi",
                                   // A number that filled the buffer before its exponent overflowed it
                                   "1+111111111111111111111111111111111111111111111111111111111111111e-5",
                                   "1+111111111111111111111111111111111111111111111111111111111111e-12345", NULL };
const char *const fuzz_dictionary[] = { "(", ")", "+", "-", "*", "/", "^", "!", "%", ",", ".", "=", "e", "E", "pi", "sqrt", "sin",
                                        "cos", "tan", "log", "ln", "abs", "mod", "0x", "1e999", "999999999999999999999", " ", NULL };
const size_t fuzz_max_size = 512;

void fuzz_init(void)
{
}

void fuzz_one(const uint8_t *data, size_t size)
{
    // The field holds UTF-8 only
    g_autofree char *text = g_utf8_make_valid((const char *)data, (gssize)size);
    char *result = NULL;
    if (calc_eval(text, &result))
    {
        if (!result || !g_utf8_validate(result, -1, NULL))
            fuzz_fail("the calculator gave no result, or one that is not UTF-8");
    }
    g_free(result);
}
