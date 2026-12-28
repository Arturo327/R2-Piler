#!/bin/sh

# usage: tests/run_tracked_oracle.sh <r2p> <dir>
# Tracked-mode oracle: each asm fixture that uses 'defer' or a class is
# compiled at -O0 and -O2 with automatic destruction enabled, linked with
# ASan and run. The exit code must match the fixture's expected code and
# there must be no sanitizer report (double-free, use-after-free) and no
# compiler failure. Leak detection is off: the tracked analysis may
# legitimately give up on unprovable values.

bin="$1"; dir="$2"
passed=0; failed=0; skipped=0
tmp_asm=$(mktemp --suffix=.s); tmp_exe=$(mktemp)
tmp_err=$(mktemp); tmp_out=$(mktemp); tmp_run=$(mktemp)
trap 'rm -f "$tmp_asm" "$tmp_exe" "$tmp_err" "$tmp_out" "$tmp_run"' EXIT

check_one() {
	opt="$1"; src="$2"; want="$3"
	set --
	if [ -f "${src%_src.r2}_args.txt" ]; then
		while IFS= read -r arg; do set -- "$@" "$arg"; done < "${src%_src.r2}_args.txt"
	fi
	ok=1
	"$bin" -p std "$opt" "$src" -o "$tmp_asm" --no-r2i >"$tmp_out" 2>"$tmp_err"
	if [ $? -ne 0 ]; then
		echo "FAIL $src $opt: r2p exited nonzero"; cat "$tmp_err"; return 1
	fi
	if ! gcc -fsanitize=address "$tmp_asm" -o "$tmp_exe" 2>"$tmp_err"; then
		echo "FAIL $src $opt: gcc -fsanitize=address failed:"; cat "$tmp_err"; return 1
	fi
	ASAN_OPTIONS=detect_leaks=0 timeout 10 "$tmp_exe" "$@" >"$tmp_out" 2>"$tmp_run"
	code=$?
	if [ "$code" -eq 124 ]; then
		echo "FAIL $src $opt: binary timed out after 10s"; return 1
	fi
	if grep -q "AddressSanitizer" "$tmp_run"; then
		echo "FAIL $src $opt: AddressSanitizer report:"; cat "$tmp_run"; return 1
	fi
	if [ "$code" -ne "$want" ]; then
		echo "FAIL $src $opt: exit $code, want $want"; return 1
	fi
	return 0
}

for src in "$dir"/*_src.r2; do
	[ -e "$src" ] || { echo "No tests found in $dir"; exit 1; }
	base=${src%_src.r2}
	grep -qE '\bdefer\b|\bclass\b' "$src" || { skipped=$((skipped + 1)); continue; }
	[ -f "${base}_exit.txt" ] || { skipped=$((skipped + 1)); continue; }
	want=$(cat "${base}_exit.txt")
	ok=1
	for opt in -O0 -O1 -O2 -O3; do
		check_one "$opt" "$src" "$want" || ok=0
	done
	if [ "$ok" -eq 1 ]; then passed=$((passed + 1)); else failed=$((failed + 1)); fi
done
echo "$passed passed, $failed failed, $skipped skipped (tracked oracle)"
[ "$failed" -eq 0 ]
