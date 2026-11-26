# T37 — Сетевой мультиплеер MVP (`src/net/`): Deterministic Lockstep по UDP и loopback-тест

Сначала прочитать [agent-guide.md](../agent-guide.md), [network-multiplayer.md](../network-multiplayer.md) и [T36.md](../reports/T36.md).

## Цель

Реализовать рабочий MVP сетевого мультиплеера (**Co-op** и **Versus**) поверх архитектуры **Deterministic Lockstep + настраиваемый Input Delay** в `src/net/` (Windows + Linux, без сторонних/GPL-зависимостей), доказанный:
1. модульными тестами протокола, UDP-сокета, кольцевого буфера и хэша состояния в CTest;
2. автоматическим **loopback-тестом двух живых процессов** `pvz-console-edition.exe` по `127.0.0.1` в режимах **Co-op** и **Versus** с `0` рассинхронов и побайтно совпадающими дампами состояния (`compare_state_dumps.py`).

## Согласованные решения владельца (из T36)

- **Модель синхронизации:** Deterministic Lockstep + настраиваемый `--pvz_net_delay` (default `3` тика = 30 мс при 100 Hz) + окно избыточности `K = 4..6` тиков в каждом UDP-пакете.
- **Управление в T37:** геймпады P1/P2 + мышь/клавиатура P1 (через существующий `mouse_bridge` / `BridgeMnkDriver`). Независимый **дуал-маус** (`mouse_players[2]`) в T37 **не реализуется** — он вынесен в T38.
- **Профили и анлоки:** в `PKT_WELCOME` передаётся контрольный хэш/маска флагов анлоков (включая `pvz_test_unlock`), при несовпадении выводится явное предупреждение в лог; для MVP и loopback-теста используется общий профиль / `--pvz_test_unlock=true`.
- **Реакция на десинхронизацию:** `--pvz_net_desync_action` (`log` по умолчанию, `abort` для тестов) — при первом расхождении `STATE_HASH` **всегда** логируется `PvZ net desync at tick T: local=... remote=...` и сохраняется диагностический дамп состояния (формат `state_dump.cpp`).

## Входы

- [network-multiplayer.md](../network-multiplayer.md) (разделы 2–6), [T36.md](../reports/T36.md).
- `src/input/xinput_seam.{h,cpp}`, `src/input/input_backend.{h,cpp}`, `src/mouse_bridge.cpp`, `src/mouse_input.h`.
- `src/deterministic_replay.cpp`, `src/native/diagnostic_policy.cpp`, `src/state_dump.cpp`, `src/game_settings.cpp`.
- `scripts/compare_state_dumps.py`, `scripts/run_multiplayer_regression.ps1`, `tests/replays/multiplayer_*.csv`.

## Требования к реализации

### 1. Модули `src/net/` (кроссплатформенный C++23, Windows + Linux)
- **`src/net/udp_socket.{h,cpp}`:** неблокирующий UDP-сокет поверх `Winsock2` (`ws2_32` в `CMakeLists.txt` на Windows) и POSIX (`<sys/socket.h>`, `<netinet/in.h>`, `<arpa/inet.h>`, `<fcntl.h>`) на Linux. Никаких `<Windows.h>` вне `udp_socket.cpp` (под `#ifdef _WIN32`).
- **`src/net/net_protocol.{h,cpp}`:** детерминированная бинарная сериализация в network byte order (big-endian), magic `'PVZN'`, версия протокола, типы пакетов:
  - `PKT_HELLO` (Client → Host): `magic`, `proto_ver`, `xex_sha256[32]`, `client_nonce`, `unlock_flags`.
  - `PKT_WELCOME` (Host → Client): `proto_ver`, `xex_sha256[32]`, `session_seed` (`u32`), `clock_epoch` (`u32`), `input_delay` (`u8`), `hash_interval` (`u16`), `cursor_mode` (`u8`), `unlock_flags` (`u32`), `accepted` (`u8`, отказ при несовпадении `xex_sha256`/`proto_ver`).
  - `PKT_TICK_INPUT` (P2P каждый тик): `player_slot` (`0`/`1`), `ack_tick` (`u32`), `base_tick` (`u32`), `count` (`u8`, до 6 последних тиков для маскировки потерь UDP), для каждого тика — `X_INPUT_GAMEPAD` (12 байт) + компактный массив `MouseInputEvent` (если `player_slot == 0`).
  - `PKT_STATE_HASH` (P2P раз в `hash_interval` тиков): `tick` (`u32`), `state_hash` (`u64`).
  - `PKT_PING` / `PKT_PONG` / `PKT_BYE`: замер RTT, heartbeat и чистое закрытие сессии (таймаут разрыва связи — 5 с без пакетов → лог + переход в `Disconnected`).
- **`src/net/state_hash.{h,cpp}`:** быстрый 64-битный FNV-1a `ComputeNetStateHash(const uint8_t* base)` без аллокаций: `LawnApp` (`game_mode`, `game_scene`), MT19937 (`0x828924E8`, 625 слов), `Board` (`paused`, `sun`, `sun_p2`, живые слоты пулов `plants`/`zombies`/`projectiles`/`coins`), `GamepadControls` P1/P2 (`user_index`, `cursor_x/y`, `state`, `selected_packet`).
- **`src/net/lockstep_session.{h,cpp}`:** конечный автомат (`Idle → Handshake → Playing → Desynced / Disconnected`), `InputRingBuffer`, барьер lockstep перед логическим тиком `sub_8247FFC0` (ожидание ввода для `tick` с поллингом UDP и периодическим resend последнего окна, без зависания при `Disconnected`), сверка `STATE_HASH` и запуск дампа при desync.
- **`src/net/net_input_bridge.{h,cpp}`:**
  - CLI CVars:
    - `pvz_net_host` (`uint32`, default `0`, UDP-порт хоста),
    - `pvz_net_join` (`string`, default `""`, `ip:port` для клиента),
    - `pvz_net_delay` (`uint32`, default `3`),
    - `pvz_net_hash_interval` (`uint32`, default `10`, `0` = выкл),
    - `pvz_net_desync_action` (`string`, default `"log"`, значения `log` | `abort`),
    - `pvz_net_desync_dump` (`string`, default `""`, путь для сохранения дампа при desync; если пусто — `logs/net-desync-tick-<T>.json`).
  - Когда сетевая сессия активна:
    1. В `src/input/xinput_seam.cpp` слот локального игрока читает локальный ввод (и отправляет в `LockstepSession`), а слот удалённого игрока получает `X_INPUT_GAMEPAD` строго из буфера `LockstepSession` для текущего тика `T` (с пометкой подключённого P2 для `XInputGetState`).
    2. Локальный `MouseInputEvent` P1 (на хосте) захватывается, буферизуется на `delay` тиков, отправляется клиенту и воспроизводится на обоих ПК строго на тике `T`.
    3. Принудительно активируется детерминированная политика на время сессии: `session_seed` для MT19937 (`0x824943A0`) и CRT `rand` (`sub_825F9810`), `session_epoch` для системных часов, один шаг `UpdateF` (`f1 = 1.0`) на логический тик (`sub_824752F0`), `pvz_gamepad_repeat_fix = true`, запрет локальной автопаузы при Alt-Tab (`pvz_pause_on_focus_loss`).
  - Когда `pvz_net_host == 0` и `pvz_net_join == ""` (по умолчанию): **нулевой оверхед**, поведение игры не меняется вообще.

### 2. Тестирование и доказательство
- **Unit-тесты (`tests/net_lockstep_test.cpp`, подключить в CTest):**
  - Round-trip сериализация всех типов пакетов (`PKT_HELLO`, `PKT_WELCOME`, `PKT_TICK_INPUT` с геймпадом и событиями мыши, `PKT_STATE_HASH`, `PKT_PING`/`PONG`/`BYE`), защита от битых/усечённых пакетов.
  - UDP loopback (`127.0.0.1`, эфемерные порты): отправка и приём между двумя `UdpSocket`.
  - `LockstepSession` + `InputRingBuffer`: корректное прохождение `Handshake → Playing`, маскировка потери 1–3 последовательных пакетов через окно избыточности, детекция `Desync` при подмене хэша, таймаут `Disconnected`.
  - `ComputeNetStateHash`: детерминированность на синтетическом буфере и чувствительность к изменению любого отслеживаемого поля (sun, RNG, позиция растения/зомби, курсор).
- **Скрипт живого loopback-теста (`scripts/run_net_loopback_test.ps1`):**
  - Запускает два живых процесса `build/pvz-console-edition.exe` (Host P1 и Client P2) по `127.0.0.1` с раздельными `user_data_root` (скопированными из одного чистого профиля), `--pvz_net_delay=3 --pvz_net_hash_interval=1 --pvz_net_desync_action=abort --pvz_test_unlock=true`.
  - Проверяет **два сценария**: **Co-op** и **Versus** (не менее 1500–3000 тиков, включая вход P2, выбор семян и активный геймплей на `Board` с действиями обоих игроков).
  - Сравнивает `host-state.jsonl` и `client-state.jsonl` через `python -I scripts/compare_state_dumps.py` — должно быть **0 различающихся кадров и полей**, `desync_count == 0`, `exit_code == 0` у обоих процессов.
  - **Отрицательный контроль:** прогон с намеренно подменённым хэшем (или в unit-тесте, или через диагностический тест) подтверждает, что детектор desync срабатывает и сохраняет диагностический дамп.

### 3. Ограничения
- Не редактировать `generated/`, `assets/`, `.cache/`, `rexglue-sdk/`, `tools/linux-sysroot/`.
- Не менять дефолты нативных флагов (`pvz_native_render`, `pvz_native_audio`, `pvz_native_io`, `pvz_native_input` остаются `true`).
- Не подключать GPL/LGPL библиотеки (никакого ENet/GGPO/копирования чужого кода — только стандартные сокеты ОС).
- Не реализовывать UI лобби и дуал-маус в T37 (это T38).

## Критерии приёмки

1. `.\build.bat` и `.\build-linux.bat` компилируются и линкуются без ошибок (Win32 `ws2_32` изолирован под `#ifdef _WIN32`, Linux использует POSIX-сокеты).
2. `cmd /c "build.bat test < NUL"` проходит полностью (**46/46+**), включая новый `net_lockstep` тест.
3. Живой loopback-тест `scripts/run_net_loopback_test.ps1` проходит для **Co-op** и **Versus**: оба процесса завершаются с `exit_code == 0`, `desync_count == 0`, `compare_state_dumps.py` возвращает **0 расхождений** на всём окне.
4. Подтверждена работа детектора десинхронизации с сохранением диагностического дампа.
5. Штатные регрессии T12 (`shop`, `services`, `multiplayer`, `feedback`) без сетевых флагов проходят **276/276** (отсутствие регрессий в офлайн-режиме).
6. Отчёт `docs/native-port/reports/T37.md` содержит воспроизводимые команды, результаты loopback-прогонов (Co-op и Versus), замеренный RTT/трафик и список открытых нюансов перед T38 (UI лобби, LAN discovery, дуал-маус, NAT traversal).

## Что сдать

- `src/net/` (`udp_socket.{h,cpp}`, `net_protocol.{h,cpp}`, `state_hash.{h,cpp}`, `lockstep_session.{h,cpp}`, `net_input_bridge.{h,cpp}`) и минимальные точки интеграции в `src/` + `CMakeLists.txt`.
- `tests/net_lockstep_test.cpp`
- `scripts/run_net_loopback_test.ps1` и реплеи для loopback-проверки (`tests/replays/net_loopback_*.csv`).
- Отчёт [T37.md](../reports/T37.md).
