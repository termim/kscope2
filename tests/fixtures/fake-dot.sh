#!/bin/sh
# Test stand-in for dot (tst_callgraph, tst_calltree, tst_application): ignores its
# arguments and prints the file named by $KSCOPE_FAKE_DOT_OUT. When that is unset it
# prints a minimal plain graph with shell built-ins only, which passes the check of
# KScope (dot -Tplain, also with an empty PATH).
if [ -z "$KSCOPE_FAKE_DOT_OUT" ]; then
	echo "graph 1 1 1"
	echo "stop"
	exit 0
fi
cat "$KSCOPE_FAKE_DOT_OUT"
