#!/bin/bash

[ "$(id -u)" -eq 0 ] || exec sudo "$0" "$@"   # RAW-сокеты требуют root

DIR=$(cd "$(dirname "$0")" && pwd)
make -s -C "$DIR" || exit 1
BIN=$DIR/sniff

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
count() { [ "$(grep -c -- "$2" "$1")" -eq "$3" ]; report $? "$4"; }
udp() { printf "$3" > /dev/udp/127.0.0.1/$2; }   # udp "" порт "данные"

echo "== Некорректные запуски =="
for args in "" "foo" "0" "70000" "chat nosuchif0" "chat lo f.txt extra"; do
    "$BIN" $args >/dev/null 2>&1; [ $? -eq 2 ]; report $? "аргументы '$args': код 2"
done

echo "== Захват на lo =="
"$BIN" chat lo chat.txt > chat.out 2>/dev/null &
"$BIN" dns  lo dns.txt  > dns.out  2>/dev/null &
"$BIN" all  lo all.txt  > all.out  2>/dev/null &
"$BIN" 9999 lo         > port.out 2>/dev/null &
sleep 1

udp "" 51000 'J 111 Alice '
udp "" 51000 'M 111 Alice привет, мир'
udp "" 51000 'L 111 Alice '
udp "" 51000 'просто текст, не чат'                       # порт чата, но формат не тот
udp "" 53    '\x12\x34\x01\x00\x00\x01\x00\x00\x00\x00\x00\x00\x03www\x07example\x03com\x00\x00\x01\x00\x01'
udp "" 9999  'другое приложение'
sleep 1
kill -INT $(jobs -p); wait

echo "== Фильтр chat =="
has   chat.out "Захвачено пакетов: 3"       "захвачены только 3 сообщения чата"
has   chat.out "Alice привет, мир"          "виден текст сообщения"
has   chat.out "UDP: [0-9]* -> 51000"       "порты UDP"
has   chat.out "IP:  127.0.0.1 -> 127.0.0.1" "IP-адреса"
has   chat.out "MAC: 00:00:00:00:00:00 -> 00:00:00:00:00:00" "MAC-адреса"
has   chat.out "время 0\.[0-9]\{6\} с"      "время с начала захвата"
hasnt chat.out "не чат"                     "лишний пакет на порт чата отфильтрован"
cmp -s chat.out chat.txt;                   report $? "файл совпадает с выводом на экран"

echo "== Фильтр dns =="
has   dns.out "Захвачено пакетов: 1"        "захвачен только DNS-пакет"
has   dns.out "DNS запрос, id=0x1234, имя: www.example.com" "разобрано имя из запроса"

echo "== Остальные фильтры =="
has   all.out "Захвачено пакетов: 6"        "all: все 6 UDP-пакетов"
has   port.out "Захвачено пакетов: 1"       "номер порта: только пакет на 9999"

echo
echo "Пройдено: $ok, провалено: $bad"
[ "$bad" -eq 0 ]