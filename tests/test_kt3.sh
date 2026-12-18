#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror main/main.c -lm -o "$tmp/app"
"$tmp/app" main/telemetry.txt > "$tmp/out"
test "$(grep -c НОРМА "$tmp/out")" = 12
grep -q 'Всего инцидентов: 0' "$tmp/out"
test "$(sed -n 's/.*Q=\([^ ]*\).*/\1/p' "$tmp/out" | paste -sd ' ' -)" = "0.13155 -0.03546 -0.02345 0.01041 -0.03676 0.14465 0.01030 -0.03817 -0.02074 0.01019 0.06403 -0.02424"
"$tmp/app" main/telemetry.txt 2 > "$tmp/out"
test "$(grep -c НОРМА "$tmp/out")" = 9
echo '1;QUE;10;1;APP;10;1;LOG;0;7;LOG;0;7;QUE;80;7;APP;80' > "$tmp/data"
"$tmp/app" "$tmp/data" > "$tmp/out"
grep -q 'Инцидент 7: APP и QUE' "$tmp/out"
grep -q 'деление на ноль' "$tmp/out"
reject() {
    if "$tmp/app" "$tmp/data" 2>"$tmp/error"; then exit 1; fi
    grep -q "$1" "$tmp/error"
}
: > "$tmp/data"
reject Пустой
echo '1;BAD;2' > "$tmp/data"
reject Неизвестный
echo '1;APP;1oops' > "$tmp/data"
reject Неверное
echo '1;APP;2;1;APP;3' > "$tmp/data"
reject Повтор
echo '1;LOG;2' > "$tmp/data"
reject Неполный
awk 'BEGIN {for(i=1;i<=1000;i++) printf "%d;APP;1;%d;LOG;1;%d;QUE;1;",i,i,i}' > "$tmp/data"
"$tmp/app" "$tmp/data" >/dev/null
echo '1001;APP;1' >> "$tmp/data"
reject Переполнение
"$tmp/app" main/control.txt > "$tmp/control"
test "$(grep -c 'Q=' "$tmp/control")" = 15
grep -q 'Инцидент 6: APP и QUE' "$tmp/control"
grep -q 'Всего инцидентов: 1' "$tmp/control"
(cd main && printf '2\n1\n' | "$tmp/app") > "$tmp/menu"
grep -q 'Инцидент 6: APP и QUE' "$tmp/menu"
echo OK
