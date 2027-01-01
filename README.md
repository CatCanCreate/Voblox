# Voblox

**Voblox** — минималистичный C++20-инжектор Lua-скриптов для Roblox (0.751, `version-dad5a61e875c45b3`).

Скрипт компилируется целиком, подписывается валидной 24-байтной подписью Roblox и запускается в обычном игровом Luau-контексте по нажатию **Insert**.

> ⚠️ Voblox изменяет память запущенного клиента Roblox. Используйте только на альт-аккаунте/приватном сервере; это может нарушать правила Roblox. Проект не связан с Roblox Corporation.
>
> Voblox не запускает и не перезапускает игру. Запусти Roblox и зайди на сервер сам. Внедряй скрипт в лобби, до старта матча (пока нужный служебный модуль игры ещё не загружен).


## Voblox (v1) vs Voblox_V2 — в чём разница

**Этот репозиторий — Voblox v1**: лёгкий самостоятельный проект без стороннего executor-движка.
Скрипт компилируется целиком, подписывается и запускается в обычном игровом Luau-контексте по **Insert** через патч source-узла `ModuleScript`. Executor-API недоступны.

**Voblox_V2** — отдельный проект: [github.com/CatCanCreate/Voblox_V2](https://github.com/CatCanCreate/Voblox_V2).
Это GUI-exe с собственным загрузчиком и vendored-движком: патчит Hyperion, загружает исполнитель в процесс, даёт полный executor-API и умеет запускать скрипт в любой момент (без Insert и без ожидания загрузки целевого модуля), а также автоматически перезапускает скрипт при смене лобби/режима/плейса.

| | **Voblox (v1, этот репо)** | **Voblox_V2** |
|---|---|---|
| Основа | свой компилятор/подписант Luau 0.751 + патч `ModuleScript` | загрузчик + vendored-движок (исходники в `vendor/`, GPL-3.0) |
| Запуск | зайти в лобби до загрузки модуля, затем **Insert** | в любой момент, скрипт отправляется сразу |
| Смена лобби | нужен повторный заход/инжект | авто-перезапуск по смене PlaceId/инстанса |
| Lua-контекст | обычный Roblox Luau | полный executor-API (`getgenv`, `hookfunction`, `decompile`, `Drawing` и т.д.) |
| Размер/зависимости | ~12 МБ, MIT, без внешнего движка | ~100 МБ, vendor-движок, GPL-3.0 |
| Когда выбирать | нужен простой/чистый MIT-инструмент, VoxelWars, Insert-режим | нужен универсальный инжектор, Rocore, silent aim/aimbot, смена лобби |

## Как пользоваться

1. Запусти Roblox и зайди в нужную игру (например, VoxelWars), дождись персонажа в лобби.
2. Открой `Voblox.exe` (или `Voblox.bat`).
3. Нажми **«Выбрать .lua файл…»** и выбери скрипт (по умолчанию подставляется самый свежий изменённый `.lua` из `scripts/`).
4. Нажми **«Внедрить»**.
5. Дождись в игре/логе `[Voblox] gate ready: press Insert` (в VoxelWars это происходит при старте матча), затем нажми **Insert** — скрипт запустится.
6. Для VoxelWars-скрипта: `RightShift` — ESP, `Q` — aimbot вкл/выкл, `V` — aimbot (удерживать), `F` — FOV-круг; `B` — магазин игры (не ломается).

CLI (без GUI):

```bat
Voblox.exe --build scripts\VoxelWars_78884249003161.lua --out out
Voblox.exe --inject scripts\VoxelWars_78884249003161.lua [--pid N] [--generic]
```

`--generic` принудительно включает универсальный путь (полезно для отладки/других игр).

## Что делает кнопка «Внедрить»

1. Компилирует весь Lua-файл целиком встроенным **Luau 0.751** (опкоды `* 227`), оборачивая его в gate:
   - скрипт лежит в функции и не выполняется до Insert;
   - gate печатает `[Voblox] gate ready: press Insert` и слушает `Insert` (`InputBegan` + `IsKeyDown`).
2. Подписывает байткод под 0.751 (`tables/` + встроенный подписант, BLAKE3 + квадратичная модель GF(2)). Для скриптов ≥280 байт валидатор Roblox требует такую 24-байтную подпись; ограничение `<280` и разбиение на чанки больше не нужны.
3. Патчит source-узел через `WriteProcessMemory` (RSB1 = ZSTD + XOR XXH32) — без ядра, без патчей `.text`:
   - **VoxelWars / быстрый путь:** один безопасный модуль `HeliClient/HeliWreck` (fallback `BomberWreck`); ждёт `[Voblox] gate ready` в логе и восстанавливает source-узел; UI/магазин не затрагиваются.
   - **Универсальный путь (другие игры / `--generic` / если `HeliWreck` не найден):** патчит пул игровых `ModuleScript` (PlayerScripts, StarterPlayerScripts, StarterGui, StarterPack, ReplicatedFirst, ReplicatedStorage с лимитами по группам; `Character`/`Backpack` исключены — они пересоздаются при смерти/респавне) подписанным one-shot trigger'ом. При первом же `require` любого из них trigger создаёт placeholder'ы `m`/`o`: loader подставляет в `o` оригинальный модуль (игра получает настоящий результат), а в `m` — наш подписанный gate; после этого восстанавливает оригинальные source-узлы всех кандидатов и возвращает placeholder'ам их исходные source-узлы.
4. По Insert gate запускает ваш скрипт в обычном игровом контексте Roblox.

## Сборка

Требования: Windows x64, MSVC C++20 (Visual Studio 2022/2026), CMake 3.20+ в `PATH` (или переменная `CMAKE`).

```bat
build.bat
```

Результат — `Voblox.exe` в корне проекта. Тесты:

```bat
cmake -S . -B build -A x64 -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Правила Lua-скриптов

- Скрипт исполняется в обычном игровом Luau-контексте Roblox; executor-API недоступны.
- Ограничения `<280` байт и разбиения на чанки нет: файл компилируется и подписывается целиком.
- Запуск происходит по Insert; код на верхнем уровне файла (до Insert) не выполняется, пока вы не нажмёте Insert.
- Не используй бесконечные циклы без `task.wait`.
- Можно `require`-ить модули игры (`ReplicatedStorage.Voxel` и т.п.) и оборачивать их функции, как в `scripts/VoxelWars_78884249003161.lua`.

Подробнее и готовый промпт для LLM: [`docs/LLM_PROMPT.md`](docs/LLM_PROMPT.md).

## Альтернативный вариант: чанки <280 байт (без подписи)

Кроме текущего подписанного payload в Voblox есть принципиально другой путь — **разбиение скрипта на мелкие модули <280 байт**, для которых подпись Roblox не требуется.

### Почему это работает

В валидаторе 0.751 (`sub_646740`) при `flag == 0` стоит порог `size < 0x118` (280 байт): если размер bytecode меньше 280 байт, проверка подписи полностью пропускается и байткод исполняется как есть — без 24-байтного трейлера и без таблиц `Evaluate`/BLAKE3. Поэтому можно не подписывать скрипт, а разбить его на куски, каждый из которых компилируется в <280 байт, и загружать их как отдельные `ModuleScript` с общим окружением.

### Как это устроено

1. `compiler` разбивает Lua-файл по верхнеуровневым блокам (`function/if/for/while ... end`), каждый блок оборачивает в `return function() ... end` и компилирует с `opcode *= 227` (Luau 0.751, лучше `optimizationLevel=2, debugLevel=0` — debug-информация раздувает bytecode и мешает уложиться в 280 байт).
2. Блоки, которые не влезают в 280 байт, нужно дробить на более мелкие функции; соседние мелкие блоки жадным образом объединяются, пока суммарный размер <280.
3. Все чанки используют **общее окружение** (глобальные переменные, а не top-level `local`): загрузчик создаёт цепочку модулей `bootA` → `bootB` → `chunks/1..N.bin`, передаёт окружение через `getfenv`/`setfenv`, затем исполняет каждый чанк.
4. Запуск по Insert сохраняется: первый модуль/триггер поднимает gate (тоже <280 байт, либо можно подписать его), gate ждёт Insert и запускает цепочку.
5. `RSB1`-упаковка (ZSTD + XOR) и патч source-узлов те же; сами чанки — **сырой bytecode без 24-байтного trailer**.

### Что нужно изменить в проекте, чтобы включить этот режим

1. **`src/compiler.cpp` / `src/compiler.h`**
   - добавить режим сборки `chunks` (флаг `--chunks` или `BuildMode::Chunks`);
   - реализовать разбиение по top-level блокам, обёртку `return function() ... end`, проверку `size < 280`, жадное объединение соседних чанков;
   - писать `out/chunks/1..N.bin`, `out/chunks/count.txt`, `out/bootA.bin`, `out/bootB.bin`, `out/vw_trig.bin`, `out/empty.bin`, `out/prefix.txt`;
   - печатать `TOO BIG block lines ...` с номерами строк, чтобы было понятно, что дробить;
   - проверять/предупреждать про top-level `local` (он не виден другим чанкам).
2. **`src/memory.cpp` / `src/memory.h`**
   - в `LoaderOptions` добавить `useChunks`;
   - вернуть/восстановить старую chunk-схему после срабатывания триггера: trigger создаёт `m` (загрузчик) и `o` (оригинальный модуль для возврата результата); loader патчит `o` сохранённым source-блобом, `m` — `bootA.bin`; `bootA` создаёт в Workspace модули `1..N+1`, loader патчит их на `bootB.bin` и `chunks/1..N.bin`; лишние `m` нейтрализуются `empty.bin`;
   - для Insert-gate: либо оставить gate отдельным подписанным/мелким модулем, который по Insert делает `require(boot)`, либо встроить ожидание Insert в `bootA` (он тоже должен быть <280 байт или подписан).
   - для VoxelWars можно оставить быстрый путь `HeliWreck`, но вместо одного большого signed payload грузить через него gate/boot-цепочку.
3. **`src/profile.h` и `tables/`**
   - для чистого `<280`-режима подпись **не нужна**: `signer.cpp`, `solver.cpp`, `bits.cpp`, `blake3`, `tables/` можно не использовать (оставить опционально);
   - если какой-то чанк всё же получился ≥280 байт, его можно подписать нашим `Signer` (смешанный режим) — тогда trailer обязателен;
   - порог проверяется по **размеру распакованного bytecode** (после `RSB1`/ZSTD), а не по размеру сжатого блоба.
4. **`src/main.cpp`**
   - добавить CLI-флаг `--chunks` (и при желании галочку в GUI) и передачу режима в `buildScript`/`LoaderOptions`;
   - обновить статусы: `Сборка чанков...`, `trigger appeared`, `patched modules N`.
5. **`scripts/` и правила Lua**
   - общее состояние на верхнем уровне — только **глобальные** переменные (top-level `local` не шарится между чанками);
   - каждый top-level блок/функция должен компилироваться в <280 байт; большие функции дробить на мелкие;
   - не использовать бесконечные циклы без `task.wait`.

### Плюсы и минусы

- **Плюсы:** не нужны таблицы подписи, BLAKE3 и Solve; не зависит от смены Key/Marker/таблиц валидатора; можно смешивать с подписью для крупных кусков; не нужен 24-байтный trailer.
- **Минусы:** жёсткое ограничение на размер каждого блока; неудобно для больших функций/таблиц; больше модулей и объектов в Workspace; сложнее загрузчик (placeholder + цепочка `bootA/bootB/chunks`); выше риск краша/поломки при массовом патче; в старом Voblox эта схема была более хрупкой.
- **Когда выбирать:** текущий подписанный payload — основной и более простой путь; `<280`-чанки — запасной вариант, если таблицы подписи перестанут подходить к новой версии Roblox, или если нужен вариант вообще без криптографии.

## Оффсеты и подпись

- Оффсеты структур памяти (DataModel, Instance, source-узел ModuleScript) — в `src/memory.h` / `src/memory.cpp` (`findProfileByVersion`).
- Ключ и маркер подписи — в `src/profile.h` (`Key = 0x74171870`, `Marker = 32 C4 6A 01`).
- Таблицы подписи 0.751 — в `tables/` (`signature-constant.bin`, `signature-linear-{a,b}.bin`, `signature-quadratic.bin`).
- После обновления Roblox может понадобиться новый профиль оффсетов и/или таблицы подписи. Подробнее: [`docs/OFFSETS.md`](docs/OFFSETS.md).

## Структура

```
Voblox/
├─ src/
│  ├─ main.cpp         — GUI (ImGui/DX11) + CLI --build/--inject
│  ├─ compiler.cpp/.h  — Luau-компилятор, Insert-gate, подпись payload
│  ├─ memory.cpp/.h    — память, Instance-дерево, патч цели, ожидание gate
│  ├─ launcher.cpp/.h  — поиск PID Roblox
│  ├─ document.h       — безопасное чтение UTF-8 Lua-файлов
│  ├─ signer.cpp/.h, solver.cpp/.h, bits.cpp, profile.h — подписант байткода
├─ tables/             — таблицы подписи 0.751 (4 файла)
├─ scripts/            — VoxelWars_78884249003161.lua (пример), example_minimal.lua
├─ third_party/        — Luau 0.751, Dear ImGui, BLAKE3
├─ lib/                — xxhash.dll, zstd.dll
├─ docs/               — ARCHITECTURE.md, OFFSETS.md, LLM_PROMPT.md
├─ tests/              — document.cpp
├─ build.bat, Voblox.bat, CMakeLists.txt
```

## Документация

- [Архитектура и загрузчик](docs/ARCHITECTURE.md)
- [Оффсеты, подпись и профили](docs/OFFSETS.md)
- [Промпт для LLM и правила Lua](docs/LLM_PROMPT.md)

## Лицензия

Код проекта — [MIT](LICENSE). Сторонние компоненты — в [NOTICE.md](NOTICE.md).


## VoxelWars — чит (ESP + ближайший aimbot + silent aim)

Скрипт: `scripts/VoxelWars_78884249003161.lua` (placeId `78884249003161`). Порт rage-чита Rocore на движок VoxelWars: хуки `GunRecoil.spreadDir`, `Ballistics.trace`, `HitPredict.fly`.

- **ESP:** рамка, HP-бар, имя + дистанция, линия к цели, точка головы; боты оранжевые.
- **Aimbot:** `Q` — вкл/выкл, `V` (удерживать) — всегда ближайшая видимая цель по 3D-дистанции, мгновенный снап (`Smooth = 1.0`), предсказание скорости/пинга.
- **Silent aim / no-spread:** выстрел перенаправляется в ближайшую видимую цель без разброса.
- **Проверка стен:** `WallCheck = true`, `workspace:Raycast`; непрозрачные стены блокируют выстрел, даже если `CanCollide = false`.
- **TEAM / FFA:** авто-детект по командам игроков/ботов; боты из `BotRigs`, союзники игнорируются.
- **Клавиши:** `RightShift` — ESP, `Q` — aimbot вкл/выкл, `V` — aimbot (удерживать), `F` — FOV-круг; `B` — магазин игры, не затрагивается.
- Настройки в `CFG`: `Fov`, `Smooth`, `MaxDist`, `BulletSpeed`, `Prediction`, `WallCheck`, `SilentAim`, `NoSpread`, `UseRmb`, `ForceFfa`, `IncludeBots`.

## Rocore — чит (ESP + aimbot)

Скрипт: `scripts/Rocore_124079485347539.lua` (placeId `124079485347539`).

- **ESP:** рамка, HP-бар, имя + дистанция, линия к цели, точка головы; цвета по команде.
- **Aimbot:** удержание `V` или `ПКМ` — всегда выбирает **ближайшую по дистанции видимую цель** (без sticky и без привязки к прицелу) и мгновенно наводит камеру (Head/Torso), с FOV-кругом-индикатором и предсказанием движения (`AssemblyLinearVelocity`).
- **Silent aim / rage:** при выстреле (ЛКМ) хук `WeaponControlService.muzzleCFrame` подменяет `muzzleCFrame` на `CFrame.lookAt(muzzle.Position, цель)` — серверный выстрел уходит точно в цель без движения камеры; `Ballistics.spread` обнуляется (`NoSpread = true`). **Wallbang (`IgnoreWalls = true`):** ближайшая цель выбирается по 3D-дистанции даже за стеной (wall-check отключён), а хук `Ballistics.passthrough` пропускает пулю через стены/укрытия до тела врага.
- **Команды:** `RightShift` — вкл/выкл ESP, `V`/ПКМ — aimbot (удерживать), `F` — FOV-круг.
- **Режимы:** авто-детект `TEAM` (ALPHA/BRAVO) и **FFA («все против всех»)**: если команд нет, все в одной команде или `LP.Team == nil`, team-check автоматически отключается и все цели считаются врагами.
- Настройки в начале файла: `CFG.Fov`, `CFG.Smooth`, `CFG.MaxDist`, `CFG.Prediction`, `CFG.BulletSpeed`, `CFG.WallCheck` (по умолчанию `true`), `CFG.IgnoreWalls` (по умолчанию `true` — игнорировать стены и стрелять через них), `CFG.SilentAim`, `CFG.SilentAimFov`, `CFG.NoSpread`, `CFG.ForceFfa`. По умолчанию `Smooth=1.0` (rage-снап), `SilentAim=true`, `NoSpread=true`.
