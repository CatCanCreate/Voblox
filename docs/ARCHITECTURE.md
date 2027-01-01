# Архитектура Voblox

## Общая схема

```
Lua script (выбранный файл)
   │
   ▼  compiler.cpp: обёртка в Insert-gate + Luau::compile (0.751, opcode *= 227)
raw bytecode
   │
   ▼  signer.cpp: подпись 0.751 (tables/)
signed bytecode (payload + 24-байтный trailer)
   │  out/payload.bin
   ▼  memory.cpp: compressRSB1 (ZSTD + XXH32-XOR)
   ▼
патч source-узла ModuleScript (HeliClient/HeliWreck) через WriteProcessMemory
   │  игра загружает матч и вызывает require(HeliWreck)
   ▼
gate-скрипт выполняется в обычном игровом Luau-контексте:
   print("[Voblox] gate ready: press Insert")
   ждёт Insert (InputBegan + IsKeyDown)
   │
   ▼  loader видит "gate ready" в логе Roblox и восстанавливает source-узел
Insert
   │
   ▼
запуск пользовательского скрипта (task.spawn(__voblox_run))
```

## Компилятор и Insert-gate

`src/compiler.cpp`:
- читает выбранный `.lua` (UTF-8, BOM снимается);
- оборачивает текст в gate:
  - `local function __voblox_run() ... end` — тело скрипта не исполняется до Insert;
  - `UserInputService.InputBegan` + поллинг `IsKeyDown(Insert)` вызывают `__voblox_trigger()`;
  - `__voblox_trigger()` печатает `[Voblox] Insert pressed -> start` и делает `task.spawn(__voblox_run)`;
  - gate печатает `[Voblox] gate ready: press Insert` и висит на `wait(9e9)`, чтобы `require` не завершался (игра не получает `nil` вместо настоящего модуля);
- компилирует Lua через `Luau::compile` (Luau 0.751, `optimizationLevel=1`, `debugLevel=2`) с кодировщиком `opcode *= 227`;
- подписывает raw-байткод встроенным `Testing::Signer` (таблицы из `tables/`);
- пишет `out/payload.bin`, `out/payload.lua`, `out/SOURCE.txt`.

## Подпись байткода 0.751

Валидатор Roblox 0.751 (`sub_646740`/`sub_647340`) для bytecode ≥280 байт требует 24-байтный трейлер:

```
trailer[0..15]  = S (16 байт подписи)
trailer[16..19] = S[0..3] ^ Key      (Key    = 0x74171870)
trailer[20..23] = S[0..3] ^ Marker   (Marker = 32 C4 6A 01)
```

- `Digest = BLAKE3(payload)[4..16]` (12 байт);
- `Evaluate(S)` — квадратичная функция над GF(2) из таблиц:
  - `signature-constant.bin` (1×16),
  - `signature-linear-a.bin` / `signature-linear-b.bin` (4096×16),
  - `signature-quadratic.bin` (245760×16);
- подписант (`src/signer.cpp`, `src/solver.cpp`, `src/bits.cpp`, `third_party/blake3`) решает `Evaluate(S) == Digest`, пишет S и трейлер, затем локально проверяет `Verify`.

Таблицы 0.751 совпадают с таблицами 0.742 (линейные a/b в памяти переставлены, для XOR это эквивалентно; constant и quadratic идентичны). Проверено на живом клиенте 0.751 (`version-dad5a61e875c45b3`).

## Загрузчик (`memory.cpp`)

- `OpenProcess(0x0438)`, `ReadProcessMemory`/`WriteProcessMemory`, `VirtualAllocEx`; без ядра и без патчей `.text`.
- Находит DataModel/Workspace/PlayerScripts/StarterPlayerScripts.
- **Быстрый путь (VoxelWars):** цель `HeliClient/HeliWreck` (fallback `BomberWreck`). Source-узел цели подменяется сразу на подписанный gate-payload (`payload.bin` → RSB1). Loader ждёт `[Voblox] gate ready` в newest-логе `%LOCALAPPDATA%\Roblox\logs\*_Player_*_last.log`, затем восстанавливает оригинальные поля source-узла.
- **Универсальный путь (другие игры, `--generic`, или если `HeliWreck` не найден):**
  - собирает пул `ModuleScript` в контейнерах игры (PlayerScripts, StarterPlayerScripts, StarterGui, StarterPack, ReplicatedFirst, ReplicatedStorage; лимит 180 всего и до 30 на верхнеуровневую папку; исключаются `PlayerModule/CoreGui/Packages/CmdrClient/ShowcaseDancers/Resources/Voxel`, а также `Character`/`Backpack` — они разрушаются при смерти/респавне);
  - патчит source-узлы кандидатов подписанным one-shot trigger'ом (`vw_trig.bin`):
    ```lua
    local m=Instance.new("ModuleScript",workspace)
    local o=script:Clone()
    o.Parent=workspace
    task.delay(2,require,m)
    wait(0.5)
    return require(o)
    ```
  - при первом `require` любого кандидата игра получает результат оригинального модуля через `o` (loader копирует в новый узел `o` сохранённые поля исходного source-узла), а наш gate загружается отдельно через `m`;
  - после срабатывания восстанавливает оригинальные source-узлы всех кандидатов (одной записью заголовка `+0x10..+0x47`, чтобы минимизировать гонку с игровыми потоками); лишние `m` нейтрализуются `empty.bin`;
  - после `[Voblox] gate ready` loader возвращает модулю `m` его исходный source-узел (а для `o` — через ~3 с после срабатывания), чтобы движок при выгрузке/закрытии игры не пытался освободить внешний буфер через свой `free` (иначе возможен краш при выходе/кике).
- Если валидатор отклонил байткод, в логе будет `bytecode rejected`; если триггер не дождались — `timeout waiting trigger` / `timeout waiting gate ready`.

## Почему B (магазин) и UI не ломаются

- Патчится только один служебный модуль (`HeliWreck`), а не все `ModuleScript` игры.
- После того как gate загрузился, оригинальные поля source-узла восстанавливаются.
- `GameUI/Shop`, `PlayerScripts` и остальные модули никогда не подменяются.

## Ограничения

- Профиль оффсетов и таблицы подписи привязаны к версии клиента (`version-dad5a61e875c45b3`, 0.751.0.7511608).
- Внедрять нужно в лобби до старта матча (пока `HeliWreck` ещё не загружен и `require` не закэшировал модуль).
- Запуск целевого кода — по Insert; gate висит в памяти игры до Insert.
