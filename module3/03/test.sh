#!/bin/bash

DIR=$(cd "$(dirname "$0")" && pwd)
make -s -C "$DIR" || exit 1
BIN=$DIR/chat

WORK=$(mktemp -d)
cd "$WORK" || exit 1
cleanup() {
    kill $(jobs -p) 2>/dev/null
    rm -rf "$WORK"
}
trap cleanup EXIT

ok=0; bad=0
report() { if [ "$1" -eq 0 ]; then echo "[OK]   $2"; ok=$((ok+1)); else echo "[FAIL] $2"; bad=$((bad+1)); fi; }
has()  { grep -q -- "$2" "$1"; report $? "$3"; }
alive() { kill -0 "$1" 2>/dev/null; }

echo "== Некорректные запуски =="
for args in "" "a b" "a/b"; do
    "$BIN" $args >/dev/null 2>&1; [ $? -eq 2 ]; report $? "аргументы '$args': код 2"
done

echo "== Обмен сообщениями =="
(sleep 1; echo "привет от A"; sleep 5) | "$BIN" room > a.log 2>&1 & A=$!
sleep 0.5
(sleep 1; echo "привет от B") | "$BIN" room > b.log 2>&1 & B=$!
sleep 3
has a.log "создатель"           "первый процесс создал очереди"
has b.log "подключился"         "второй процесс подключился к существующим"
has b.log "Собеседник: привет от A" "B получил сообщение A"
has a.log "Собеседник: привет от B" "A получил сообщение B"

echo "== Завершение по Ctrl-D (B закрыл ввод) =="
sleep 5
alive $A; [ $? -ne 0 ]; report $? "A завершился"
alive $B; [ $? -ne 0 ]; report $? "B завершился"
has a.log "Собеседник завершил чат" "A получил сообщение об окончании (приоритет)"
echo | "$BIN" room 2>&1 | grep -q "создатель"; report $? "очереди удалены (новый запуск снова создатель)"

echo "== Завершение по SIGINT =="
sleep 100 | "$BIN" room > a.log 2>&1 & A=$!
sleep 0.5
sleep 100 | "$BIN" room > b.log 2>&1 & B=$!
sleep 1
kill -INT $A; sleep 1
alive $A; [ $? -ne 0 ]; report $? "A завершился по SIGINT"
has a.log "Завершение по сигналу" "A сообщил о завершении"
alive $B; [ $? -ne 0 ]; report $? "B завершился после уведомления"
has b.log "Собеседник завершил чат" "B получил сообщение с приоритетом окончания"
echo | "$BIN" room 2>&1 | grep -q "создатель"; report $? "очереди удалены создателем"

echo
echo "Пройдено: $ok, провалено: $bad"
[ "$bad" -eq 0 ]