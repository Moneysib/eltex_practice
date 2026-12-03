#!/bin/bash

[ "$(id -u)" -eq 0 ] || exec sudo "$0" "$@"   # RAW-сокеты требуют root

DIR=$(cd "$(dirname "$0")" && pwd)
make -s -C "$DIR" || exit 1
SERVER=$DIR/server
CLIENT=$DIR/client
PORT=$((40000 + $$ % 10000))
C1=$((PORT + 1)); C2=$((PORT + 2))

WORK=$(mktemp -d)
cd "$WORK" || exit 1
cleanup() {
    kill $(jobs -p) 2>/dev/null
    rm -rf "$WORK"
}
trap cleanup EXIT

ok=0; bad=0
report() { if [ "$1" -eq 0 ]; then echo "[OK]   $2"; ok=$((ok+1)); else echo "[FAIL] $2"; bad=$((bad+1)); fi; }
line()  { grep -qx -- "$2" "$1"; report $? "$3"; }      # точное совпадение строки
alive() { kill -0 "$1" 2>/dev/null; }

echo "== Некорректные запуски =="
for args in "999.1.1.1" "127.0.0.1 abc" "127.0.0.1 80" "127.0.0.1 $PORT $PORT" "127.0.0.1 $PORT $C1 x"; do
    "$CLIENT" $args >/dev/null 2>&1; [ $? -eq 2 ]; report $? "клиент, аргументы '$args': код 2"
done
"$SERVER" abc >/dev/null 2>&1; [ $? -eq 2 ]; report $? "сервер, порт abc: код 2"
"$SERVER" 80 >/dev/null 2>&1;  [ $? -eq 2 ]; report $? "сервер, порт 80: код 2"

"$SERVER" $PORT > s.log 2>&1 & S=$!
sleep 0.5

echo "== Сценарий из задания =="
# клиент 1: WAAAAAAAGH, ping, затем WAAAAAAAGH; клиент 2 вклинивается со своим ping
(sleep 0.5; echo WAAAAAAAGH; sleep 0.4; echo ping; sleep 0.8; echo WAAAAAAAGH; sleep 0.4) \
    | "$CLIENT" 127.0.0.1 $PORT $C1 > c1.log 2>&1 & P1=$!
(sleep 1.3; echo ping; sleep 100) | "$CLIENT" 127.0.0.1 $PORT $C2 > c2.log 2>&1 & P2=$!
sleep 3
line c1.log "WAAAAAAAGH 1"   "клиент 1: WAAAAAAAGH -> 1"
line c1.log "ping 2"         "клиент 1: ping -> 2"
line c2.log "ping 1"         "клиент 2: ping -> 1 (счётчики раздельные)"
line c1.log "WAAAAAAAGH 3"   "клиент 1: WAAAAAAAGH -> 3"
alive $P1; [ $? -ne 0 ];     report $? "клиент 1 завершился по Ctrl-D"
line s.log "127.0.0.1:$C1 закрыл соединение" "сервер получил сообщение о закрытии от клиента 1"

echo "== Повторное подключение с тем же ip:port =="
(sleep 0.5; echo again; sleep 0.4) | "$CLIENT" 127.0.0.1 $PORT $C1 > c1b.log 2>&1
line c1b.log "again 1"       "после Ctrl-D счёт клиента 1 начался с 1"

echo "== Завершение по сигналу =="
kill -INT $P2; sleep 0.7
alive $P2; [ $? -ne 0 ];     report $? "клиент 2 завершился по SIGINT"
line c2.log "Завершение по сигналу" "клиент 2 сообщил о завершении"
line s.log "127.0.0.1:$C2 закрыл соединение" "сервер получил сообщение о закрытии от клиента 2"
(sleep 0.5; echo ping; sleep 0.4) | "$CLIENT" 127.0.0.1 $PORT $C2 > c2b.log 2>&1
line c2b.log "ping 1"        "после SIGINT счёт клиента 2 начался с 1"

kill -INT $S; sleep 0.7
alive $S; [ $? -ne 0 ];       report $? "сервер завершился по SIGINT"

echo
echo "Пройдено: $ok, провалено: $bad"
[ "$bad" -eq 0 ]