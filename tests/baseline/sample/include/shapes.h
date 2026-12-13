/* shapes.h - shape model and area functions. */
#ifndef SHAPES_H
#define SHAPES_H

#include "config.h"

struct shape {
	int kind;
	int size;
};

typedef int (*area_fn)(const struct shape *s);

int square_area(const struct shape *s);
int rect_area(const struct shape *s);
int compute_area(const struct shape *s);
int factorial(int n);
int is_even(int n);
int is_odd(int n);

#endif /* SHAPES_H */
