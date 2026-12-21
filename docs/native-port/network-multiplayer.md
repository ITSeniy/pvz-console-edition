# Граница сетевого мультиплеера (Co-op / Versus): аудит и архитектура (`T36`)

Исходный образ: `.cache/pvz-image.bin` (SHA-256 `27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea`).
Анализ импортов выполнен скриптом [analyze_network_seam.py](../../scripts/analyze_network_seam.py) и зафиксирован в [network-seam.csv](data/network-seam.csv).
В рамках T36 код порта (`src/*`, `CMakeLists.txt`, `generated/*`) не изменялся.

---

## 1. Аудит сетевых и Live-импортов Xbox (`default.xex`)

**Проверено статически по `.cache/pvz-image.bin` и `generated/default/pvz_init.cpp`:**
в таблице импортов `default.xex` присутствуют **48** сетевых/Live-импортов (`__imp__NetDll_*`, `__imp__XNet*`, `__imp__XamUser*`, `__imp__XamSession*`, `__imp__XamVoice*`). Полный обратный обход графа вызовов (`python -I scripts/analyze_network_seam.py --check`) даёт **38** прямых рёбер из `game` и `sexy` и **0** непокрытых узлов.

**Главный вывод:** в `default.xex` **нет никакой нативной сетевой мультиплеерной логики Xbox Live**. Весь мультиплеер (Co-op и Versus) в оригинальной игре реализован строго локально для двух контроллеров на одной консоли. Все 48 импортов распределяются по 6 неигровым подсистемам:

| Подсистема (`subsystem`) | Рёбер из `game`/`sexy` | Импорты и вызывающие | Назначение в Xbox |
|---|---:|---|---|
| `fmod-debug` | 2 | `NetDll_WSAStartup/Cleanup`, `socket`, `closesocket`, `ioctlsocket`, `bind`, `listen`, `accept`, `recv`, `send`, `WSAGetLastError` ← `0x824E50C0`, `0x8254A668` (`Sexy::FModSoundManager`) | Встроенный в FMOD `NetEventSystem` (TCP-сервер профилировщика/аудиоотладки в `middleware`). |
| `fmod-audio` | 1 | `XamUserGetDeviceContext` (`0x8275A5DC`) ← `0x82470058` | Контекст аудиовывода FMOD Xenon (см. T28/T34). |
| `leaderboards` | 16 | `XamUserCreateStatsEnumerator`, `XamUserGetXUID`, `XNetLogonGetTitleID`, `XamSessionCreateHandle`, `XamSessionRefObjByHandle` ← `0x824E76E0..0x824E9B68` (`"Couldn't get XUID for player %d"`) | Чтение и отправка таблиц рекордов / статистики Xbox Live. |
| `profile` | 16 | `XamUserGetSigninState`, `XamUserGetSigninInfo`, `XamUserGetXUID`, `XamUserRead/WriteProfileSettings` ← `0x8213E3B0` (`Board`), `0x821C1858` (`MainMenu`), `0x824778E8/C10` (`SexyAppBase`), `0x8254AD28..B9E0` (`Sexy::Xbox360PlayerInfo`) | Проверка входа локальных профилей P1/P2, чтение/запись настроек профиля. |
| `xonline-init` | 3 | `NetDll_XNetStartup/Cleanup/Random/UnregisterInAddr/GetConnectStatus/QosListen/QosRelease/GetOpt`, `WSASendTo`, `XamVoiceClose` ← `0x82477B38`, `0x82482018` (`Sexy::SexyAppBase`) | Общая инициализация/деинициализация XOnline/XNet при старте и выходе из игры. |
| `xdk-crt-only` | 0 | `XamUserAreUsersFriends`, `XamUserCheckPrivilege`, `NetDll_setsockopt/select/WSAGetOverlappedResult/recvfrom/WSARecvFrom`, `NetDll_XNetRegisterKey/XnAddrToInAddr/InAddrToXnAddr/Connect/QosLookup/GetTitleXnAddr/ReplaceKey`, `XamVoiceHeadsetPresent/SubmitPacket/Create` | Внутренние обвязки `crt-xdk` (статически не достигаются из `game` и `sexy`). |

Следовательно, сетевой мультиплеер в порте строится **на хосте (`src/net/`) поверх детерминированного локального 2-игрового контура**, без эмуляции XNet/XLive-сессий.

---

## 2. Жизненный цикл 2-игрового матча и карта входов P1 / P2 (100 Hz)

### 2.1. Жизненный цикл локального матча (Co-op и Versus)

Проверено по `src/xbox/LawnApp.h`, `src/xbox/GamepadControls.h`, `src/mouse_bridge.cpp` и `src/gamepad_repeat.cpp`:

1. **Профили и слоты игроков:**
   - `LawnApp+0x9FC` (`profile`) — указатель на `Sexy::Xbox360PlayerInfo*` игрока P1 (индекс `0`).
   - `LawnApp+0xAB4` (`secondary_user`, `int32_t`) — индекс контроллера/игрока P2 (`1`, либо `-1`, если второй игрок не подключён).
   - `sub_821B0140` (см. [input-seam.md](input-seam.md)) опрашивает оба слота через `XInputGetState` (`0x822CB588`) и при отключении контроллера выставляет флаг паузы `LawnApp+0xB06`.
2. **Подключение P2 и выбор сторон (`SeedChooserScreen` / `WaitForSecondPlayer`):**
   - Вход в Co-op или Versus из `MainMenu` (`LawnApp+0x908`) / `ChallengeScreen` (`LawnApp+0x934`) открывает экран ожидания/подтверждения второго игрока (`kWaitForSecondPlayer`, отслеживается в `src/mouse_bridge.cpp:2121`).
   - На экране выбора семян `SeedChooserScreen` хранит курсоры/наведения по смещению `chooser + 0xEAC + user*4`, позиции рамок P1/P2 по `+0xE8C/+0xE94 + user*4`, а активную сторону — по `+0xEA8` (`mouse_bridge.cpp:291, 3228-3252`).
3. **Игровой цикл (`Board`, 100 Hz):**
   - `LawnApp+0x900` (`board`, vtable `0x820B728C`), `LawnApp+0x9CC` (`game_mode`: Versus = `76`, Co-op = `77..89` и др.), `LawnApp+0x9D0` (`game_scene`: `3` = `kScenePlaying`).
   - Логический шаг вызывается через `sub_8247FFC0` → `WidgetManager::Update` (`0x824A6140`) → `WidgetContainer::UpdateAll` (`0x82492618`) → `Board::Update` (`0x8213E3B0`) → `GamepadControls::Update` (`0x8218B8A0`).
   - Контроллеры игроков на доске: `Board+0x1B0` (контроллер 0) и `Board+0x1B4` (контроллер 1). В каждом `GamepadControls`:
     - `+0x9C` (`player_index`): индекс слота (`0` или `1`);
     - `+0xA0` (`user_index`): привязанный XInput-индекс (`0` или `1`, в Versus стороны могут меняться, поэтому `MouseControls` ищет `controls+0xA0 == user`, `mouse_bridge.cpp:589-594`);
     - `+0xC4` (`zombie_side`): флаг стороны зомби (в Versus использует второй `SeedBank` по `Board+0x1A8`, `mouse_bridge.cpp:580-581`);
     - `+0x58/+0x5C` (`cursor_x/y`) и `+0x74/+0x78` (`target_x/y`);
     - `Board+0x55F4` (`sun` P1/растения) и `Board+0x55F8` (`sun_p2` / мозги P2 в Versus).
4. **Пауза, рестарт, конец матча:**
   - Флаг паузы: `Board+0x1D9` (`paused`).
   - Завершение матча переводит игру на `AwardScreen` (`0x8212BFE0`) / `VSResultsMenu` (`0x822894D0`), откуда возможен рестарт или возврат в меню.

### 2.2. Полный вектор входов одного тика (100 Hz)

Для точного воспроизведения одного логического шага на удалённом ПК достаточно передать входные данные каждого игрока (`user = 0` и `user = 1`):

1. **Геймпад (`X_INPUT_GAMEPAD`, 12 байт на игрока):**
   - `buttons` (`uint16_t`), `left_trigger` (`uint8_t`), `right_trigger` (`uint8_t`), `thumb_lx`, `thumb_ly`, `thumb_rx`, `thumb_ry` (`4 × int16_t`).
   - Читается игрой на каждом тике через `XInputGetState` (`0x822CB588` → `src/input/xinput_seam.cpp`), а автоповтор и фронты кнопок вычисляются детерминированно внутри `Sexy::Gamepad::Update` (`0x82580D88`, `src/gamepad_repeat.cpp` по счётчику шагов `WidgetManager+0x38`).
2. **Мышь и клавиатура (`MouseInputEvent`, `src/mouse_input.h`):**
   - `BridgeMnkDriver` (`src/bridge_mnk_driver.h`) преобразует клавиатуру (пакеты семян `0..9`, лопата `kKeyShovel=10`, пауза `Escape→Start`) и события мыши в логические события `MouseInputEvent` (`kind`: `Move | Button | Wheel | Cancel | Key`, `point` в логических координатах `1280×720` после `MapUiPointer`/`MapBoardPointer`, `click`, `down`, `delta`, `reason`).
   - `DispatchWidgets` (`mouse_bridge.cpp:2070`) дренирует `MouseInputStream` перед `WidgetManager::Update` (`0x824A6140`), а `ApplyPointer` (`mouse_bridge.cpp:2142`) записывает позицию курсора в `GamepadControls+0x74/+0x78`.

### 2.3. Поддержка независимых мышек у обоих игроков (P1 и P2)

**Ответ на архитектурный вопрос:** *Можно ли синхронизировать двух PC-игроков с независимыми мышками без переписывания `Board`?*
**Да.** Сейчас `mouse_bridge.cpp` хранит одно глобальное состояние мыши (`pointer`, `mouse_events`, `mouse_buttons`, `selection`, `item_drag`, `console_pointer`, `beghouled_mouse`, `console_shovel`) и сверяет владельца с `pvz::MouseUserIndex()` (`mouse_bridge.cpp:2146, 2209`). Кроме того, `PublishReplayMouseBatch` (`mouse_bridge.cpp:2250`) уже умеет программно подавать пакет `MouseInputEvent` в поток.

Для одновременной игры с двух ПК на мышках достаточно:
1. Вынести перечисленные поля `mouse_bridge.cpp` в структуру `PlayerMouseState mouse_players[2]` (индекс `0` для P1, `1` для P2).
2. В `DispatchWidgets` дренировать оба потока (`mouse_players[0].stream`, `mouse_players[1].stream`), подставляя `active_mouse_user = 0` или `1` в `MouseUserIndex()` и `RouteMouseGuestCall` (`mouse_bridge.cpp:607`).
3. В `ApplyPointer` (`sub_8218B8A0`) читать `mouse_players[user].pointer` для каждого `GamepadControls` по его `controls+0xA0`.
4. В сетевом режиме: локальный ввод ПК-хоста публикуется в `user=0` (и отправляется по сети), локальный ввод ПК-гостя — в `user=1` (и отправляется по сети); оба клиента исполняют локальный и удалённый потоки синхронно на тике $T$.

---

## 3. Аудит источников недетерминизма (вне T05b/T05c)

По результатам T05b/T05c Adventure (5000), Versus (6000), Heavy Weapon (3000), Меню (5000) и Zen (5000) уже дают **побайтно идентичные** дампы состояния при включении `pvz_deterministic_seed`, `pvz_deterministic_clock`, `pvz_replay_frame_locked` и `pvz_gamepad_repeat_fix=true`. Для сетевого lockstep проверены все оставшиеся источники расхождений:

| Источник | Где в коде | Риск для сети | Решение в сетевой сессии |
|---|---|---|---|
| **Глобальный RNG (`Sexy::MT19937`)** | `0x828924E8`, seed через `0x824943A0`, вызовы `0x824AC4C0` | Разный seed на хосте и госте | Хост генерирует `session_seed` (`uint32_t`) и передаёт его в `WELCOME`; оба процесса применяют `0x824943A0` до старта. |
| **CRT RNG (`rand`/`srand`)** | `0x825F9810`, seed в `0x82482114`, reseed частиц `0x8228170C/76C` | В `diagnostic_policy.cpp` подмена активна только при `RenderDiagnosticPolicy()` | Включить ту же детерминированную политику `sub_825F9810` при активной сетевой сессии (с `session_seed`), чтобы исключить дрейф даже при редких обращениях к CRT `rand`. |
| **`NetDll_XNetRandom`** | `0x8275A78C` (`crt-xdk` `0x82656B28`) | Нулевой: вызывается только из `XOnlineCleanup` | Не влияет на симуляцию. |
| **Системные часы (`time32`)** | `0x825F9600` → `0x82616558` → `KeQuerySystemTime` | Разное wall-clock время на двух ПК | В сетевой сессии принудительно включать логику `pvz_deterministic_clock` (`session_epoch + tick * 10 ms`). |
| **Порядок `Draw` / `Update` (CutScene)** | `sub_82478108` ждёт `Board+0x560C > 0` перед preview zombies (`0x8217C7D8`) | Если один ПК пропустил первый `Present`, `PlaceStreetZombies` сдвигается на 1 тик | Использовать ту же задержку `sub_82478108` до первого `Draw` + барьер lockstep по `tick` (оба ПК начинают тики `Board` синхронно). |
| **Дробное обновление (`UpdateF`)** | `sub_824752F0` → `WidgetManager::UpdateF` (`0x824A6198`) | Зависимость от wall-clock `dt` рендера | В сетевой сессии блокировать wall-clock `sub_824752F0` и вызывать ровно один шаг `f1 = 1.0` после `sub_8247FFC0` (как в `deterministic_replay.cpp:99-102, 163-169`). |
| **Автоповтор геймпада** | `sub_82580D88` (`src/gamepad_repeat.cpp`) | Без фикса зависит от времени | `pvz_gamepad_repeat_fix=true` (по умолчанию) уже привязан к логическому шагу `WidgetManager+0x38`. |
| **Профиль и анлоки (`user_data_root`)** | `src/pvz_app.h`, `src/io/save_storage.cpp` | Разные открытые растения/слоты семян на хосте и госте в Co-op/Versus | Хост передаёт три блока XUser. Клиент применяет их в памяти и блокирует локальную запись до восстановления своего профиля. |
| **Разрешение окна (`pvz_native_resolution`)** | `src/render_scale.cpp`, `src/pointer_mapping.h` | Разные физические окна у игроков | Не влияет: `MapUiPointer`/`MapBoardPointer` нормализуют координаты в логические `1280×720` до попадания в `MouseInputEvent`. |
| **Alt-Tab (`pvz_pause_on_focus_loss`)** | `src/game_settings.cpp:35`, `src/mouse_bridge.cpp:1028` | Потеря фокуса на одном ПК поставит `Board` на паузу только локально → мгновенный desync | В сетевой сессии запретить локальную автопаузу при потере фокуса (пауза возможна только как явное сетевое событие кнопки Start/Escape). |
| **Режим курсора (`pvz_cursor_mode`)** | `pc` vs `console` (`mouse_bridge.cpp:2076, 2153`) | Разное поведение `ApplyPointer` / `MouseInputStream` | Включать флаг `pc_mode` в `NetTickInput` (или согласовывать на рукопожатии). |
| **Плавающая точка Win ↔ Linux** | x86-64 SSE2 (`src/CMakeLists.txt`) | Возможные расхождения в `sin`/`cos`/`fmod` при агрессивной оптимизации | Собирать без `-ffast-math`; проверять кросс-платформенным хэш-тестом. |

---

## 4. Лёгкий 64-битный хэш состояния для детекции рассинхрона

На базе проверенной в `src/state_dump.cpp` проекции (без аллокаций и форматирования JSON) предлагается `uint64_t ComputeNetStateHash(uint8_t* base)` по алгоритму **FNV-1a 64-bit** (`basis = 14695981039346656037ull`, `prime = 1099511628211ull`):

1. **`LawnApp` (`0x82D0BC88`):** `game_mode` (`+0x9CC`), `game_scene` (`+0x9D0`).
2. **Глобальный RNG (`0x828924E8`):** `625` слов (`0x000..0x9C4`, массив состояния + `rng_index`).
3. **`Board` (`app+0x900`, если `vtable == 0x820B728C`):**
   - `paused` (`+0x1D9`), `sun` (`+0x55F4`), `sun_p2` (`+0x55F8`);
   - 4 пула объектов (`plants` `+0x114` stride `0x16C`, `zombies` `+0xF8` stride `0x184`, `projectiles` `+0x130` stride `0xB0`, `coins` `+0x14C` stride `0xC8`): для каждого живого слота (`id & 0xFFFF0000` и `!dead`) хэшируются `id`, `type`, `x`, `y`, `health` (если есть), `state` — те же поля, что в `PoolJson` (`src/state_dump.cpp:72-100`).
4. **Контроллеры P1/P2 (`Board+0x1B0`, `Board+0x1B4`):** `user_index` (`+0xA0`), `cursor_x` (`+0x58`), `cursor_y` (`+0x5C`), `state` (`+0x68`), `selected_packet` (`+0xBC`).

**Оценка стоимости:** ~700–1200 чтений 32-битных слов (< 5–10 мкс на тик). Можно вычислять и отправлять каждые `N` тиков (по умолчанию `N = 10`, т.е. 10 раз в секунду) или каждый тик в тестовом режиме (`--pvz_net_hash_interval=1`).

---

## 5. Архитектура `src/net/` и протокол для T37 / T38

### 5.1. Выбор модели синхронизации

| Критерий | Lockstep + Input Delay | Rollback (GGPO-стиль) | State Sync (репликация `Board`) |
|---|---|---|---|
| Объём трафика на тик (100 Hz) | **~40–100 байт** (входы P1/P2) | ~40–100 байт | Десятки КБ/с + дельта-кодирование всех пулов |
| Сложность интеграции в PvZ Xbox | **Низкая** (поверх T05b/T05c) | Высокая: требуется полный сериализатор/десериализатор всей guest-памяти и откат звука/частиц | Очень высокая: переписывание логики `Board`, `Plant`, `Zombie`, `Coin` |
| Отзывчивость в PvZ (100 Hz) | Delay 2–4 тика = **20–40 мс** (незаметно для TD) | 0 мс локально, но артефакты отката | Зависит от RTT |

**Выбор:** **Deterministic Lockstep с фиксированным (настраиваемым) Input Delay** (по умолчанию `--pvz_net_delay=3`, т.е. 30 мс при 100 Hz).

### 5.2. Структура модулей `src/net/`

Без сторонних и GPL-зависимостей — только системные сокеты ОС (`Winsock2` `<winsock2.h>/<ws2tcpip.h>` на Windows, POSIX `<sys/socket.h>/<netinet/in.h>/<arpa/inet.h>` на Linux):

- `src/net/udp_socket.{h,cpp}` — кроссплатформенный неблокирующий UDP-сокет (`Bind`, `SendTo`, `RecvFrom`, `Poll`).
- `src/net/net_protocol.{h,cpp}` — бинарная сериализация пакетов в network byte order (big-endian) с magic `'PVZN'` и версией протокола.
- `src/net/lockstep_session.{h,cpp}` — конечный автомат сессии (`Idle → Handshake → Playing → Desynced / Disconnected`), буфер входов `InputRingBuffer<T>` по тикам, повторная отправка последних `K = 6` тиков в каждом `TICK_INPUT` для маскировки потерь UDP, ожидание недостающего ввода перед шагом `sub_8247FFC0`.
- `src/net/state_hash.{h,cpp}` — быстрый `ComputeNetStateHash(base)` и сравнение `STATE_HASH` пакетов.
- `src/net/net_input_bridge.{h,cpp}` — интеграция с `src/input/xinput_seam.cpp` (подмена `GetState` для удалённого слота) и `src/mouse_bridge.cpp` (публикация/захват `MouseInputEvent` и подавление `pvz_pause_on_focus_loss`).

### 5.3. Протокол пакетов (UDP)

1. **`PKT_HELLO` (Client → Host):** `magic`, `proto_ver`, `xex_sha256[32]`, `client_nonce`, `unlock_flags`.
2. **`PKT_WELCOME` (Host → Client):** `proto_ver`, `xex_sha256[32]`, `session_seed` (`u32`), `clock_epoch` (`u32`), `input_delay` (`u8`), `hash_interval` (`u16`), `cursor_mode` (`u8`), `unlock_flags` (`u32`), `accepted` (`u8`, отказ при несовпадении `xex_sha256`/`proto_ver`).
3. **`PKT_TICK_INPUT` (P2P каждый тик):**
   - `player_slot` (`0` или `1`), `ack_tick` (`u32`), `base_tick` (`u32`), `count` (`u8`, до 6 последних тиков для избыточности);
   - каждый тик содержит `X_INPUT_GAMEPAD` (12 байт), флаги, число событий мыши и до 16 событий с координатами IEEE 754. Если окно не помещается в одну датаграмму, игра отправляет несколько пакетов.
4. **`PKT_STATE_HASH` (P2P раз в `hash_interval` тиков):** `tick` (`u32`), `state_hash` (`u64`). При несовпадении — лог `PvZ net desync at tick T: local=..., remote=...`, опциональная остановка (`--pvz_net_desync_action=abort`) и сохранение диагностического дампа.
5. **`PKT_PING` / `PKT_PONG` / `PKT_BYE`:** измерение RTT и штатное завершение сессии. В игре ожидание первого ввода ограничено 20 секундами, следующего недостающего тика — 5 секундами. Полученный `BYE` останавливает матч даже при заполненном буфере ввода.
6. **`PKT_HOST_UNLOCK_SNAPSHOT`** передаёт блоки XUser `63E83FFF`, `63E83FFE`, `63E83FFD`. Хост читает их из своего каталога данных. Клиент собирает части пакета и проверяет порядок, размеры и версию перед загрузкой. Для пустого профиля все три записи должны быть помечены как отсутствующие.
7. **`PKT_RETRY`** (тип 9, протокол v2) запрашивает ввод для конкретного тика (`0` и номер тика `u32`) или повторную отправку начального профиля (`1` и нулевой `u32`). При ожидании ввода каждый участник повторяет запрос через 20 мс. Клиент запрашивает неполный профиль через 150 мс после подключения, далее через 200 мс. Повторные части уже собранного профиля игнорируются. Для восстановления после длинных серий потерь обе стороны должны поддерживать этот пакет.

### 5.4. CLI-флаги MVP (T37) и этапы развития

- **CLI-флаги T37:**
  - `--pvz_net_host=<port>` — запустить хост (P1) и ждать подключения на UDP-порту;
  - `--pvz_net_join=<ip:port>` — подключиться клиентом (P2) к хосту;
  - `--pvz_net_delay=<ticks>` — буфер задержки ввода (по умолчанию `3`);
  - `--pvz_net_hash_interval=<ticks>` — частота сверки хэша (по умолчанию `10`, `0` = выкл);
  - `--pvz_net_desync_action=<log|abort>` — реакция на рассинхрон.
- **План этапов:**
  - **T37 (MVP Lockstep + Loopback-тест):** `src/net/*`, CLI-флаги, синхронизация RNG/Clock/UpdateF/Alt-Tab, поддержка P1+P2 геймпадов (и при согласовании с владельцем — P1 мышь + P2 геймпад или дуал-маус), автоматический loopback-тест двух процессов.
  - **T38**. Штатный диалог F9 и панель статуса используют [интерфейс лобби](../../src/net/net_lobby_ui.cpp). За соединение, LAN, STUN и приглашения отвечает [логика лобби](../../src/net/lobby.cpp). Ретранслятор UDP собирается как `pvz-udp-relay`. Проверки протокола находятся в [net_t38](../../tests/net_t38_test.cpp).

---

## 6. План автоматического loopback-теста (T37)

Для проверки детерминизма и сетевого протокола на одной машине (без второго ПК) в T37 запускаются два процесса `pvz-console-edition.exe` по `127.0.0.1` с раздельными `UserDataRoot` (скопированными из одного эталонного профиля, например `runtime-data/zen-shop-probe-user`):

1. **Процесс A (Host, P1):**
   ```powershell
   Start-Process build/pvz-console-edition.exe -ArgumentList @(
     "--user_data_root=runtime-data/net-loopback/host-user",
     "--pvz_net_host=27015", "--pvz_net_delay=3", "--pvz_net_hash_interval=1",
     "--pvz_net_desync_action=abort", "--pvz_test_unlock=true",
     "--pvz_replay_controller=true", "--pvz_input_replay=tests/replays/net_loopback_p1.csv",
     "--pvz_state_dump=runtime-data/net-loopback/host-state.jsonl", "--pvz_state_frames=3000"
   )
   ```
2. **Процесс B (Client, P2):**
   ```powershell
   Start-Process build/pvz-console-edition.exe -ArgumentList @(
     "--user_data_root=runtime-data/net-loopback/client-user",
     "--pvz_net_join=127.0.0.1:27015", "--pvz_net_delay=3", "--pvz_net_hash_interval=1",
     "--pvz_net_desync_action=abort", "--pvz_test_unlock=true",
     "--pvz_replay_controller=true", "--pvz_input_replay=tests/replays/net_loopback_p2.csv",
     "--pvz_state_dump=runtime-data/net-loopback/client-state.jsonl", "--pvz_state_frames=3000"
   )
   ```
3. **Критерии прохождения теста (для Co-op и Versus):**
   - Оба процесса завершаются с `exit_code == 0`, `desync_count == 0`, `fatal == 0`.
   - `python -I scripts/compare_state_dumps.py host-state.jsonl client-state.jsonl` возвращает **0 различающихся кадров и полей** на всём окне (3000 кадров) и идентичные `STATE_HASH` на каждом тике.

## Восстановление профиля и новое подключение через F9

Клиент использует прогресс хоста только во время сетевой игры. Запись настроек XUser, сохранение и удаление игровых полей на клиенте заблокированы до восстановления локальных данных. Ограничение действует и при выключенном `pvz_native_io`.

- При подключении через F9 клиент сохраняет текущие данные игрока из памяти, включая изменения после последней записи на диск. На каждой новой сессии он делает свежую копию. Лобби ждёт готовности профиля и полного пакета до пяти секунд после согласования соединения. До первого синхронного шага данные хоста загружаются в память.
- При запуске с `--pvz_net_join` игра сразу загружает профиль хоста. После отключения клиент читает свои файлы через штатные функции 8254AD88 и 8254B4A0 во временный объект. Переносится только диапазон полей игрока `[0x218, 0xA04)`. Указатели и состояние незавершённых запросов принадлежат исходному объекту.
- Если соединение прервано на поле, закройте сообщение и вернитесь в главное меню через паузу. После закрытия поля и завершения операций профиля локальные сохранения снова доступны. F9 позволяет начать новую сессию. Продолжение прерванного матча с прежнего тика не предусмотрено.
- При неполном или неподдерживаемом локальном профиле запись остаётся заблокированной. После восстановления файлов закройте предупреждение и нажмите F9 в главном меню для повторной попытки.

### Регрессионные проверки

[Сценарии двух процессов](../../scripts/run_net_loopback_test.ps1) используют отдельные копии профилей. Для повторной проверки из корня проекта в PowerShell 7 укажите каталог сборки.

```powershell
foreach ($case in 'profileguard','profileinvalid','profileretry','profilenew','profileboard','lobby','diffprofile') {
    ./scripts/run_net_loopback_test.ps1 -BuildDirectory out/audit-20261219 -Scenario $case
}
```

| Сценарий | Критерий |
| --- | --- |
| profileguard | Уровень 7 и баланс 12 345 восстановлены и записаны при закрытии настроек. Сохранённые поля не изменились. |
| profileinvalid | Обрезанный блок вызывает предупреждение. Файлы не изменяются. |
| profileretry | Нажатие F9 внутри предупреждения не открывает лобби. После закрытия предупреждения F9 загружает исправленный профиль с уровнем 13 и открывает лобби. |
| profilenew | Чистый профиль создаётся без баланса и прогресса хоста. |
| profileboard | Хост выходит на поле. Восстановление следует за выходом из паузы в меню, файлы клиента сохраняют содержимое и время записи. |
| lobby | Два подключения в тех же процессах. После первого возвращается локальный уровень 7, после второго 11. Проверяются синхронизация и файлы клиента. |
| diffprofile | Versus с пустым клиентским профилем. Сравниваются состояния двух процессов. |

При проверке 21 декабря 2026 года на Windows x64 все семь сценариев прошли на двух локальных процессах. В `diffprofile` совпали 3 600 кадров, включая 2 823 кадра с игровым полем. В `profileboard` сохранены содержимое и время записи всех 14 проверенных файлов клиента. Повторную загрузку после исправления файла дополнительно проверили с `pvz_native_io=false`. Для Steam и соединения между разными компьютерами требуется отдельная проверка.

### Устойчивость соединения и повторные матчи

- **F9 и STUN.** Укажите порт хоста и проверьте внешний адрес. В течение 25 секунд можно начать прямой матч на том же сокете. При закрытии лобби до старта, отмене или выборе другого транспорта резерв снимается. Результат STUN относится к проверенному порту и серверу. Он не гарантирует, что маршрутизатор пропустит входящие пакеты от второго игрока.
- **UDP-ретранслятор.** Запустите `pvz-udp-relay <порт> <токен>` и укажите одинаковые сервер и токен у обоих участников. Хост регистрируется через `REG`, клиент через `HELLO`. Пакет `BYE` освобождает пару. При отмене `UNR` освобождает место отправителя. После аварийного закрытия без уведомления место можно занять через 30 секунд бездействия.
- **Steam.** Создание и вход в лобби отслеживаются по идентификатору запроса. Для них действует таймаут 30 секунд. После успешного создания хост может ждать игрока дольше. Для Steam требуется библиотека с функциями Manual Dispatch. Отсутствие библиотеки не мешает использовать UDP.

В PowerShell 7 можно повторить проверку с двумя локальными процессами и отдельными профилями.

```powershell
$build = 'out/audit-20261219'
./scripts/run_net_loopback_test.ps1 -BuildDirectory $build -Scenario impaired
./scripts/run_net_loopback_test.ps1 -BuildDirectory $build -Scenario impaired -Delay 16
./scripts/run_net_loopback_test.ps1 -BuildDirectory $build -Scenario relay
```

[Прокси для проверки потерь](../../tests/net_loopback_impair.py) работает только на `127.0.0.1`. Он отбрасывает первый `WELCOME`, обе копии первой части профиля и дважды теряет по десять пакетов ввода в каждом направлении. Задержка доставки меняется от 2 до 65 мс. Сценарий проверяет фактические потери, запросы повторной отправки с обеих сторон, состояние игры и отсутствие сохранений хоста на диске клиента.

В CTest проверка `net_relay` подключает две пары с разными портами к одному процессу ретранслятора. В `net_t38` локальный STUN-сервер проверяет передачу открытого сокета хосту. В `net_steam` подключение, обрыв и повторный матч проверяются через имитацию API. Реальный клиент Steam при доступной библиотеке проверяется только на инициализацию и завершение.

На Windows x64 21 декабря 2026 года в обоих прогонах `impaired` (3 и 16 тиков задержки ввода) и в `relay` совпали все 3 600 кадров, включая 2 823 кадра игрового поля. После последнего записанного кадра диагностика продолжает обслуживать соединение ещё как минимум одно окно задержки, чтобы второй процесс закончил запись до `BYE`. В контрольном прогоне `desync` оба участника обнаружили намеренно внесённое расхождение, диагностический дамп сохранился. В этой сборке отсутствовала `steam_api64.dll`. Матч через Steam SDR и доступность хоста за реальным NAT остаются для проверки на двух машинах.
