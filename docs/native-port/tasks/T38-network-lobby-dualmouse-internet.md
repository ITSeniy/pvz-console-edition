# T38 — Сетевая игра: ImGui-лобби, LAN discovery, дуал-маус, синхронизация анлоков и NAT (STUN / hole-punching / relay)

Сначала прочитать [agent-guide.md](../agent-guide.md), [network-multiplayer.md](../network-multiplayer.md) и [T37.md](../reports/T37.md).

## Цель

Довести сетевой мультиплеер PvZ Console Edition (`src/net/`) от CLI MVP (T37) до полноценного пользовательского режима для игры по локальной сети и интернету:
1. **ImGui-лобби в меню порта + LAN UDP Discovery** — создание/поиск/подключение к комнате из UI без перезапуска процесса и CLI-флагов.
2. **Независимый дуал-маус (`mouse_players[2]`)** — оба ПК-игрока (P1 на хосте и P2 на клиенте) могут одновременно играть на своих мышках и клавиатурах в Co-op и Versus.
3. **Синхронизация анлоков и слотов хоста** — два игрока с разными локальными сохранениями играют без `--pvz_test_unlock=true` и без десинхронизации (без перезаписи локального сейва клиента на диске).
4. **Игра через интернет (NAT traversal)** — встроенный STUN (RFC 5389) + UDP hole-punching + опциональный лёгкий UDP-ретранслятор (`tools/pvz_udp_relay.cpp`) для симметричного NAT, без сторонних и GPL-зависимостей.

## Входы

- `src/net/*` (`udp_socket`, `net_protocol`, `state_hash`, `lockstep_session`, `net_input_bridge`), `tests/net_lockstep_test.cpp`, `scripts/run_net_loopback_test.ps1`.
- `src/mouse_bridge.{h,cpp}`, `src/mouse_input.h`, `src/input/input_backend.{h,cpp}`, `src/input/xinput_seam.cpp`.
- `src/pc_menus.{h,cpp}`, `src/pc_menu_dialog.h`, `src/pvz_app.h`, `src/game_settings.h`.
- `src/xbox/PlayerInfo.h` / `src/io/save_storage.cpp` / `src/pvz_app.h` (логика `--pvz_test_unlock` и поля открытых растений/слотов/режимов в `Sexy::Xbox360PlayerInfo`).

## Требования к реализации

### 1. ImGui-лобби и LAN UDP Discovery (`src/net/lan_discovery.{h,cpp}`, `src/net/net_lobby_ui.{h,cpp}`)
- **LAN Discovery (UDP broadcast):**
  - Хост в режиме ожидания периодически (раз в 500–1000 мс) рассылает компактный beacon-пакет (`magic 'PVZL'`, версия протокола, имя комнаты, порт, флаг `has_client`) на широковещательный порт (по умолчанию `27016`, настраивается `--pvz_net_discovery_port`).
  - Клиент при открытии окна лобби слушает beacon-пакеты и обновляет список доступных LAN-комнат (с автоочисткой устаревших через 3–4 с).
- **ImGui-окно «Сетевая игра / Network»:**
  - Доступно из существующего ImGui-меню порта (`src/pc_menus.cpp`, горячая клавиша/пункт меню).
  - Вкладка/секция **Host:** имя комнаты, UDP-порт (default `27015`), настройка `Input Delay` (`1..12` тиков, default `3`), кнопка **Start Hosting / Stop**, отображение локального IP, внешнего IP:port (после STUN) и кода комнаты (если используется relay), статус подключения клиента.
  - Вкладка/секция **Join:** список найденных LAN-комнат с кнопкой **Join**, ручной ввод `ip:port` (или relay-адреса + кода комнаты), кнопка **Connect / Disconnect**.
  - **Живой HUD/статус во время сессии:** роль (Host/Client), RTT (мс), текущий `delay`, счётчик `desyncs`, кнопка **Disconnect** (чистый `PKT_BYE` + возврат в офлайн без перезапуска).
  - **Асинхронное рукопожатие:** запуск хоста/клиента из UI не должен «вешать» окно игры в `OnPreLaunchModule()`; CLI-флаги T37 (`--pvz_net_host`, `--pvz_net_join`, `--pvz_net_delay`, `--pvz_net_hash_interval`, `--pvz_net_desync_action`) сохраняют полную совместимость для автотестов.

### 2. Независимый дуал-маус (`PlayerMouseState mouse_players[2]`)
- В `src/mouse_bridge.cpp` вынести одиночное состояние мыши (`pointer`, `mouse_events`, `mouse_buttons`, `selection`, `item_drag`, `console_pointer`, `beghouled_mouse`, `console_shovel` — согласно разделу 2.3 [network-multiplayer.md](../network-multiplayer.md)) в массив `PlayerMouseState mouse_players[2]` (индекс `0` = P1, `1` = P2).
- В `DispatchWidgets` в сетевом режиме дренировать оба потока (`mouse_players[0]` и `mouse_players[1]`), подставляя `active_mouse_user` (`0` или `1`) для `MouseUserIndex()` и `RouteMouseGuestCall`; в `ApplyPointer` (`sub_8218B8A0`) читать `mouse_players[user].pointer` по `controls+0xA0`.
- В `net_protocol.{h,cpp}` и `net_input_bridge.{h,cpp}` разрешить передачу `NetMouseEvent` для **обоих** слотов (`player_slot == 0` и `player_slot == 1`):
  - на хосте локальная мышь/клавиатура пишется в `slot 0` и отправляется клиенту;
  - на клиенте локальная мышь/клавиатура пишется в `slot 1` и отправляется хосту;
  - оба ПК применяют оба потока синхронно на тике `T`.
- В офлайн-режиме используется прежний один активный слот (`MouseUserIndex()`), поведение и все 276/276 T12 не меняются.

### 3. Синхронизация анлоков и слотов хоста в памяти клиента
- Определить структуру `HostUnlockSnapshot` (прогресс приключения, число слотов семян, купленные растения/апгрейды из магазина, открытые уровни Co-op/Versus — по реальным полям `Sexy::Xbox360PlayerInfo`, аналогично механике `--pvz_test_unlock`).
- В `PKT_WELCOME` (с повышением `proto_ver` до `2`) хост передаёт `HostUnlockSnapshot`.
- При получении `PKT_WELCOME` клиент:
  1. сохраняет в памяти резервную копию собственных полей `Xbox360PlayerInfo`;
  2. временно применяет `HostUnlockSnapshot` в guest-памяти (запрещая запись временного сетевого состояния в локальный `game_0.dat` клиента на диске!);
  3. при завершении/разрыве сетевой сессии (`Shutdown` / `Disconnect`) полностью восстанавливает собственный локальный профиль клиента.

### 4. Интернет: STUN (RFC 5389) + UDP Hole-Punching + опциональный UDP Relay
- **`src/net/nat_traversal.{h,cpp}` (чистый C++23 поверх `UdpSocket`, без сторонних/GPL-библиотек):**
  - **STUN-клиент (RFC 5389):** формирование `Binding Request` (20 байт с magic cookie `0x2112A442` и 96-битным `transaction_id`), разбор `XOR-MAPPED-ADDRESS` (и fallback `MAPPED-ADDRESS`) для получения внешнего `public_ip:public_port` на том же сокете `UdpSocket` (настраиваемый `--pvz_net_stun_server`, по умолчанию `stun.l.google.com:19302` или отключаемый `""` для офлайна/тестов).
  - **UDP Hole-Punching:** обмен пакетами `PKT_PUNCH` с заданным интервалом до получения ответа от пира по внешнему адресу, затем переход к штатному `PKT_HELLO`/`PKT_WELCOME`.
  - **Поддержка UDP Relay (`--pvz_net_relay=<ip:port>`, `--pvz_net_room=<code>`):** компактный заголовок регистрации комнаты `PKT_RELAY_JOIN` (`magic 'PVZR'`, 6-символьный код комнаты, `role`) и прозрачная пересылка `PVZN`-пакетов через ретранслятор, если прямое соединение недоступно.
- **`tools/pvz_udp_relay.cpp`:** крошечный автономный кроссплатформенный (Windows + Linux) UDP-ретранслятор комнат (без внешних зависимостей, ~150–250 строк), собираемый отдельной целью `pvz-udp-relay` в CMake.

### 5. Ограничения
- Не редактировать `generated/`, `assets/`, `.cache/`, `rexglue-sdk/`, `tools/linux-sysroot/`.
- Не менять дефолты нативных флагов (`pvz_native_render`, `pvz_native_audio`, `pvz_native_io`, `pvz_native_input` остаются `true`).
- Никаких GPL/LGPL зависимостей; `<winsock2.h>` / `<ws2tcpip.h>` остаются изолированными под `#ifdef _WIN32`.

## Критерии приёмки

1. `.\build.bat` и `.\build-linux.bat` собирают `pvz-console-edition` и `pvz-udp-relay` без ошибок.
2. `cmd /c "build.bat test < NUL"` проходит полностью (**47/47+**), включая unit-тесты для:
   - сериализации `proto_ver=2` (дуал-маус + `HostUnlockSnapshot`),
   - LAN discovery beacon encode/decode + loopback discovery,
   - STUN RFC 5389 `Binding Request` + парсинг `XOR-MAPPED-ADDRESS` / `MAPPED-ADDRESS`,
   - UDP relay (`pvz_udp_relay` / relay-маршрутизации на `127.0.0.1` между двумя сокетами по коду комнаты),
   - восстановления локального профиля клиента после `Disconnect`.
3. Живой loopback-тест (`scripts/run_net_loopback_test.ps1`) проходит для:
   - **Co-op** и **Versus** (T37 сценарии — `0` расхождений),
   - **Dual-mouse** сценария (P1 на хосте + P2 на клиенте управляют мышью одновременно — `0` расхождений),
   - **Different-profile** сценария (хост с открытыми растениями/слотами, клиент с чистым пустым профилем без `--pvz_test_unlock` — `0` расхождений, а локальный сейв клиента на диске не перезаписан!),
   - **Relay** сценария (соединение Host ↔ `pvz-udp-relay` ↔ Client на `127.0.0.1` — `0` расхождений),
   - **Desync control** (десинхрон пойман, дамп сохранён).
4. Штатные офлайн-регрессии T12 (`shop`, `services`, `multiplayer`, `feedback`) проходят **276/276**.
5. Отчёт `docs/native-port/reports/T38.md` содержит команды воспроизведения, результаты всех тестов и инструкцию, как два игрока могут подключиться по LAN и через интернет (STUN / relay).

## Что сдать

- `src/net/lan_discovery.{h,cpp}`, `src/net/net_lobby_ui.{h,cpp}`, `src/net/nat_traversal.{h,cpp}` + обновления `src/net/*`, `src/mouse_bridge.{h,cpp}`, `src/pc_menus.cpp`, `src/pvz_app.h`, `CMakeLists.txt`.
- `tools/pvz_udp_relay.cpp`
- Обновлённые `tests/net_lockstep_test.cpp` (или отдельный тест `tests/net_t38_test.cpp`) и `scripts/run_net_loopback_test.ps1` + новые реплеи.
- Отчёт [T38.md](../reports/T38.md).
