#!/bin/sh
# Test stand-in for cscope (tst_queryviews, tst_lists, tst_application): answers the
# check of KScope (-V and -h, with shell built-ins only, as the check may run with an
# empty PATH); otherwise ignores its arguments and prints the file named by
# $KSCOPE_FAKE_CSCOPE_OUT. When $KSCOPE_FAKE_CSCOPE_LOG is set, each of these other
# calls appends its arguments there, so a test can count queries.
case "$1" in
-V)
	echo "cscope: version 15.9"
	exit 0
	;;
-h)
	echo "Usage: cscope [-bcCdehklLqRTuUvV] [-f file] [-F file] [-i file]"
	echo "-v            Be more verbose in line mode."
	echo "-V            Print the version number."
	exit 1
	;;
esac
if [ -n "$KSCOPE_FAKE_CSCOPE_LOG" ]; then
	echo "$*" >> "$KSCOPE_FAKE_CSCOPE_LOG"
fi
cat "$KSCOPE_FAKE_CSCOPE_OUT"
