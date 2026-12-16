# SpheraOS/32 — Developer README

Полное руководство разработчика для **SpheraOS/32**: архитектура, форматы исполняемых файлов (`.SPH`, `.SPG`, `.APP`), системные вызовы `int 0x60`, разработка под все компиляторы (`NASM`, `FASM`, `TCC`, `CC`, `GCC`, `Lua`), запуск программ и портирование крупных C-проектов (на примере **DOOM**).

---

## 1. Архитектура и форматы программ

В SpheraOS/32 существует три формата исполняемых файлов (всё работает в 32-bit Protected Mode с плоской адресацией; имена файлов на FAT32 строго в формате **8.3**):

| Формат | Назначение | Адрес загрузки | Где запускается | Заголовок |
| --- | --- | --- | --- | --- |
| **`.SPH`** | Системные и консольные/графические программы | `0x00100000` или `0x01000000` | Консоль ядра (`RUN` / `EXEC`) | `SPH1` (32 байта) |
| **`.SPG`** | Программы для GUI-терминала | `0x00700000` (до 256 КБ) | `Sphera Term` (`run ...`) или `Sphera Explorer` | `SPG1` (4 байта) |
| **`.APP`** | Оконные GUI-приложения и игры | `0x18000000` | `Sphera Explorer`, рабочий стол (`/GAMES`), `Dock` | Плоский код (entry с `0x00`) |

> **Важно:** Программы выполняются в `ring 0` в общем адресном пространстве. Нельзя перезаписывать память ядра ниже `0x00100000`. Для крупных программ (`.SPH` свыше 1 МБ) используется адрес загрузки `0x01000000`.

---

## 2. Как запускать программы в SpheraOS/32

### В консоли ядра (текстовый режим)
- Запуск `.SPH` программы:
  ```text
  RUN PROG.SPH arg1 arg2
  ```
  *(В ядре также есть синоним `EXEC PROG.SPH arg1 arg2`.)*
- Проверить список команд ядра: `HELP`. Основные команды: `DIR`, `CD`, `CAT`, `FORMAT32`, `UNPACK-BASEFS`.

### В графической оболочке (`GUI.SPH`)
- **`.SPG` программы в `Sphera Term` (`F7`):**
  В терминале запускаются командой **`run`**:
  ```text
  run HELLO.SPG arg1 arg2
  ```
  Также `.SPG` можно запустить двойным кликом (или Enter) прямо в `Sphera Explorer` (`F1`).
- **`.APP` программы (оконные):**
  Открываются из `Sphera Explorer` (`F1`), с рабочего стола (ярлыки из `/GAMES/*.APP`) или из `Dock` (`Ctrl+G`).
  - Горячие клавиши окна `.APP`: `F5` — развернуть, `F9` — режим перемещения/размера, `Ctrl+K` — закрыть окно, **`Ctrl+B`** — полный захват клавиатуры `[GRAB]` (передаёт `F1..F10`, `Tab` и `Ctrl`-комбинации напрямую в `.APP`, например в `HALFIX.APP`).

---

## 3. Системные вызовы ядра (`int 0x60`)

Вызов: `EAX` = номер функции, аргументы в `EBX`, `ECX`, `EDX`. Ядро сохраняет все регистры, кроме `EAX`.

| `EAX` | Имя (`sdk.inc`) | Аргументы | Возврат (`EAX`) |
| --- | --- | --- | --- |
| `0` | `API_EXIT` | — | Завершение `.SPH` программы |
| `1` | `API_PUTC` | `EBX` = ASCII символ | — |
| `2` | `API_PRINT` | `EBX` = адрес 0-терминированной строки | — |
| `3` | `API_GETC` | — | ASCII код (блокирующий) |
| `4` | `API_GETS` | `EBX` = буфер, `ECX` = макс. байт | Длина строки |
| `5` | `API_CLS` | — | Очистка экрана |
| `6` | `API_GETC_NB` | — | ASCII или `-1` (неблокирующий) |
| `7` | `API_SLEEP` | `EBX` = миллисекунды | — |
| `8` | `API_VIDEO` | `EBX` = `0` (текст 80x25) / `1` (320x200x256) | — |
| `9` | `API_MOUSE` | — | `buttons \| wheel<<8 \| present<<16 \| type<<24` |
| `10` | `API_MOUSEPOS` | — | `x \| y<<16` |
| `11` | `API_KEY` | — | ASCII / `0x100\|scan` / `-1` |
| `12` | `API_TIME` | — | `hour<<16 \| minute<<8 \| second` |
| `13` | `API_DATE` | — | `year<<16 \| month<<8 \| day` |
| `14` | `API_DIR` | `EBX` = 16-байтный буфер, `ECX` = индекс | `1` (найдено) / `0` (конец) |
| `15` | `API_READFILE` | `EBX` = имя, `ECX` = буфер, `EDX` = макс. байт | Прочитано байт / `-1` |
| `16` | `API_WRITEFILE` | `EBX` = имя, `ECX` = буфер, `EDX` = длина | `0` / `-1` |
| `17` | `API_CHDIR` | `EBX` = путь/папка | `0` / `-1` |
| `18` | `API_ARGC` | — | Количество аргументов |
| `19` | `API_ARGV` | `EBX` = индекс | Адрес строки аргумента / `0` |
| `20` | `API_CMDLINE` | — | Полная командная строка |
| `21` | `API_SHELL` | `EBX` = команда, `ECX` = буфер, `EDX` = макс | Байт вывода / `-1` |
| `23` | `API_LOGIN_USER` | — | Текущий пользователь |

---

## 4. Написание программ под каждый компилятор

### 4.1. NASM (кросс-сборка на ПК → `.SPH`)

Используется для системных программ (`GUI.SPH`, `LUA.SPH`) и консольных/графических утилит с заголовком `SPH1` из `sdk.inc`.

**Файл `hello.asm`:**
```asm
[BITS 32]
[ORG 0x00100000]
%include "sdk.inc"

SPH_HEADER

sph_entry:
    mov ebx, msg
    SPH_CALL API_PRINT
    SPH_EXIT

msg db "Hello from NASM on SpheraOS/32!", 10, 0

sph_end:
sph_mem_end:
```

**Сборка на ПК и запуск в консоли ядра:**
```bash
nasm -f bin hello.asm -o hello.bin
python3 tools/mksph.py hello.bin HELLO.SPH
```
```text
RUN HELLO.SPH
```

---

### 4.2. FASM (внутри самой SpheraOS → `.SPG`)

Встроенный ассемблер `FASM.SPG` работает в `Sphera Term` и собирает программы формата `.SPG` (`0x00700000`).

При запуске `.SPG` в регистре `ESI` передаётся указатель на таблицу API терминала (`spg_ctx`):
- `[esi + 0]` — `puts(ESI = str)`
- `[esi + 4]` — `putc(AL = char)`
- `[esi + 8]` — `cls()`
- `[esi + 12]` — `get_args() -> EAX = str`
- `[esi + 16]` — `poll_key() -> EAX = key / -1`
- `[esi + 20]` — `wait_key() -> EAX = key`

**Файл `HELLOSPG.ASM`:**
```asm
use32
org 700000h
db 'SPG1'

    pushad
    mov     ebx, esi
    mov     esi, msg
    call    dword [ebx]       ; spg_api_puts
    popad
    ret

msg db 'Hello from FASM inside SpheraOS!', 10, 0
```

**Сборка и запуск в `Sphera Term`:**
```text
run FASM.SPG HELLOSPG.ASM HELLO.SPG
run HELLO.SPG
```

---

### 4.3. TinyCC — `TCC.SPG` / `TCC.SPH` (C прямо внутри SpheraOS)

Позволяет писать на C (с `stdio.h`, `stdlib.h`, `string.h`, `malloc`/`free`, `argc`/`argv`) прямо внутри ОС.

**Файл `HELLO.C`:**
```c
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    printf("Hello from C on SpheraOS/32!\n");
    for (int i = 0; i < argc; i++) {
        printf("  argv[%d] = %s\n", i, argv[i]);
    }
    char *buf = (char *)malloc(64);
    if (buf) {
        sprintf(buf, "Heap works! 2 + 2 = %d", 2 + 2);
        printf("%s\n", buf);
        free(buf);
    }
    return 0;
}
```

**Сборка и запуск в `Sphera Term`:**
```text
run TCC.SPG HELLO.C HELLO.SPG
run HELLO.SPG test1 test2
```

**Сборка в `.SPH` (в консоли ядра):**
```text
RUN TCC.SPH HELLO.C HELLO.SPH
RUN HELLO.SPH
```

---

### 4.4. Встроенный компилятор `CC.SPG` (C в `Sphera Term`)

Компактный однопроходный C-компилятор для быстрых утилит прямо в GUI-терминале:

```c
int main() {
    puts("Compiled with CC.SPG!");
    return 0;
}
```

**Сборка и запуск в `Sphera Term`:**
```text
run CC.SPG PROG.C PROG.SPG
run PROG.SPG
```

---

### 4.5. GCC / MinGW (на ПК → оконные `.APP` приложения)

Используется для крупных проектов на C (таких как `DOOM.APP`, `HALFIX.APP`, `DOS.APP`, `CITY3D.SPH`).

**ABI оконного `.APP` (базовый адрес `0x18000000`):**
`GUI.SPH` вызывает точку входа по смещению `0` с параметрами в регистрах:
- `EDI = fn`: `0` (`APP_FN_INIT`), `1` (`APP_FN_KEY`), `2` (`APP_FN_DRAW`)
- `EBX = key`: код клавиши (при `fn == 1`)
- `ESI = ctx`: указатель на структуру окна (`uint32_t *ctx`), где:
  - `ctx[2]` (`+8`) — ширина клиентской области (до `320`)
  - `ctx[3]` (`+12`) — высота клиентской области (до `200`)
  - `ctx[4]` (`+16`) — указатель на видеобуфер `320x200` (8 bpp, палитра VGA)

**Минимальный `app.c`:**
```c
#include <stdint.h>

void app_dispatch(int fn, int key, uint32_t *ctx);

__attribute__((section(".entry"), naked))
void app_entry(void) {
    __asm__ volatile(
        "pushl %esi\n\t"
        "pushl %ebx\n\t"
        "pushl %edi\n\t"
        "call app_dispatch\n\t"
        "addl $12, %esp\n\t"
        "ret\n\t"
    );
}

static uint8_t color = 1;

void app_dispatch(int fn, int key, uint32_t *ctx) {
    if (fn == 1 && key > 0) {
        color++;
    } else if (fn == 2 && ctx) {
        uint32_t w = ctx[2];
        uint32_t h = ctx[3];
        uint8_t *fb = (uint8_t *)ctx[4];
        if (!fb) return;
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                fb[y * 320 + x] = (uint8_t)((x + y + color) & 0xFF);
            }
        }
    }
}
```

**Сборка через 32-битный GCC (Linux / MSYS2 MINGW32):**
```bash
gcc -m32 -O2 -ffreestanding -fno-pic -fno-pie -fno-stack-protector -c app.c -o app.o
ld -m elf_i386 -Ttext=0x18000000 -e app_entry -o app.elf app.o
objcopy -O binary app.elf MYAPP.APP
```
> **Совет:** В MSYS2 MINGW32 используйте `ld -m i386pe --image-base=0` и линкер-скрипт, где `*(.entry)` стоит первой секцией, чтобы `app_entry` гарантированно оказался по смещению `0` (`0x18000000`).

---

### 4.6. Lua (`LUA.SPH`)

В ОС встроен интерпретатор Lua. Скрипт можно запустить из консоли ядра:
```lua
print("Hello from Lua on SpheraOS/32!")
for i = 1, 5 do
    print("Step " .. i)
end
```
```text
RUN LUA.SPH SCRIPT.LUA
```

---

## 5. Как портировать крупные C-программы под SpheraOS/32 (на примере DOOM)

Портирование любого готового C-проекта (игры, эмулятора, консольной утилиты) вроде `doomgeneric` (`DOOM.SPH` / `DOOM.APP`) состоит из 4 шагов:

### Шаг 1. Подменить стандартные заголовки (`sphera_inc/`)
Компилировать нужно с флагами **`-nostdinc -I sphera_inc`**, чтобы не подтянулись заголовки Windows/Linux. В `sphera_inc/` создаются минимальные `stddef.h`, `stdint.h`, `stdarg.h`, `stdio.h`, `stdlib.h`, `string.h`, `ctype.h`, `errno.h`, `math.h` и заглушки `unistd.h` / `fcntl.h` / `sys/stat.h`.

### Шаг 2. Написать минимальный `libc` (`sphera_libc.c`)
Реализовать базовые функции поверх сисколлов ядра `int 0x60`:
- **Память и строки:** `memcpy`, `memmove`, `memset`, `strlen`, `strcmp`, `strcasecmp`, `printf`/`vsnprintf`, `qsort`, `atoi`/`strtol`.
- **Куча (`malloc`/`free`/`calloc`/`realloc`):** выделить статический или фиксированный диапазон свободной RAM (например, в `doom_sphera.c` это `0x03A00000..0x05A00000` — 32 МБ).
- **Файлы (`fopen`/`fread`/`fseek`/`ftell`):** читать файл через `int 0x60` (`EAX=15`, `API_READFILE`) в RAM-буфер (например, в `DOOM.SPH` весь `DOOM1.WAD` кэшируется по адресу `0x02200000..0x03A00000`).
- **64-битная арифметика для `-nostdlib`:** при 32-битной сборке без `libgcc` обязательно реализовать `__udivdi3`, `__umoddi3`, `__divdi3`, `__moddi3`.

### Шаг 3. Написать слой платформы (`doom_sphera.c` или `doom_app.c`)
- **Для `.SPH` (полноэкранный режим `0x01000000`):**
  - Объявить 32-байтный заголовок `SPH1` в секции `.header`.
  - Включить `FPU` в начале `main`: `asm("clts\nfninit");`
  - Переключиться в графику `int 0x60` (`EAX=8, EBX=1` — Mode 13h `320x200x256` по адресу `0xA0000`), загрузить палитру 6×6×6 RGB через порты `0x3C8`/`0x3C9` (индексы `16..231`).
  - Таймер сделать через `rdtsc`, откалиброванный с помощью `int 0x60` (`EAX=7`, `sys_sleep(50)`).
  - Клавиатуру читать через `int 0x60` (`EAX=11`, `API_KEY`).
- **Для `.APP` (оконный режим `0x18000000`):**
  - Точка входа `app_entry` принимает `(fn, key, ctx)` и либо рисует кадр в `ctx[4]` (`320x200x8bpp`), либо (как в `HALFIX.APP` / `DOS.APP`) переключает сопрограмму (`coro_switch`) между окном GUI и основным циклом программы.

### Шаг 4. Собрать и пропатчить заголовок (`build_doom.bash`)
1. Скомпилировать все `.c` с флагами:
   ```bash
   gcc -m32 -march=i686 -mno-mmx -mno-sse -mno-sse2 -mno-avx -mfpmath=387 \
       -std=gnu99 -O2 -ffreestanding -fno-pic -fno-stack-protector \
       -nostdlib -fno-builtin -nostdinc -I sphera_inc -c file.c -o file.o
   ```
2. Слинковать через `ld` (`-T sphera.ld`) так, чтобы `*(.header)` и `*(.entry)` шли первыми по адресу `0x01000000` (или `0x18000000` для `.APP`), выгрузить плоский бинарник через `objcopy -O binary`.
3. Для `.SPH` (при сборке через `ld` без `mksph.py`) пропатчить в первых 32 байтах смещение `entry`, `img_size`, `mem_size` (с учётом `.bss`) и 32-битную контрольную сумму.

---

## 6. Встроенный x86-эмулятор (`HALFIX.APP`)

В папке `/HALFIX` находится порт эмулятора PC **Halfix** для запуска 16/32-битных ОС (MS-DOS, FreeDOS, SpheraOS 5.5) прямо в окне `GUI.SPH`.

- Конфиг: `/HALFIX/DEF.CFG` (8+3 вместо `default.conf`).
- Образы: сырые `.IMG` до **16 МБ** (имена 8.3, `driver=sync`).
- Полный захват клавиатуры (для `Tab`, `F1..F10` и `Ctrl`-комбинаций): **`Ctrl+B`** (в заголовке появится `[GRAB]`).

---

## 7. Сборка образа ОС на ПК

```bash
# Сборка FAT32-образа для QEMU (требуются nasm, python3, qemu-system-i386)
sh buildqemu.sh --run

# Сборка сырого образа для записи на реальный диск / флешку
sh buildpc.sh
```

При добавлении файлов в `basefs_tree/` соблюдайте формат имён **8.3** (до 8 символов до точки и до 3 после), иначе `UNPACK-BASEFS` пропустит файл при установке на FAT32.
