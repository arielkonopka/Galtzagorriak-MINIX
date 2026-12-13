#!/bin/sh
# A stand-in for `ble` in the tagcan host test: one iTAG heard by a scan; a
# beep as TCMODE says (ok, fail, hang).
case "$1" in
scan)	printf '\004\076\022\002\001\000\000\001\002\003\004\005\006\006\005\011iTAG\316'
	exit 0 ;;
beep)	case "$TCMODE" in
	fail)	echo "ble: it did not answer the connection" >&2; exit 1 ;;
	hang)	exec sleep 60 ;;
	*)	sleep 1; exit 0 ;;
	esac ;;
esac
exit 2
