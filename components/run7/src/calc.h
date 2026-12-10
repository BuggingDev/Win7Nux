// SPDX-License-Identifier: MIT
// Run7: the calculator. "2+3*4", "=sqrt(2)", "(1,5+2)^2", "sin(pi/2)"

#pragma once

#include "run7.h"

// False when the text is no calculation; result is the formatted value
bool calc_eval(const char *text, char **result);
