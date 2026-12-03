#!/bin/bash

DIR=$(cd "$(dirname "$0")" && pwd)
make -s -C "$DIR" || exit 1
BIN=$DIR/taxi

WORK=$(mktemp -d)
cd "$WORK" || exit 1
cleanup() {
    kill $(jobs -p) 2>/dev/null
    rm -rf "$WORK"
}
trap cleanup EXIT

ok=0; bad=0
report() { if [ "$1" -eq 0 ]; then echo "[OK]   $2"; ok=$((ok+1)); else echo "[FAIL] $2"; bad=$((bad+1)); fi; }
has()   { grep -q -- "$2" "$1"; report $? "$3"; }
line()  { grep -qx -- "$2" "$1"; report $? "$3"; }
alive() { kill -0 "$1" 2>/dev/null; }
cmd()   { echo "$@" >&3; sleep 0.3; }      # команда в CLI и пауза на ответ

mkfifo in
"$BIN" < in > out.log 2>&1 & T=$!
exec 3> in

echo "== Создание и состояние =="
cmd create_driver; cmd create_driver
P1=$(grep -o 'PID [0-9]*' out.log | sed -n 1p | cut -d' ' -f2)
P2=$(grep -o 'PID [0-9]*' out.log | sed -n 2p | cut -d' ' -f2)
[ -n "$P1" ] && [ -n "$P2" ] && [ "$P1" != "$P2" ]; report $? "созданы два driver с разными PID ($P1, $P2)"
alive $P1 && alive $P2; report $? "driver - отдельные процессы"
cmd get_status $P1
line out.log "driver $P1: Available" "новый driver: Available"

echo "== Задачи и Busy =="
cmd send_task $P1 2
line out.log "Задача отправлена: driver $P1 занят на 2 с" "send_task принят"
cmd send_task $P1 5
line out.log "Ошибка: driver $P1: Busy" "повторный send_task: Busy"
cmd get_status $P1
line out.log "driver $P1: Busy" "get_status: Busy"
cmd get_status $P2
line out.log "driver $P2: Available" "другой driver свободен"
cmd send_task $P2 1
line out.log "Задача отправлена: driver $P2 занят на 1 с" "второму driver можно дать задачу"
cmd get_drivers
line out.log "driver $P1: Busy" "get_drivers: первый занят"

echo "== Таймер =="
sleep 2
has out.log "\[driver $P1\] задача выполнена" "по истечении времени driver сообщил о завершении"
cmd get_status $P1
n=$(grep -cx "driver $P1: Available" out.log); [ "$n" -ge 2 ]; report $? "get_status: снова Available"
cmd send_task $P1 1
n=$(grep -cx "Задача отправлена: driver $P1 занят на 1 с" out.log); [ "$n" -eq 1 ]; report $? "после освобождения send_task снова принят"

echo "== Ошибки ввода =="
cmd get_status 1
has out.log "Нет driver с PID 1" "неизвестный PID"
cmd send_task $P1
has out.log "Команды:" "send_task без времени: подсказка"

echo "== Падение driver =="
kill -9 $P2; sleep 0.3
cmd get_drivers
has out.log "driver $P2 завершён" "get_drivers заметил смерть driver"
line out.log "driver $P1: Available" "живой driver остался в списке"

echo "== Выход =="
cmd exit
sleep 0.5
alive $T; [ $? -ne 0 ]; report $? "CLI завершился по exit"
alive $P1; [ $? -ne 0 ]; report $? "driver завершился вместе с CLI"
exec 3>&-

echo "== SIGINT =="
mkfifo in2
"$BIN" < in2 > out2.log 2>&1 & T=$!
exec 3> in2
cmd create_driver
P=$(grep -o 'PID [0-9]*' out2.log | cut -d' ' -f2)
cmd send_task $P 30
kill -INT $T; sleep 0.7
alive $T; [ $? -ne 0 ];  report $? "CLI завершился по SIGINT"
alive $P; [ $? -ne 0 ];  report $? "занятый driver завершился вместе с CLI"
exec 3>&-

echo
echo "Пройдено: $ok, провалено: $bad"
[ "$bad" -eq 0 ]