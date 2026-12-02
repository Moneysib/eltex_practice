#!/bin/bash

DIR=$(cd "$(dirname "$0")" && pwd)
make -s -C "$DIR" || exit 1
SERVER=$DIR/server
CLIENT=$DIR/client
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
# клиент запускается в своём подкаталоге: туда сохраняются полученные файлы
client() { mkdir -p "$2"; cd "$2" && exec "$CLIENT" "$1" 127.0.0.1 $PORT; }

echo "== Некорректные запуски =="
for args in "" "a b" "a 127.0.0.1 abc" "a 127.0.0.1 80" "a 999.1.1.1" "a/b" "a 127.0.0.1 $PORT x"; do
    "$CLIENT" $args >/dev/null 2>&1; [ $? -eq 2 ]; report $? "клиент, аргументы '$args': код 2"
done
"$CLIENT" "a b" >/dev/null 2>&1; [ $? -eq 2 ]; report $? "имя с пробелом: код 2"
"$SERVER" 80 >/dev/null 2>&1; [ $? -eq 2 ]; report $? "сервер, порт 80: код 2"
"$SERVER" 5000 x >/dev/null 2>&1; [ $? -eq 2 ]; report $? "сервер, лишний аргумент: код 2"

"$SERVER" $PORT > s.log 2>&1 & S=$!
sleep 0.5
"$CLIENT" x 127.0.0.1 $((PORT + 1)) >/dev/null 2>&1; [ $? -eq 1 ]; report $? "нет сервера: код 1"

printf 'содержимое файла\n' > hello.txt
head -c 900000 /dev/urandom > big.bin        # больше буфера сокета: проверяет очередь отправки
head -c 2000000 /dev/zero > huge.bin         # больше MAX_PAYLOAD: должен быть отклонён

echo "== Три участника =="
(sleep 3; echo "привет от A"; sleep 0.5; echo "/file $WORK/hello.txt"
 sleep 0.5; echo "/file $WORK/big.bin"; echo "/file $WORK/huge.bin"; sleep 100) | client Alice a > a.log 2>&1 & A=$!
sleep 0.5
(sleep 1.5; echo "привет от B"; sleep 3) | client Bob b > b.log 2>&1 & B=$!
sleep 0.5
sleep 100 | client Carol c > c.log 2>&1 & C=$!
sleep 7
has a.log "Bob появился в сети"       "A увидел появление B"
has a.log "Carol появился в сети"     "A увидел появление C"
has b.log "Carol появился в сети"     "B увидел появление C"
has a.log "Bob: привет от B"          "A получил сообщение B"
has c.log "Bob: привет от B"          "C получил сообщение B"
has b.log "Alice: привет от A"        "B получил сообщение A"
has c.log "Alice: привет от A"        "C получил сообщение A"
hasnt a.log "Alice: привет"           "A не видит собственного сообщения"
hasnt a.log "Alice появился"          "A не видит собственного появления"
cmp -s hello.txt b/Alice_hello.txt;   report $? "B получил файл от A"
cmp -s hello.txt c/Alice_hello.txt;   report $? "C получил файл от A"
cmp -s big.bin c/Alice_big.bin;       report $? "C получил большой файл целиком"
[ ! -e a/Alice_hello.txt ];           report $? "A не получил собственный файл"
has a.log "слишком большой"           "слишком большой файл отклонён клиентом"
has c.log "Alice прислал файл"        "C уведомлён о получении файла"
has a.log "Bob вышел из сети"         "B закрыл ввод (Ctrl-D): A получил уведомление"
has c.log "Bob вышел из сети"         "B закрыл ввод (Ctrl-D): C получил уведомление"
alive $B; [ $? -ne 0 ];               report $? "B завершился по Ctrl-D"

echo "== Завершение по SIGINT =="
kill -INT $C; sleep 1
alive $C; [ $? -ne 0 ];               report $? "C завершился по SIGINT"
has c.log "Завершение по сигналу"     "C сообщил о завершении"
has a.log "Carol вышел из сети"       "A получил уведомление о выходе C"
kill -INT $S; sleep 1
alive $S; [ $? -ne 0 ];               report $? "сервер завершился по SIGINT"
has a.log "Соединение с сервером закрыто" "A заметил остановку сервера"
alive $A; [ $? -ne 0 ];               report $? "A завершился после остановки сервера"

echo
echo "Пройдено: $ok, провалено: $bad"
[ "$bad" -eq 0 ]