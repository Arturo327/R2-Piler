#!/bin/sh

# usage: tests/run_defer_oracle.sh <r2p> <dir>
# Differential oracle for -X (no automatic destruction): each asm fixture
# that uses 'defer' or a class is recompiled with -X, linked with ASan and
# run. Exit codes may differ from the tracked build by design (that is what
# -X means); what must hold is no compiler failure, no crash and no
# sanitizer report (double-free, use-after-free, SEGV). Leak detection is
# off: without automatic destruction, leaks are expected.

bin="$1"; dir="$2"
passed=0; failed=0; skipped=0
tmp_asm=$(mktemp --suffix=.s); tmp_exe=$(mktemp)
tmp_err=$(mktemp); tmp_out=$(mktemp); tmp_run=$(mktemp)
trap 'rm -f "$tmp_asm" "$tmp_exe" "$tmp_err" "$tmp_out" "$tmp_run"' EXIT

for src in "$dir"/*_src.r2; do
	[ -e "$src" ] || { echo "No tests found in $dir"; exit 1; }
	base=${src%_src.r2}
	grep -qE '\bdefer\b|\bclass\b' "$src" || { skipped=$((skipped + 1)); continue; }
	case "$src" in
	*/316_defer_body_escape_src.r2)
		# Reads @saved after p's last use, before the plain defer that
		# -X degrades it to would assign it at scope exit: a NULL deref
		# by -X design, not a destruction bug.
		skipped=$((skipped + 1)); continue ;;
	esac
	set --
	if [ -f "${base}_args.txt" ]; then
		while IFS= read -r arg; do set -- "$@" "$arg"; done < "${base}_args.txt"
	fi
	ok=1
	"$bin" -p std -X "$src" -o "$tmp_asm" --no-r2i >"$tmp_out" 2>"$tmp_err"
	if [ $? -ne 0 ]; then
		echo "FAIL $src: r2p -X exited nonzero"; cat "$tmp_err"; ok=0
	fi
	if [ "$ok" -eq 1 ]; then
		gcc -fsanitize=address "$tmp_asm" -o "$tmp_exe" 2>"$tmp_err"
		if [ $? -ne 0 ]; then
			echo "FAIL $src: gcc -fsanitize=address failed:"; cat "$tmp_err"; ok=0
		fi
	fi
	if [ "$ok" -eq 1 ]; then
		ASAN_OPTIONS=detect_leaks=0 timeout 10 "$tmp_exe" "$@" \
			>"$tmp_out" 2>"$tmp_run"
		code=$?
		if [ "$code" -eq 124 ]; then
			echo "FAIL $src: -X binary timed out after 10s"; ok=0
		elif grep -q "AddressSanitizer" "$tmp_run"; then
			echo "FAIL $src: AddressSanitizer report under -X:"; cat "$tmp_run"; ok=0
		fi
	fi
	if [ "$ok" -eq 1 ]; then
		passed=$((passed + 1))
	else
		failed=$((failed + 1))
	fi
done
echo "$passed passed, $failed failed, $skipped skipped (-X oracle)"
[ "$failed" -eq 0 ]
