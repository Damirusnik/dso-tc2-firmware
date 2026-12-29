# DSO-TC2: своя прошивка

План и вся разведка — в вики Second_Brain, `wiki/research/radioelectronics/dso-tc2-firmware-plan.md`.

`tester/` — программа для MM32F103RET6. Пока работает **только из оперативной памяти**:
флеш не пишется, выключение прибора возвращает заводскую прошивку.

    make -C tester
    ~/projects/swd-venv/bin/python tester/run_ram.py          # проверить и запустить
    ~/projects/swd-venv/bin/python tester/run_ram.py --check  # только прочитать состояние
    ~/projects/swd-venv/bin/python tester/run_ram.py --test 5  # пять измерений с ноутбука, числа в терминал

Прибор должен быть в режиме тестера с готовым результатом на экране.
