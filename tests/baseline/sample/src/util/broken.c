/* broken.c - built only by "make broken": one warning and one error. */
#include "util.h"

int broken_function(int x)
{
	int unused_variable;

	return x + undeclared_symbol;
}
