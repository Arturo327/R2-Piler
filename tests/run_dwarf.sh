#!/bin/sh

# usage: tests/run_dwarf.sh <r2p> <dir>
# For each <name>_src.r2, compile with -g at -O0/-O2/-O3, assemble with gcc,
# check the DWARF sections and the patterns in <name>_checks.txt, run the
# program (exit code must match <name>_exit.txt, default 0), and verify that
# .debug_line maps the source file to at least one line.
#
# Optional fixture files:
#   <name>_opts.txt        opt levels (default: "0 2 3")
#   <name>_checks.txt      grep -E patterns over `readelf --debug-dump=info`
#   <name>_lines.txt       source lines cross-checked with addr2line
#   <name>_gdb.txt         gdb script ('@SRC@' expands to the fixture source)
#   <name>_gdb_expect.txt  grep -E patterns over the gdb output
#   <name>_gdb_opt.txt     opt level used for gdb (default: first of _opts)

bin="$1"; dir="$2"
[ -n "$dir" ] || dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/dwarf
[ -x "$bin" ] || { echo "usage: $0 <path-to-r2p> [fixture-dir]"; exit 1; }
[ -d "$dir" ] || { echo "No tests found in $dir"; exit 1; }
bin=$(cd "$(dirname "$bin")" && pwd)/$(basename "$bin")
export LC_ALL=C

tmp_asm=$(mktemp --suffix=.s); tmp_exe=$(mktemp)
tmp_info=$(mktemp); tmp_line=$(mktemp); tmp_sec=$(mktemp)
tmp_out=$(mktemp); tmp_err=$(mktemp); tmp_gdb=$(mktemp)
trap 'rm -f "$tmp_asm" "$tmp_exe" "$tmp_info" "$tmp_line" "$tmp_sec" \
	"$tmp_out" "$tmp_err" "$tmp_gdb"' EXIT

passed=0; failed=0

pass() { echo "PASS $1"; passed=$((passed+1)); }
fail() { echo "FAIL $1"; failed=$((failed+1)); }
show() { [ -s "$1" ] && sed 's/^/  /' "$1"; return 0; }

run_valgrind() { # exe want
	[ -n "$(command -v valgrind)" ] || return 0
	valgrind -q --error-exitcode=99 --leak-check=no "$1" \
		>/dev/null 2>"$tmp_err"
	code=$?
	[ "$code" -eq "$2" ] && return 0
	echo "  valgrind exit $code, want $2"
	show "$tmp_err"
	return 1
}

run_gdb() { # base src exe
	[ -f "${1}_gdb.txt" ] || return 0
	[ -n "$(command -v gdb)" ] || return 0
	if [ ! -f "${1}_gdb_expect.txt" ]; then
		echo "  missing ${1}_gdb_expect.txt"
		return 1
	fi
	{
		echo 'set confirm off'
		echo 'set pagination off'
		echo 'set debuginfod enabled off'
		sed "s|@SRC@|$2|g" "${1}_gdb.txt"
	} >"$tmp_gdb"
	gdb -q -batch -nx -x "$tmp_gdb" "$3" >"$tmp_out" 2>&1
	ok=1
	while IFS= read -r pat; do
		[ -z "$pat" ] && continue
		grep -E "$pat" "$tmp_out" >/dev/null || {
			echo "  gdb missing '$pat'"
			ok=0
		}
	done <"${1}_gdb_expect.txt"
	[ "$ok" -eq 1 ] && return 0
	show "$tmp_out"
	return 1
}

run_addrline() { # base exe
	[ -f "${1}_lines.txt" ] || return 0
	[ -n "$(command -v addr2line)" ] || return 0
	readelf --debug-dump=decodedline "$2" >"$tmp_line" 2>/dev/null
	ok=1
	while IFS= read -r ln; do
		[ -z "$ln" ] && continue
		addr=$(awk -v want="$ln" \
			'$2 == want && $3 ~ /^0x/ { print $3; exit }' "$tmp_line")
		if [ -z "$addr" ]; then
			echo "  addr2line: no address for line $ln"
			ok=0
			continue
		fi
		got=$(addr2line -e "$2" -f "$addr" 2>/dev/null | tail -1)
		case "$got" in
		*":$ln") ;;
		*) echo "  addr2line: line $ln -> '$got'"; ok=0 ;;
		esac
	done <"${1}_lines.txt"
	[ "$ok" -eq 1 ]
}

run_tools() { # base src want
	[ "$ok" -eq 1 ] || return 0
	tlev=0
	[ -f "${1}_gdb_opt.txt" ] && tlev=$(cat "${1}_gdb_opt.txt")
	"$bin" -g -n -O$tlev "$2" -o "$tmp_asm" >"$tmp_out" 2>"$tmp_err"
	if [ $? -ne 0 ] || [ -s "$tmp_out" ] || [ -s "$tmp_err" ]; then
		echo "  tools compile -O$tlev:"; show "$tmp_out"; show "$tmp_err"
		return 1
	fi
	gcc "$tmp_asm" -o "$tmp_exe" 2>"$tmp_err" || {
		echo "  tools gcc:"; show "$tmp_err"; return 1; }
	run_valgrind "$tmp_exe" "$3" || return 1
	run_gdb "$1" "$2" "$tmp_exe" || return 1
	run_addrline "$1" "$tmp_exe" || return 1
	return 0
}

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
		for sec in .debug_info .debug_abbrev .debug_line; do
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
		run_tools "$base" "$src" "$want" || ok=0
	fi

	if [ "$ok" -eq 1 ]; then
		pass "$name"
	else
		fail "$name"
	fi
done

echo "$passed passed, $failed failed (DWARF sections, DIEs, line table, gdb/addr2line/valgrind)"
[ "$failed" -eq 0 ]