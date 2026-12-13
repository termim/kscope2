#!/bin/sh
# Test stand-in for cscope (tst_queryviews, tst_lists): ignores its arguments and
# prints the file named by $KSCOPE_FAKE_CSCOPE_OUT. When $KSCOPE_FAKE_CSCOPE_LOG is
# set, each call appends its arguments there, so a test can count queries.
if [ -n "$KSCOPE_FAKE_CSCOPE_LOG" ]; then
	echo "$*" >> "$KSCOPE_FAKE_CSCOPE_LOG"
fi
cat "$KSCOPE_FAKE_CSCOPE_OUT"
