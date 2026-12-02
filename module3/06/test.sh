#!/bin/bash

DIR=$(cd "$(dirname "$0")" && pwd)
make -s -C "$DIR" || exit 1
BIN=$DIR/chat

# рассылка на адрес loopback-интерфейса, чтобы тест не зависел от сети
ADDR=127.255.255.255
PORT=$((40000 + $$ % 20000))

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
hasnt() { ! grep -q -- "$2" "$1"; report $? "$3"; }
alive() { kill -0 "$1" 2>/dev/null; }

echo "== Некорректные запуски =="
for args in "" "a b" "a $ADDR abc" "a $ADDR 80" "a 999.1.1.1" "a $ADDR $PORT x"; do
    "$BIN" $args >/dev/null 2>&1; [ $? -eq 2 ]; report $? "аргументы '$args': код 2"
done
"$BIN" "a b" >/dev/null 2>&1; [ $? -eq 2 ]; report $? "имя с пробелом: код 2"

echo "== Три участника =="
(sleep 3; echo "привет от A"; sleep 100) | "$BIN" Alice $ADDR $PORT > a.log 2>&1 & A=$!
sleep 0.5
(sleep 1.5; echo "привет от B"; sleep 2) | "$BIN" Bob $ADDR $PORT > b.log 2>&1 & B=$!
sleep 0.5
sleep 100 | "$BIN" Carol $ADDR $PORT > c.log 2>&1 & C=$!
sleep 5.5
has a.log "Bob появился в сети"       "A увидел появление B"
has a.log "Carol появился в сети"     "A увидел появление C"
has b.log "Carol появился в сети"     "B увидел появление C"
has a.log "Bob: привет от B"          "A получил сообщение B"
has c.log "Bob: привет от B"          "C получил сообщение B"
has b.log "Alice: привет от A"        "B получил сообщение A"
has c.log "Alice: привет от A"        "C получил сообщение A"
hasnt a.log "Alice: привет"           "A не видит собственного сообщения"
hasnt a.log "Alice появился"          "A не видит собственного появления"
has a.log "Bob вышел из сети"         "B закрыл ввод (Ctrl-D): A получил уведомление"
has c.log "Bob вышел из сети"         "B закрыл ввод (Ctrl-D): C получил уведомление"
alive $B; [ $? -ne 0 ]; report $? "B завершился по Ctrl-D"

echo "== Завершение по SIGINT =="
kill -INT $C; sleep 1
alive $C; [ $? -ne 0 ]; report $? "C завершился по SIGINT"
has c.log "Завершение по сигналу"     "C сообщил о завершении"
has a.log "Carol вышел из сети"       "A получил уведомление о выходе C"
kill -INT $A; sleep 1
alive $A; [ $? -ne 0 ]; report $? "A завершился по SIGINT"

echo
echo "Пройдено: $ok, провалено: $bad"
[ "$bad" -eq 0 ]