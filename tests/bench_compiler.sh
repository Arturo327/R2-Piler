#!/bin/sh
# Mide tiempo y memoria de r2p (no del assembly generado).
# Uso: tests/bench_compiler.sh [binario] [etiqueta]
# Los resultados se escriben en stdout; con etiqueta también en
# /tmp/opencode/r2bench_<etiqueta>.txt
set -eu
export LC_ALL=C

BIN=${1:-build/r2p}
LABEL=${2:-}
RUNS=${RUNS:-5}
NFUN=${NFUN:-400}
OUT=/tmp/opencode/r2bench

mkdir -p "$OUT/modules"

gen_source ()
{
	awk -v n="$NFUN" '
	BEGIN {
		print "pub fn main() : i64 {"
		print "    var acc : i64 = 0;"
		print "    for (var i : i64 = 0; i < 200; i++) {"
		print "        acc = acc + i;"
		print "    }"
		print "    return acc;"
		print "}"
		for (k = 0; k < n; k++) {
			print ""
			print "pub fn f" k "(a : i64, b : i64) : i64 {"
			print "    var x : i64 = a + b + " k ";"
			print "    if (x > 0) { x = x * 2; } else { x = x - 1; }"
			print "    return x;"
			print "}"
		}
	}' > "$OUT/big.r2"
	awk -v n="$NFUN" '
	BEGIN {
		for (k = 0; k < n; k++)
			print "pub fn bad" k "() : i64 { return missing_symbol_" k "; }"
	}' > "$OUT/errors.r2"
}

measure ()
{
	name=$1
	shift
	: > "$OUT/ms.txt"
	: > "$OUT/rss.txt"
	i=0
	while [ "$i" -lt "$RUNS" ]; do
		start=$(date +%s%N)
		"$@" > /dev/null 2> /dev/null || true
		end=$(date +%s%N)
		echo $(( (end - start) / 1000000 )) >> "$OUT/ms.txt"
		LC_ALL=C /usr/bin/time -f '%M' -o "$OUT/rss.txt" -a \
			"$@" > /dev/null 2> /dev/null || true
		i=$((i + 1))
	done
	awk -v n="$name" '
	FNR == NR {
		if (FNR == 1 || $1 < ms) ms = $1
		next
	}
	/^[0-9]/ {
		if (!seen || $1 > kbs) kbs = $1
		seen++
	}
	END { printf "%-8s %7d ms min  %8d KB max RSS\n", n, ms, kbs }
	' "$OUT/ms.txt" "$OUT/rss.txt"
}

gen_source
{
	echo "== r2p benchmark ($NFUN functions, $RUNS runs) =="
	measure tokens "$BIN" --dump-tokens "$OUT/big.r2"
	measure sema "$BIN" --dump-symbols "$OUT/big.r2"
	measure full "$BIN" -m "$OUT/modules" "$OUT/big.r2" -o "$OUT/big.s"
	measure errors "$BIN" --dump-symbols "$OUT/errors.r2"
} | tee ${LABEL:+"$OUT/../r2bench_$LABEL.txt"}
