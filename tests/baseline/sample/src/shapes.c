/* shapes.c - area computation, dispatched through a function pointer table. */
#include "shapes.h"

static area_fn area_table[] = { square_area, rect_area };

int square_area(const struct shape *s)
{
	return SQUARE(s->size);
}

int rect_area(const struct shape *s)
{
	return s->size * (s->size + 1);
}

int compute_area(const struct shape *s)
{
	area_fn fn = area_table[s->kind];

	return fn(s);
}

/* Direct recursion. */
int factorial(int n)
{
	return n <= 1 ? 1 : n * factorial(n - 1);
}

/* Mutual recursion: is_even <-> is_odd. */
int is_even(int n)
{
	return n == 0 ? 1 : is_odd(n - 1);
}

int is_odd(int n)
{
	return n == 0 ? 0 : is_even(n - 1);
}
