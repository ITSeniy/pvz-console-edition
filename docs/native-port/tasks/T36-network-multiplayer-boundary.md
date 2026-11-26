# T36 — Граница сетевого мультиплеера (Co-op / Versus): исследование, аудит `NetDll`/`XNet` и архитектура

Сначала прочитать [agent-guide.md](../agent-guide.md), [input-seam.md](../input-seam.md), [T05b.md](../reports/T05b.md) и [T05c.md](../reports/T05c.md).

## Цель

Провести полное исследование для запуска **сетевой игры (Co-op и Versus по LAN / интернету)** в порте Plants vs. Zombies Console Edition (`584109FF`) — **без изменения поведения игры и без правок в `src/`**:

1. **Аудит сетевых импортов Xbox в образе (`default.xex`):** выяснить, что именно вызывает `NetDll_*`, `XNet*` и `XamUser*` (`generated/default/pvz_init.cpp`), есть ли в образе хоть какая-то нативная Xbox Live мультиплеерная логика или эти импорты используются только для XDK/FMOD/Leaderboards/Friends.
2. **Аудит границы 2-игрового локального мультиплеера и детерминизма:** описать, как устроены P1/P2 в Co-op и Versus (`LawnApp+0x9FC`, `LawnApp+0xAB4`, `GamepadControls`, `SeedChooserScreen`, `Board`, `LocalPlayers`, `BridgeMnkDriver`, `mouse_bridge`), какие есть источники недетерминизма вне уже решённых T05b/T05c (часы, RNG, плавающая точка Win↔Linux, хост-состояние мыши/курсора, пауза при потере фокуса, аудио/видео тайминги).
3. **Архитектура сетевого мультиплеера (`src/net/`) и протокол для T37:** сравнить варианты (детерминированный lockstep с input delay / rollback через снапшоты против репликации состояния `Board`), выбрать оптимальный и расписать конкретный дизайн:
   - формат сетевого кадра ввода (P1/P2 геймпад **и** независимая мышь/клавиатура на обоих ПК!),
   - рукопожатие сессии (версия, режим Co-op/Versus, `seed`, `clock`, синхронизация выбора уровня / `SeedChooser` / P2 join),
   - детектор рассинхрона (периодический лёгкий хэш состояния `Board` / `state_dump` + реакция на desync),
   - транспорт (кроссплатформенный UDP Windows + Linux, LAN-поиск + прямое подключение по IP:port + задел под relay/hole-punching, без GPL-зависимостей),
   - **автоматическая проверка на одной машине** (запуск двух процессов `pvz-console-edition` по `127.0.0.1` в Co-op и Versus с пошаговым сравнением хэшей состояния!).

## Входы

- `.cache/pvz-image.bin`, `generated/default/pvz_init.cpp`, `generated/default/pvz_recomp.*.cpp`.
- `docs/native-port/data/xbox-function-classes.csv`, `src/xbox_names.h` (T24).
- `src/deterministic_replay.cpp`, `src/state_dump.cpp`, `src/local_players.h`, `src/bridge_mnk_driver.h`, `src/mouse_bridge.cpp`, `src/input_backend.cpp`.
- Регрессии мультиплеера: `scripts/run_multiplayer_regression.ps1`, `tests/replays/multiplayer_*.csv`, `tests/replays/feedback_coop_*.csv`, `tests/replays/feedback_vs_*.csv`.

## Требования

### 1. Статический аудит `NetDll_*` / `XNet*` / `XamUser*`
- Написать скрипт `scripts/analyze_network_seam.py` (с режимом `--check`), аналогичный `scripts/analyze_input_seam.py`:
  - сканирует `.cache/pvz-image.bin` на прямые переходы из `game` и `sexy` во все сетевые и Live-импорты (`NetDll_*`, `XNet*`, `XamUserAreUsersFriends`, `XamUserCreateStatsEnumerator`, `XamUserGetXUID`, `XamUserCheckPrivilege`, и т.п.);
  - формирует `docs/native-port/data/network-seam.csv` с ролью каждого узла (leaderboards, stats, fmod/debug, xdk-crt, unused и т.д.);
  - `--check` проверяет `uncovered_count == 0` и отсутствие ошибок CSV.

### 2. Карта детерминизма и P1/P2 для сетевой синхронизации
В `docs/native-port/network-multiplayer.md` документально (со ссылками на конкретные адреса/файлы/смещения) зафиксировать:
1. **Жизненный цикл 2-игрового матча** (Co-op и Versus): вход с главного меню, подключение P2 (`LawnApp+0xAB4`), выбор семян (`SeedChooserScreen`), игровой цикл (`Board::Update` на 100 Hz), пауза/рестарт/выход, экран наград/конца матча.
2. **Полный вектор входов одного тика (100 Hz):**
   - что именно попадает в симуляцию от P1 и P2 при игре на геймпадах (`X_INPUT_GAMEPAD` / `Sexy::Gamepad`),
   - что именно попадает от мыши и клавиатуры через `mouse_bridge.cpp` / `service_mouse.cpp` / `BridgeMnkDriver` (координаты курсора, клики, перетаскивание, сбор солнца, горячие клавиши) — и **можно ли синхронизировать двух PC-игроков с независимыми мышками** без переписывания всей `Board`, или какие минимальные точки в `mouse_bridge` должны читать «логический ввод P1/P2» вместо локального курсора ОС.
3. **Аудит источников недетерминизма:**
   - RNG: все генераторы (`Sexy::Rand`, `MTRand`, `XNetRandom`, `std::rand` в `src/`), как они инициализируются при старте матча;
   - Время: `QueryPerformanceCounter` / `GetTickCount` / `time()` / `pvz_deterministic_clock`, шаг симуляции vs частота отрисовки (`display_sync.cpp`, `pvz_gamepad_repeat_fix`);
   - Хост-зависимости: локальный профиль (`user_data_root` — открытые растения/достижения/слоты семян в Co-op и Versus!), локализация/разрешение окна (логические координаты `1280×720` vs физическое окно `pvz_native_resolution`), пауза при Alt-Tab.
4. **Лёгкий хэш состояния для детекции десинхронизации:**
   - Какие поля из `src/state_dump.cpp` (или `Board` + пулы растений/зомби/снарядов/солнц + RNG state) дают быстрый (доли миллисекунды раз в N тиков) и надёжный 64-битный хэш состояния матча.

### 3. Архитектура и спецификация для T37 (`src/net/`)
- Обосновать выбор архитектуры (Lockstep + input delay vs Rollback vs State Sync) и зафиксировать:
  - структуру модулей `src/net/` (транспорт UDP без сторонних тяжёлых/GPL библиотек — POSIX sockets + Winsock2, протокол пакетов, менеджер сессии, буфер входов lockstep, детектор desync);
  - протокол лобби/подключения (CLI-флаги для MVP: `--pvz_net_host=<port>`, `--pvz_net_join=<ip:port>`, `--pvz_net_delay=<ticks>`, а также план интеграции в ImGui/меню порта);
  - обработку рассинхрона и разрыва связи;
  - план пошаговой реализации: **T37** (MVP lockstep по UDP + loopback тест 2 процессов на одной машине в Co-op и Versus) → **T38** (UI лобби, LAN discovery, поддержка независимой мыши для обоих игроков, NAT traversal / relay).

### 4. Ограничения
- **Не изменять** `src/*`, `CMakeLists.txt`, `generated/`, `assets/`, `.cache/`, `rexglue-sdk/`.
- Только исследовательский скрипт (`scripts/analyze_network_seam.py`), таблица (`docs/native-port/data/network-seam.csv`), спецификация (`docs/native-port/network-multiplayer.md`) и отчёт (`docs/native-port/reports/T36.md`).
- Не копировать код из GPL/LGPL-проектов.

## Критерии приёмки

1. `python -I scripts/analyze_network_seam.py --check` проходит с `uncovered_count == 0` и `csv_errors == []`; по каждому сетевому/Live импорту `default.xex` есть подтверждённый ответ, кто его вызывает.
2. В [network-multiplayer.md](../network-multiplayer.md) дана полная карта P1/P2 ввода (геймпад + мышь), аудит источников недетерминизма (RNG, часы, профили/анлоки, разрешение, Alt-Tab) и спецификация протокола/модулей `src/net/`.
3. Описан воспроизводимый план автоматического loopback-теста (2 процесса на одном ПК) для T37 с проверкой равенства хэшей состояния.
4. `cmd /c "build.bat test < NUL"` проходит без регрессий (**44/44**).
5. В разделе 7 [T36.md](../reports/T36.md) сформулированы конкретные архитектурные вопросы к владельцу перед запуском T37 (например: lockstep input-delay vs rollback в MVP; формат анлоков/профиля хоста для гостя в Co-op/Versus; нужен ли дуал-маус сразу в T37 или сначала геймпады + P1 мышь).

## Что сдать

- `scripts/analyze_network_seam.py`
- `docs/native-port/data/network-seam.csv`
- `docs/native-port/network-multiplayer.md`
- `docs/native-port/reports/T36.md`
