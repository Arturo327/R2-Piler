#!/bin/sh

# usage: tests/run_dwarf.sh <r2p> <dir>
# For each <name>_src.r2, compile with -g at -O0/-O2/-O3, assemble with gcc,
# check the DWARF sections and the patterns in <name>_checks.txt, run the
# program (exit code must match <name>_exit.txt, default 0), and verify that
# .debug_line maps the source file to at least one line.

bin="$1"; dir="$2"
tmp_asm=$(mktemp --suffix=.s); tmp_exe=$(mktemp)
tmp_info=$(mktemp); tmp_line=$(mktemp); tmp_sec=$(mktemp)
tmp_out=$(mktemp); tmp_err=$(mktemp)
trap 'rm -f "$tmp_asm" "$tmp_exe" "$tmp_info" "$tmp_line" "$tmp_sec" "$tmp_out" "$tmp_err"' EXIT

passed=0; failed=0

for src in "$dir"/*_src.r2; do
	[ -e "$src" ] || { echo "No tests found in $dir"; exit 1; }
	base=${src%_src.r2}
	name=${src##*/}; name=${name%_src.r2}
	want=0
	[ -f "${base}_exit.txt" ] && want=$(cat "${base}_exit.txt")
	ok=1

	levels="0 2 3"
	[ -f "${base}_opts.txt" ] && levels=$(cat "${base}_opts.txt")
	for olev in $levels; do
		"$bin" -g -n -O$olev "$src" -o "$tmp_asm" >"$tmp_out" 2>"$tmp_err"
		if [ $? -ne 0 ] || [ -s "$tmp_out" ] || [ -s "$tmp_err" ]; then
			echo "FAIL $name -O$olev: compile:"; cat "$tmp_out" "$tmp_err"; ok=0; break
		fi
		gcc "$tmp_asm" -o "$tmp_exe" 2>"$tmp_err" || {
			echo "FAIL $name -O$olev: gcc:"; cat "$tmp_err"; ok=0; break; }
		readelf -S "$tmp_exe" >"$tmp_sec" 2>/dev/null
		for sec in .debug_info .debug_abbrev .debug_line .debug_loc; do
			grep -q "$sec" "$tmp_sec" || { echo "FAIL $name -O$olev: missing $sec"; ok=0; }
		done
		[ "$ok" -eq 1 ] || break
		readelf --debug-dump=info "$tmp_exe" >"$tmp_info" 2>/dev/null
		[ -f "${base}_checks.txt" ] || { echo "FAIL $name: missing checks file"; ok=0; break; }
		while IFS= read -r pat; do
			[ -z "$pat" ] && continue
			grep -E "$pat" "$tmp_info" >/dev/null || {
				echo "FAIL $name -O$olev: missing '$pat' in .debug_info"; ok=0; }
		done < "${base}_checks.txt"
		[ "$ok" -eq 1 ] || break
		readelf --debug-dump=decodedline "$tmp_exe" >"$tmp_line" 2>/dev/null
		grep -q "$name" "$tmp_line" || {
			echo "FAIL $name -O$olev: source missing from line table"; ok=0; }
		"$tmp_exe"; code=$?
		[ "$code" -eq "$want" ] || {
			echo "FAIL $name -O$olev: exit $code, want $want"; ok=0; }
		[ "$ok" -eq 1 ] || break
	done

	if [ "$ok" -eq 1 ]; then
		echo "PASS $name"; passed=$((passed+1))
	else
		echo "FAIL $name"; failed=$((failed+1))
	fi
done

echo "$passed passed, $failed failed (DWARF sections, DIEs and line table)"
[ "$failed" -eq 0 ]
