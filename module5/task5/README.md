# Задание 5 по модулю 5:

Написать модуль ядра для своей версии ядра, который будет обмениваться информацией с userspace через netlink.

## Что сделано
- Адрес отправителя берется из `NETLINK_CB(skb).portid`, а не из `nlmsg_pid`.
- Проверяются тип, длина и завершающий `\0` сообщения.
- Ошибки возвращаются клиенту как `NLMSG_ERROR` (`netlink_rcv_skb`).
- Проверяются все вызовы в клиенте, добавлен тайм-аут ожидания ответа.
- Общие константы вынесены в `nl_common.h`, переменные ядра `static`.

## Сборка
```
make
```
![сборка модуля](imgs/make.png)

## Информация о модуле
```
modinfo nl_module.ko
```
![информация о модуле](imgs/modinfo.png)

## Загрузка
```
sudo insmod nl_module.ko
./user "Hello"
sudo dmesg | tail -2
```
![загрузка модуля](imgs/insmod.png)

## Проверка обмена сообщениями
![проверка 1](imgs/1.png)
![проверка 2](imgs/2.png)
![проверка 3](imgs/3.png)
![1](imgs/x1.png)
![2](imgs/x2.png)
![3](imgs/x3.png)
![4](imgs/x4.png)

## Подсказка usage
![подсказка](imgs/usage.png)

## Invalid argument
![22](imgs/22.png)

## Переполнение буфера
![ошибка переполнения буфера](imgs/buf.png)

## Выгрузка
```
sudo rmmod nl_module
sudo dmesg | tail -1
```
![выгрузка модуля](imgs/rmmod.png)

## Protocol not supported
![pns](imgs/pns.png)
