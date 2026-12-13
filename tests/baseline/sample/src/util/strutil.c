/* strutil.c - string and counting helpers. */
#include <string.h>
#include "util.h"

int count_items(const int *items, int n)
{
	int i, c = 0;

	for (i = 0; i < n; i++)
		if (items[i] != 0)
			c++;
	return c;
}

/* Differs from count_items only by case (case-insensitive query target). */
int Count_Items(const int *items, int n)
{
	return n - count_items(items, n);
}

void str_reverse(char *s)
{
	size_t i, len = strlen(s);

	for (i = 0; i < len / 2; i++) {
		char t = s[i];

		s[i] = s[len - 1 - i];
		s[len - 1 - i] = t;
	}
}
