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
	set --
	if [ -f "${base}_args.txt" ]; then
		while IFS= read -r arg; do set -- "$@" "$arg"; done < "${base}_args.txt"
	fi
	ok=1
	for opt in -O0 -O1 -O2 -O3; do
		one=1
		"$bin" -p std -X "$opt" "$src" -o "$tmp_asm" --no-r2i >"$tmp_out" 2>"$tmp_err"
		if [ $? -ne 0 ]; then
			echo "FAIL $src $opt: r2p -X exited nonzero"; cat "$tmp_err"; one=0
		fi
		if [ "$one" -eq 1 ]; then
			gcc -fsanitize=address "$tmp_asm" -o "$tmp_exe" 2>"$tmp_err"
			if [ $? -ne 0 ]; then
				echo "FAIL $src $opt: gcc -fsanitize=address failed:"; cat "$tmp_err"; one=0
			fi
		fi
		if [ "$one" -eq 1 ]; then
			ASAN_OPTIONS=detect_leaks=0 timeout 10 "$tmp_exe" "$@" \
				>"$tmp_out" 2>"$tmp_run"
			code=$?
			if [ "$code" -eq 124 ]; then
				echo "FAIL $src $opt: -X binary timed out after 10s"; one=0
			elif grep -q "AddressSanitizer" "$tmp_run"; then
				echo "FAIL $src $opt: AddressSanitizer report under -X:"; cat "$tmp_run"; one=0
			fi
		fi
		[ "$one" -eq 0 ] && ok=0
	done
	if [ "$ok" -eq 1 ]; then
		passed=$((passed + 1))
	else
		failed=$((failed + 1))
	fi
done
echo "$passed passed, $failed failed, $skipped skipped (-X oracle)"
[ "$failed" -eq 0 ]
