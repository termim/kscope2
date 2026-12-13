/* main.c - entry point of the KScope baseline sample. */
#include <stdio.h>
#include "config.h"
#include "shapes.h"
#include "util.h"

static int process_items(const struct shape *items, int n)
{
	int i, total = 0;

	log_msg("processing", n);
	for (i = 0; i < n; i++)
		total += compute_area(&items[i]);
	log_msg("total", total);
	log_msg("marker " BASELINE_MARKER, 0);
	return total;
}

static int run_app(void)
{
	struct shape items[MAX_ITEMS] = {
		{ 0, 2 }, { 1, 3 }, { 0, 4 }
	};
	int ids[] = { 1, 2, 3 };
	char name[] = "kscope";

	str_reverse(name);
	log_msg(name, count_items(ids, 3) + Count_Items(ids, 3));
	log_msg("factorial", factorial(5));
	log_msg("parity", is_even(7));
	return process_items(items, 3);
}

int main(void)
{
	return run_app() > 0 ? 0 : 1;
}
