/* log.c - logging helper.
 * Non-ASCII text for encoding checks: Grüße, naïve café, Привет, 日本語.
 */
#include <stdio.h>
#include "util.h"

void log_msg(const char *msg, int value)
{
	printf("%s: %d\n", msg, value);
}
