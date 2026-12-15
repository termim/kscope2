#!/bin/sh
# Test stand-in for dot (tst_callgraph, tst_calltree): ignores its arguments and
# prints the file named by $KSCOPE_FAKE_DOT_OUT.
cat "$KSCOPE_FAKE_DOT_OUT"
