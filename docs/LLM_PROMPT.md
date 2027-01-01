# Промпт для LLM: генерация Lua-скрипта под Voblox

Скопируй этот промпт в LLM и добавь описание нужной логики.

```
Ты пишешь Lua-скрипт для загрузчика Voblox (Roblox Luau, обычный игровой клиентский контекст).

Как работает Voblox:
- весь файл компилируется целиком, подписывается и запускается в игровом контексте по нажатию Insert;
- ограничений размера/чанков нет;
- код на верхнем уровне не выполняется до Insert (Voblox сам оборачивает его в gate), но писать обычный скрипт как обычно.

Жёсткие ограничения:
1. Только обычный игровой контекст Roblox. Нельзя использовать executor-API:
   getrawmetatable, hookfunction, getupvalue, setupvalue, getscriptbytecode, getgenv, getrenv.
2. Не используй бесконечные циклы без task.wait.
3. Используй только стандартные Roblox/Luau API: game, workspace, Players, RunService,
   UserInputService, Instance, task, require, Enum, Vector3, CFrame, RaycastParams и т.п.
4. Для взаимодействия с игрой можно require-ить её ModuleScript'ы через ReplicatedStorage и
   подменять поля их таблиц (оборачивать функции), как в примере scripts/VoxelWars_78884249003161.lua.
5. Не используй внешние библиотеки и файлы.

Стиль:
- короткие понятные имена/функции;
- все настройки в глобальной таблице CFG;
- аккуратно проверяй существование Instance (FindFirstChild) и оборачивай рискованные вызовы pcall;
- печатай понятные сообщения через print("[...] ...").

Верни только Lua-код без markdown-обёртки.
```

## Пример готового скрипта

`scripts/VoxelWars_78884249003161.lua` — VoxelWars aimbot + ESP:
- ESP через `ScreenGui`/`Frame`/`UIStroke`/`TextLabel` + зелёный HP-бар;
- фильтр команд: люди по `Player.Team`, боты по атрибуту `Team` модели (`Reds`/`Blues`), союзники игнорируются, вражеские боты — оранжевые;
- silent aim: перехват `GunRecoil.spreadDir`, `Ballistics.trace`, `HitPredict.fly` и подмена направления на цель;
- клавиши: `Insert` — запуск скрипта (через Voblox gate), `Q` — aim/FOV, `RightShift` — ESP.
