#!/bin/sh
# Test stand-in for ctags (tst_editor): ignores its arguments and prints the file
# named by $KSCOPE_FAKE_CTAGS_OUT (empty output when it is unset).
[ -n "$KSCOPE_FAKE_CTAGS_OUT" ] && cat "$KSCOPE_FAKE_CTAGS_OUT"
exit 0
