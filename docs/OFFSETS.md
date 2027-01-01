# Оффсеты, подпись и профили

## Что это и зачем нужно

**Оффсеты** — смещения полей внутри памяти процесса Roblox (DataModel, Instance-дерево, `ModuleScript` source-узел, строки, LocalPlayer/Character). Они нужны **загрузчику Voblox**, чтобы находить нужные объекты и подменять source-узел целевого модуля. Lua-скриптам оффсеты не нужны.

**Подпись** — 24-байтный трейлер Luau-байткода, который требует валидатор Roblox для bytecode ≥280 байт. Voblox подписывает payload сам (таблицы в `tables/`).

Профиль подбирается автоматически по `version-<hash>` из пути клиента и проверяется на живом процессе (чтение DataModel/Workspace). Это не динамический автосканнер: после обновления Roblox может понадобиться новый профиль и/или новые таблицы подписи.

Сейчас поддерживается `version-dad5a61e875c45b3` (Roblox 0.751.0.7511608).

## Оффсеты (`src/memory.h`, `src/memory.cpp`)

| Поле | Значение | Назначение |
|---|---|---|
| BASE | динамически (`EnumProcessModules` / `GetModuleInformation`), fallback `0x7FF677540000` | база главного модуля |
| FAKE_DM | `0x940F410` | указатель на FakeDataModel |
| DM_OFFSET | `0x1F8` | смещение DataModel внутри FakeDataModel |
| NAME | `0x68` | RobloxString имени Instance |
| CHILDREN | `0x70` | вектор детей |
| PARENT | `0x60` | родитель |
| CLASSDESC / CLASSNAME | `0x18` / `0x8` | ClassDescriptor / имя класса |
| LOCALPLAYER | `0x118` | LocalPlayer у Players |
| CHARACTER | `0x2D0` | модель персонажа у Player |
| TEAM | `0x310` | Team у Player |
| SOURCE_NODE | `0x120` | embedded source-узел ModuleScript |
| SB_DATA/SIZE/CAP/FLAG | `0x18` / `0x28` / `0x30` / `0x40` | поля source-строки |
| SB_TAG / SB_ID | `0x10` / `0x38` | variant tag / уникальный id |
| CORE_BITS | `0x130`, `0x2B0`, `0x430` | флаги RobloxScript/core |

Цели патча:
- быстрый путь для VoxelWars: `HeliClient/HeliWreck` (приоритет), fallback — `HeliClient/BomberWreck`;
- универсальный путь для других игр (`--generic` или если `HeliWreck` не найден): пул игровых `ModuleScript` в PlayerScripts/StarterPlayerScripts/StarterGui/StarterPack/ReplicatedFirst/ReplicatedStorage (лимиты: 180 всего, 30 на верхнеуровневую папку; исключения: PlayerModule, CoreGui, Packages, CmdrClient, ShowcaseDancers, Resources, Voxel; Character/Backpack не патчатся — они пересоздаются при смерти/респавне). Триггер сохраняет оригинальный результат модуля через placeholder `o`, а loader затем возвращает placeholder'ам их исходные source-узлы.

## Подпись (`src/profile.h`, `tables/`)

| Параметр | Значение |
|---|---|
| Key | `0x74171870` |
| Marker | `32 C4 6A 01` (`0x016AC432`) |
| Trailer | 24 байта: `S[0..15] + (S[0..3]^Key) + (S[0..3]^Marker)` |
| Digest | `BLAKE3(payload)[4..16]` (12 байт) |
| Модель | квадратичная `Evaluate(S) == Digest` над GF(2) |

Таблицы в `tables/`:
- `signature-constant.bin` — 16 Б;
- `signature-linear-a.bin` — 4096×16 Б;
- `signature-linear-b.bin` — 4096×16 Б;
- `signature-quadratic.bin` — 245760×16 Б.

Для 0.751 таблицы совпадают с таблицами 0.742 (linear-a/b в памяти переставлены; XOR эквивалентен). Код подписи: `src/signer.cpp`, `src/solver.cpp`, `src/bits.cpp`, `third_party/blake3`.

## Как добавить новую версию

1. Сверьте структуры памяти и валидатор новой версии (IDA/дамп).
2. При необходимости обновите `Offsets`/`findProfileByVersion` в `src/memory.cpp` и Key/Marker в `src/profile.h`.
3. Если изменились таблицы подписи — замените 4 файла в `tables/`.
4. При необходимости обновите список целевых модулей (`HeliWreck`/`BomberWreck`).
5. Пересоберите `Voblox.exe` (`build.bat`) и проверьте на живом клиенте.
