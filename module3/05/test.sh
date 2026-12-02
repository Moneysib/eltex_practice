#!/bin/bash

DIR=$(cd "$(dirname "$0")" && pwd)
make -s -C "$DIR" || exit 1
PROD=$DIR/producer
CONS=$DIR/consumer

WORK=$(mktemp -d)
cd "$WORK" || exit 1
NAME=t$$
cleanup() {
    kill $(jobs -p) 2>/dev/null
    rm -rf "$WORK" /dev/shm/$NAME /dev/shm/sem.${NAME}_sem
}
trap cleanup EXIT

ok=0; bad=0
report() { if [ "$1" -eq 0 ]; then echo "[OK]   $2"; ok=$((ok+1)); else echo "[FAIL] $2"; bad=$((bad+1)); fi; }
has()  { grep -q -- "$2" "$1"; report $? "$3"; }
alive() { kill -0 "$1" 2>/dev/null; }
# ждем завершения процесса не дольше $2 секунд
wait_end() { for _ in $(seq $(($2 * 10))); do alive "$1" || return 0; sleep 0.1; done; return 1; }

echo "== Некорректные запуски =="
for args in "" "a b c" "a/b" "$NAME abc" "$NAME 10" "$NAME 99999999"; do
    "$PROD" $args >/dev/null 2>&1; [ $? -eq 2 ]; report $? "producer, аргументы '$args': код 2"
done
"$CONS" >/dev/null 2>&1; [ $? -eq 2 ]; report $? "consumer без аргументов: код 2"
"$CONS" a/b >/dev/null 2>&1; [ $? -eq 2 ]; report $? "consumer, имя с '/': код 2"
"$CONS" $NAME >/dev/null 2>&1; [ $? -eq 1 ]; report $? "consumer без производителя: код 1"

echo "== Производитель и три потребителя =="
"$PROD" $NAME 400 > p.log 2>&1 & P=$!
sleep 0.3
"$PROD" $NAME 400 >/dev/null 2>&1; [ $? -eq 1 ]; report $? "второй производитель не запускается (код 1)"
"$CONS" $NAME > c1.log 2>&1 & C1=$!
"$CONS" $NAME > c2.log 2>&1 & C2=$!
"$CONS" $NAME > c3.log 2>&1 & C3=$!
wait_end $P 30; report $? "производитель завершился"
wait $P; report $? "производитель вернул 0"
for c in $C1 $C2 $C3; do wait_end $c 10; done
alive $C1 || alive $C2 || alive $C3; [ $? -ne 0 ]; report $? "все потребители завершились"
has p.log "память исчерпана"       "производитель сообщил об исчерпании памяти"
has p.log "все наборы обработаны"  "производитель дождался обработки"

# каждый набор обработан ровно один раз и min/max верны
sets=$(grep -c "Производитель: смещение" p.log)
done_cnt=$(cat c1.log c2.log c3.log | grep -c "min=")
[ "$sets" -gt 1 ] && [ "$sets" -eq "$done_cnt" ]
report $? "наборов создано $sets, обработано $done_cnt"

wrong=0
while read -r line; do
    off=$(echo "$line" | sed -n 's/.*смещение \([0-9]*\),.*/\1/p')
    n=$(echo "$line" | sed -n 's/.*чисел \([0-9]*\):.*/\1/p')
    nums=${line##*: }
    min=$(echo $nums | tr ' ' '\n' | sort -n | head -1)
    max=$(echo $nums | tr ' ' '\n' | sort -n | tail -1)
    cat c1.log c2.log c3.log | grep -q "смещение $off, чисел $n, min=$min, max=$max$" || wrong=$((wrong+1))
done < <(grep "Производитель: смещение" p.log)
[ "$wrong" -eq 0 ]; report $? "min/max всех наборов найдены правильно"

n_work=0
for f in c1.log c2.log c3.log; do grep -q "min=" $f && n_work=$((n_work+1)); done
[ "$n_work" -ge 2 ]; report $? "наборы разделились между потребителями ($n_work из 3)"
"$CONS" $NAME >/dev/null 2>&1; [ $? -eq 1 ]; report $? "память и семафор удалены производителем"
[ -z "$(ls /dev/shm | grep $NAME)" ]; report $? "в /dev/shm ничего не осталось"

echo "== Завершение производителя по SIGINT =="
"$PROD" $NAME 100000 > p.log 2>&1 & P=$!
sleep 0.5
"$CONS" $NAME > c1.log 2>&1 & C1=$!
sleep 1
kill -INT $P
wait_end $P 5; report $? "производитель завершился по SIGINT"
has p.log "завершение по сигналу" "производитель сообщил о завершении"
wait_end $C1 5; report $? "потребитель доработал остаток и завершился"
has c1.log "завершил работу"      "потребитель корректно отключился"
"$CONS" $NAME >/dev/null 2>&1; [ $? -eq 1 ]; report $? "память и семафор удалены после SIGINT"

echo
echo "Пройдено: $ok, провалено: $bad"
[ "$bad" -eq 0 ]