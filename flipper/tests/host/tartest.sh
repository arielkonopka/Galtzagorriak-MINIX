#!/bin/sh
# tar(1) from src/commands/simple/tar.c, built for the host under
# AddressSanitizer (review of the original code, 2026-11-28): a header from
# outside whose name has no null went past a 256-byte buffer on the stack,
# already when listing the archive.
#	sh tartest.sh <the host build of tar.c>
T=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' 0
fails=0
export ASAN_OPTIONS=detect_leaks=0	# tar keeps its link table until exit

res() {	# res ok-flag what
	if [ "$1" = 1 ]; then echo "  ok   $2"
	else echo "  FAIL $2"; fails=$((fails + 1)); fi
}

# A header of 512 bytes without a single null, the checksum right; then
# the same with the checksum wrong (tar xF and tF skip the check).
python3 -I - "$D" <<'PY'
import sys
d = sys.argv[1]
def hdr(fill):
    h = bytearray(fill * 512)
    h[148:156] = b' ' * 8
    h[148:156] = ('%06o' % sum(h)).encode() + b' ' + fill
    return bytes(h)
open(d + '/nonull.tar', 'wb').write(hdr(b'A') + b'B' * 1024 + bytes(1024))
bad = bytearray(hdr(b'/'))
bad[148:156] = b'7' * 8
open(d + '/badsum.tar', 'wb').write(bytes(bad) + b'C' * 1024 + bytes(1024))
PY

cd "$D" || exit 1
mkdir out
for a in nonull badsum; do
	for op in tf tvf tFf; do
		"$T" $op $a.tar >log 2>&1; r=$?
		ok=1; [ $r -gt 1 ] && ok=0
		grep -q 'AddressSanitizer\|runtime error' log && ok=0
		res $ok "tar $op $a.tar: no overrun (exit $r)"
	done
	(cd out && "$T" xFf ../$a.tar >../log 2>&1); r=$?
	ok=1; [ $r -gt 1 ] && ok=0
	grep -q 'AddressSanitizer\|runtime error' log && ok=0
	res $ok "tar xFf $a.tar: no overrun (exit $r)"
done

# Create, list and extract still work, with a path of 99 characters (the
# longest this tar takes) and a file name longer than the old namebuf[16].
mkdir -p src/sub
echo hello >src/sub/a.txt; echo x >src/b; echo long >src/sub/$(printf '%091d' 7)
"$T" cf t.tar src >log 2>&1; r=$?
res $([ $r = 0 ] && echo 1 || echo 0) "tar cf: an archive of a small tree"
"$T" tf t.tar >list 2>&1
res $(grep -q '^src/sub/a.txt$' list && grep -q '^src/b$' list && echo 1 || echo 0) \
	"tar tf: lists its members"
mkdir x && (cd x && "$T" xf ../t.tar >../log 2>&1)
res $(diff -r src x/src >/dev/null 2>&1 && echo 1 || echo 0) \
	"tar xf: the tree comes back the same"

# One character more is refused, not written past pathname[].
echo over >src/sub/$(printf '%092d' 7)
"$T" cf t2.tar src >log 2>&1; r=$?
ok=1; [ $r = 1 ] || ok=0
grep -q 'AddressSanitizer\|runtime error' log && ok=0
grep -q 'too long' log || ok=0
res $ok "tar cf: a path of 100 characters is refused (exit $r)"

[ $fails = 0 ] && echo "tartest: PASS" || echo "tartest: $fails FAILED"
exit $fails
