# Задание 3 по модулю 5:

Используя исходники модуля ядра 
https://pastebin.com/r46SDJzs 
https://pastebin.com/qEKTZZcB
Сделать мигание лампочек на клавиатуре используя ioctl. 
Управлением миганием сделать через sysfs. 
К примеру если записать в переменную в sysfs значение 1 горит первая лампочка, 
2 горит вторая, 4 горит третья и т.д., 7-все. 
Значение - это двоичная маска 1(001) 2(010) 7(111).

## Что сделано
- Объеденены примеры kbleds и sysfs в один модуль.
- Таймер заменен на `delayed_work`: `ioctl` вызывается в контексте процесса.

## Сборка
```
make
```
![сборка модуля](imgs/make.png)

## Информация о модуле
```
modinfo kbleds_sysfs.ko
```
![информация о модуле](imgs/modinfo.png)

## Загрузка
```
sudo insmod kbleds_sysfs.ko
sudo dmesg | tail -2
```
![загрузка модуля](imgs/insmod.png)

## Проверка работы
```
echo n | sudo tee /sys/kernel/kbleds/mask # n - числа от 0 до 7
```
![проверка работы](imgs/leds.png)

## Проверка ошибок
![проверка ошибок](imgs/errors.png)

## Выгрузка
```
sudo rmmod kbleds_sysfs
sudo dmesg | tail -2
```
![выгрузка модуля](imgs/rmmod.png)
