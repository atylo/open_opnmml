#!/bin/sh
# Builds and runs verify/warn_test.cpp (the compiler's warnings), tests how the command-line tools show them, then the mutation tests.
#
#   sh verify/warn_test.sh                 build, run the test, test the tools, break the warning code in many ways: every break must be caught
#   sh verify/warn_test.sh --no-mutants    only the tests
#   SANITIZE=1 sh verify/warn_test.sh      also build the test with -fsanitize=address,undefined (Linux; not available in MSYS2)
#   MUT_FROM=1 MUT_TO=14 sh verify/warn_test.sh   only that slice of the mutants (numbered in the order they are listed)
#   CXX=...                                another compiler
#
# No sound card and no original DLL needed.  The compiler itself (that the warnings change nothing about what is compiled) is tested against the
# original DLL by compile_boundary.py, compile_fuzz.py and song_fuzz.py.
cd "$(dirname "$0")" || exit 1
CXX=${CXX:-g++}
FLAGS="-std=c++11 -O1 -g -Wall -Wextra -I.."
[ -n "$SANITIZE" ] && FLAGS="$FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined"
mkdir -p obj || exit 1

echo "== the warning test"
$CXX $FLAGS -o obj/warn_test warn_test.cpp ../mmlcomp.cpp || exit 1
timeout 600 ./obj/warn_test .. >obj/real.log 2>&1; rc=$?
tail -3 obj/real.log
[ "$rc" = 0 ] || { echo "THE TEST FAILS ON THE REAL COMPILER:"; grep FAIL obj/real.log; exit 1; }

echo
echo "== the warnings in the tools (always on: there is no switch)"
( cd .. && make mmlplay mmldump mmltrace >/dev/null 2>&1 ) || { echo "cannot build the tools"; exit 1; }
T=obj/tooltest; mkdir -p $T
printf 'A\tcdef\r\nprose that is ignored\r\nB\tefg\r\n' > $T/w.mus          # one warning, compiles
printf 'prose\r\nA\tz\r\n' > $T/e.mus                                       # a warning and an error
printf 'A\tcdef\r\nB\tefg\r\n' > $T/c.mus                                   # clean
bad=0
chk() { if [ "$2" = "$3" ]; then echo "  ok   $1"; else echo "  FAIL $1 (expected '$3', got '$2')"; bad=$((bad + 1)); fi; }
../mmldump $T/w.mus >obj/out.txt 2>obj/err.txt;    chk "mmldump: exit status 0 (a warning is not an error)" "$?" 0
chk "mmldump: the warning is on stderr, with file:line:column" "$(grep -c "w.mus:2:1: warning:" obj/err.txt)" 1
chk "mmldump: nothing about it on stdout" "$(grep -c warning obj/out.txt)" 0
../mmldump $T/c.mus >/dev/null 2>obj/err.txt;      chk "mmldump on a clean file: silent" "$(wc -c < obj/err.txt | tr -d ' ')" 0
../mmldump $T/e.mus >/dev/null 2>obj/err.txt;      chk "mmldump on a failing file: exit status 1" "$?" 1
chk "the warning comes before the error" "$(head -1 obj/err.txt | grep -c 'warning:')$(tail -1 obj/err.txt | grep -c 'error:')" 11
../mmltrace $T/w.mus -t 10 >/dev/null 2>obj/err.txt; chk "mmltrace: the warning is printed" "$(grep -c 'w.mus:2:1: warning:' obj/err.txt)" 1
../mmltrace $T/c.mus -t 10 >/dev/null 2>obj/err.txt; chk "mmltrace on a clean file: no warning (its own summary line is on stderr too)" "$(grep -c warning obj/err.txt)" 0
../mmlplay $T/w.mus obj/o.wav -t 1 >obj/out.txt 2>obj/err.txt; chk "mmlplay (no debug mode needed): exit status 0" "$?" 0
chk "mmlplay: the warning is on stderr" "$(grep -c 'w.mus:2:1: warning:' obj/err.txt)" 1
chk "mmlplay without -d: no debug summary line" "$(grep -c 'compiler warnings' obj/out.txt)" 0
../mmlplay $T/w.mus obj/o.wav -d -t 1 >obj/out.txt 2>obj/err.txt; chk "mmlplay -d: the debug summary counts the warning" "$(grep -c 'compiler warnings: 1' obj/out.txt)" 1
../mmlplay $T/c.mus obj/o.wav -d -t 1 >obj/out.txt 2>obj/err.txt; chk "mmlplay -d on a clean file: 'none'" "$(grep -c 'compiler warnings: none' obj/out.txt)" 1
../mmlplay $T/c.mus obj/o.wav -t 1 >/dev/null 2>obj/err.txt;      chk "mmlplay on a clean file: no warning" "$(grep -c warning obj/err.txt)" 0
for tool in mmldump mmltrace mmlplay; do
    ../$tool -W $T/w.mus >/dev/null 2>obj/err.txt; chk "$tool -W: there is no such switch any more (exit status 2)" "$?" 2
    ../$tool --help >obj/out.txt 2>&1;             chk "$tool --help does not mention a warnings switch" "$(grep -c -- '--warnings' obj/out.txt)" 0
done
../mmlplay -d --help >obj/out.txt 2>&1;           chk "mmlplay -d --help does not mention it either" "$(grep -c -- '--warnings' obj/out.txt)" 0
[ "$bad" = 0 ] || { echo "$bad tool checks failed"; exit 1; }
[ "$1" = "--no-mutants" ] && exit 0

missed=0; total=0
idx=0
mutant() {   # name, sed expression for mmlcomp.cpp   (MUT_FROM / MUT_TO run only a slice of the mutants, e.g. MUT_FROM=1 MUT_TO=14)
    idx=$((idx + 1))
    if [ "$idx" -lt "${MUT_FROM:-1}" ] || [ "$idx" -gt "${MUT_TO:-9999}" ]; then return; fi
    total=$((total + 1))
    sed "$2" ../mmlcomp.cpp > obj/mmlcomp_mut.cpp
    if cmp -s ../mmlcomp.cpp obj/mmlcomp_mut.cpp; then echo "  ?? $1: the edit did not apply (mmlcomp.cpp changed?)"; missed=$((missed + 1)); return; fi
    if ! $CXX $FLAGS -o obj/warn_mut warn_test.cpp obj/mmlcomp_mut.cpp 2>obj/mut_build.log; then echo "  ?? $1: does not compile"; missed=$((missed + 1)); return; fi
    timeout 300 ./obj/warn_mut .. >obj/mut.log 2>&1
    if [ $? = 0 ]; then echo "  NOT CAUGHT  $1"; missed=$((missed + 1))
    else n=$(grep -c FAIL obj/mut.log); echo "  caught      $1   ($n failed checks$( [ "$n" = 0 ] && echo ', crashed or hung'))"; fi
}
echo
echo "== mutation tests (each line breaks the warning code of mmlcomp.cpp in one way; the test must notice)"
mutant "unknown directives are not reported"             's/if (!skipTail) {  /if (false) {  /'
mutant "text after #machine is not reported"             's/if (!stop) extraText(cur - 1 + valueLen, cur, col, "machine", line);//'
mutant "text after #octave is not reported"              's/if (!stop) extraText(cur, cur, col, "octave", line);//'
mutant "text after #total_offset is not reported"        's/if (!stop) extraText(cur, cur, col - 1, "total_offset", line);.*$//'
mutant "the column after #total_offset is off by one"    's/extraText(cur, cur, col - 1, "total_offset", line)/extraText(cur, cur, col, "total_offset", line)/'
mutant "a comment after a directive value is reported"   's/if (q\[0\] == .\/. \&\& (q\[1\] == .\/. || q\[1\] == .\*.)) return;//'
mutant "a title without quotes is not reported"          "s/if (c != '\"' \&\& c != '\\\\n' \&\& c != '\\\\r' \&\& c != 0) {/if (false) {/"
mutant "a title without a closing quote is not reported" "s/if (quoted \&\& \*cur != '\"') warn(/if (false) warn(/"
mutant "a letter right behind #title is not told apart"  "s/if (cur\[-2\] == ' ' || cur\[-2\] == '\\\\t')/if (true)/"
mutant "a stray @ is not reported"                       's/else warn(line, atCol, /else if (false) warn(line, atCol, /'
mutant "ignored text is not reported"                    's/} else if (!isBlank(c)) {/} else if (false) {/'
mutant "a CR counts as text (CRLF blank lines are reported)" "s/return c == ' ' || c == '\\\\t' || c == '\\\\r' || c == '\\\\n';/return c == ' ' || c == '\\\\t' || c == '\\\\n';/"
mutant "more than one warning for a line"                's/if (!force \&\& line == lastWarnLine) return;/if (false) return;/'
mutant "no limit to the number of warnings"              's/if ((int)S.warnings.size() >= Song::kMaxWarnings) { S.warningsDropped++; return; }//'
mutant "the dropped warnings are not counted"            's/{ S.warningsDropped++; return; }/{ return; }/'
mutant "a last line without a newline is not reported"   's/if (st == 1) warn(chanLine/if (false) warn(chanLine/'
mutant "an unclosed definition is not reported"          's/else if (st == 4 || st == 5) warn(/else if (false) warn(/'
mutant "an unclosed block comment is not reported"       's/else if (st == 3) warn(cmtLine/else if (false) warn(cmtLine/'
mutant "a BOM is not reported"                           's/if ((unsigned char)text\[0\] == 0xEF/if (false \&\& (unsigned char)text[0] == 0xEF/'
mutant "a single slash gets the general message"         "s/if (\\*p == '\\/') {  /if (false) {  /"
mutant "the hint for an indented continuation is gone"   's/if (blankBefore \&\& p > lineBegin) m +=/if (false) m +=/'
mutant "an indented channel line is not recognised"      's/bool blankBefore = true;/bool blankBefore = false;/'
mutant "the start of a line is not tracked"              's/lineBegin = cur; }/}/'
mutant "a failed compile drops its warnings"             's/slot.warnings = work.warnings; slot.warningsDropped = work.warningsDropped;//'
mutant "warnings pile up over several compiles"          's/work.warnings.clear(); work.warningsDropped = 0;//'
mutant "the warning has no column"                       's/Warning w; w.line = line; w.column = column;/Warning w; w.line = line; w.column = 0;/'
mutant "tabs are shown as ?"                             "s/(ch == '\\\\t' ? ' ' : '?')/'?'/"
mutant "the text of a message is not cut"                's/if (n > max) r += "...";//'
echo
if [ "$missed" = 0 ]; then echo "all $total mutants caught"; else echo "$missed of $total mutants NOT caught"; exit 1; fi
