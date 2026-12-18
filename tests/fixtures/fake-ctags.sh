#!/bin/sh
# Test stand-in for ctags (tst_editor, tst_application): answers the check of KScope
# (--help, with shell built-ins only); otherwise ignores its arguments and prints the
# file named by $KSCOPE_FAKE_CTAGS_OUT (empty output when it is unset).
if [ "$1" = "--help" ]; then
	echo "  -n   Equivalent to --excmd=number."
	exit 0
fi
[ -n "$KSCOPE_FAKE_CTAGS_OUT" ] && cat "$KSCOPE_FAKE_CTAGS_OUT"
exit 0
