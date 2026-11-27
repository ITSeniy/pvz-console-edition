# T39 — Сетевой транспорт Steam (`ISteamNetworkingSockets` SDR + Steam Lobby) через динамический C-ABI загрузчик

Сначала прочитать [agent-guide.md](../agent-guide.md), [network-multiplayer.md](../network-multiplayer.md), [T37.md](../reports/T37.md) и [T38.md](../reports/T38.md).

## Цель

Добавить способ соединения игроков через **Steam Networking (Steam Datagram Relay / SDR)** и **Steam Lobby / Invite Friends** поверх существующего `LockstepSession`, сохранив 100% независимость сборки от проприетарного Steamworks SDK:
1. Выделить тонкий интерфейс датаграммного транспорта `INetTransport` (`src/net/net_transport.h`) и перевести `LockstepSession` на него (`UdpNetTransport` для direct UDP + `pvz-udp-relay` без изменения поведения).
2. Реализовать динамический рантайм-загрузчик плоского C-ABI Steamworks (`src/net/steam_loader.{h,cpp}`) через `LoadLibraryW` (Windows `steam_api64.dll`) / `dlopen` (Linux `libsteam_api.so`) **без** заголовков SDK в репозитории, **без** вендоринга проприетарных бинарников и **без** зашитого AppID `480` в коде (используется `steam_appid.txt` рядом с бинарником или явный CLI-флаг пользователя).
3. Реализовать `SteamNetTransport` (`src/net/steam_transport.{h,cpp}`) поверх `ISteamNetworkingSockets` (P2P SDR с `k_nSteamNetworkingSend_UnreliableNoNagle`) и `ISteamMatchmaking` (создание/вход в лобби, приглашение друга через оверлей Steam, обработка `+connect_lobby <id>`).
4. Добавить вкладку **Steam** в ImGui-лобби (`F9`, `src/net/net_lobby_ui.{h,cpp}`).

## Входы

- `src/net/*` (`udp_socket`, `net_protocol`, `lockstep_session`, `net_input_bridge`, `net_lobby_ui`, `lan_discovery`, `nat_traversal`).
- `tests/net_lockstep_test.cpp`, `tests/net_t38_test.cpp`, `scripts/run_net_loopback_test.ps1`.
- `CMakeLists.txt`, `src/pvz_app.h`.

## Требования к реализации

### 1. Абстракция транспорта `INetTransport` (`src/net/net_transport.h`)
- Минимальный интерфейс датаграммного транспорта:
  - `bool IsOpen() const`
  - `void Close()`
  - `bool Send(std::span<const uint8_t> data, std::string* error = nullptr)`
  - `int Recv(std::span<uint8_t> buffer, std::string* error = nullptr)` (возвращает `>0` байт, `0` если пусто, `<0` ошибка)
  - `bool PollReadable(int timeout_ms) const`
  - `std::string TransportLabel() const` (например `"direct"`, `"relay"`, `"steam-sdr"`)
- Реализация `UdpNetTransport` (в `src/net/udp_socket.{h,cpp}` или `src/net/net_transport.cpp`) инкапсулирует текущий `UdpSocket` (direct + `WrapRelayFrame`/`UnwrapRelayFrame`).
- `LockstepSession` принимает опциональный `std::unique_ptr<INetTransport>` (при вызове существующего `Start(cfg)` без транспорта создаёт `UdpNetTransport` как раньше — 100% обратная совместимость с T37/T38!).

### 2. Динамический C-ABI загрузчик `src/net/steam_loader.{h,cpp}`
- **Никаких** `#include <steam/steam_api.h>`, никаких `.dll`/`.so`/`.lib` Steamworks в репозитории, никакого хардкода `AppID 480` в коде!
- Поиск библиотеки рядом с исполняемым файлом (и в текущей рабочей директории): `steam_api64.dll` на Windows (`#ifdef _WIN32`, `LoadLibraryW`), `libsteam_api.so` на Linux (`dlopen(..., RTLD_NOW)` + `-ldl` при необходимости).
- Опциональный CLI-флаг `--pvz_steam_appid` (`uint32`, default `0`): если передан `> 0`, выставляет переменную окружения `SteamAppId` до `SteamAPI_Init`; при `0` используется файл `steam_appid.txt` рядом с `.exe` (стандартное поведение Steamworks).
- Резолвинг плоских C-ABI символов `steam_api64.dll` / `libsteam_api.so`:
  - `SteamAPI_Init` (и/или `SteamAPI_InitFlat` для новых версий SDK 1.59+), `SteamAPI_Shutdown`, `SteamAPI_RunCallbacks`;
  - `SteamAPI_ISteamUser_GetSteamID`, `SteamAPI_ISteamFriends_GetPersonaName`, `SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog`;
  - `SteamAPI_ISteamMatchmaking_CreateLobby`, `JoinLobby`, `LeaveLobby`, `GetLobbyOwner`, `SetLobbyData`, `GetLobbyData`;
  - `SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess`;
  - `SteamAPI_ISteamNetworkingSockets_CreateListenSocketP2P`, `ConnectP2P`, `AcceptConnection`, `CloseConnection`, `SendMessageToConnection`, `ReceiveMessagesOnConnection`, `CloseListenSocket`, и обработка колбэков состояния соединения (`SteamNetConnectionStatusChangedCallback_t`) и лобби (`LobbyCreated_t`, `LobbyEnter_t`, `GameLobbyJoinRequested_t`).
- **Корректная деградация:** если DLL/SO не найдена или Steam не запущен, `SteamLoader::Init()` возвращает `false` с понятным сообщением `LastError()` и никак не мешает офлайну и UDP/LAN/Relay.
- **Тестируемость без Steam-клиента:** выделить чистый виртуальный интерфейс `ISteamApi` (реальная реализация — `DynamicSteamApi` через `LoadLibrary`/`dlopen`, тестовая — `MockSteamApi` в `tests/net_steam_test.cpp`).

### 3. Транспорт `SteamNetTransport` (`src/net/steam_transport.{h,cpp}`)
- Реализует `INetTransport` поверх `ISteamApi`:
  - **Host:** инициализирует SDR (`InitRelayNetworkAccess`), создаёт P2P listen socket (`CreateListenSocketP2P(0, ...)`), создаёт Steam Lobby (`FriendsOnly`, `max_members = 2`), принимает входящее P2P-соединение от клиента (`AcceptConnection`), сохраняет `HSteamNetConnection`.
  - **Client:** подключается к лобби (`JoinLobby`) или напрямую по `host_steam_id`, получает `GetLobbyOwner(lobby_id)`, открывает `ConnectP2P(host_steam_id, 0, ...)`.
  - **Обмен данными:** `Send` вызывает `SendMessageToConnection(..., k_nSteamNetworkingSend_UnreliableNoNagle)`, `Recv` читает через `ReceiveMessagesOnConnection`, освобождает `SteamNetworkingMessage_t::Release`, `PollReadable` вызывает `RunCallbacks()` и проверяет очередь сообщений.
  - **Чистое закрытие:** `Close()` закрывает `HSteamNetConnection`, listen socket и вызывает `LeaveLobby`.
- Поддержка CLI-флагов:
  - `--pvz_net_steam_host` (`bool`, default `false`) — создать Steam-лобби при старте;
  - `--pvz_net_steam_join` (`string`, default `""`) — подключиться по `Lobby ID` или `SteamID64` (также распознавать стандартный аргумент Steam `+connect_lobby <lobby_id>`).

### 4. Вкладка Steam в ImGui-лобби (`F9`, `src/net/net_lobby_ui.{h,cpp}`)
- Добавить вкладку **Steam** в `NetLobbyDialog` (рядом с **Host** и **Join**):
  - Если Steam недоступен: показать причину (`steam_api64.dll not found` / `Steam not running`) и краткую подсказку (положить `steam_api64.dll` и `steam_appid.txt` рядом с бинарником и запустить Steam) + кнопку **Retry Steam Init**.
  - Если Steam доступен: показать имя пользователя (`PersonaName`) и `SteamID64`;
    - **Host via Steam:** слайдер `Input delay (1..12)`, кнопка **Create Steam Lobby** (неблокирующая!), отображение копируемого **Lobby ID** + кнопка **Copy Lobby ID** + кнопка **Invite Friend (Overlay)** + статус `"Waiting for friend..."` и **Cancel**.
    - **Join via Steam:** поле **Lobby ID / Host SteamID** + кнопка **Join Steam Lobby** (неблокирующая!).
  - В активном HUD сессии показывать `[Steam SDR]` (по `TransportLabel()`).

### 5. Ограничения
- Не редактировать `generated/`, `assets/`, `.cache/`, `rexglue-sdk/`, `tools/linux-sysroot/`.
- Не добавлять проприетарные файлы Valve (`steam_api64.dll`, `libsteam_api.so`, заголовки Steamworks SDK) в репозиторий и не хардкодить `AppID 480` в исходном коде.
- Не менять дефолты нативных флагов (`pvz_native_render`, `pvz_native_audio`, `pvz_native_io`, `pvz_native_input` остаются `true`).
- `<Windows.h>` (`LoadLibraryW`/`GetProcAddress`) изолировать строго под `#ifdef _WIN32` в `src/net/steam_loader.cpp`.

## Критерии приёмки

1. `.\build.bat` и `.\build-linux.bat` собирают `pvz-console-edition` и `pvz-udp-relay` **без** установленного Steamworks SDK (полная независимость сборки).
2. `cmd /c "build.bat test < NUL"` проходит полностью (**48/48+**), включая новый тест `net_steam` (`tests/net_steam_test.cpp`):
   - корректная деградация при отсутствии `steam_api64.dll` (возвращает `false` с понятной ошибкой, не падает);
   - создание/вход в лобби и обмен датаграммами `SteamNetTransport` через `MockSteamApi`;
   - полный прогон `LockstepSession` (handshake + `HostUnlockSnapshot` + 100 тиков дуал-мауса + сверка `STATE_HASH` + детекция desync + `Shutdown`) поверх `SteamNetTransport` (`MockSteamApi`)!
3. Живой двухпроцессный loopback-тест `scripts/run_net_loopback_test.ps1 -Scenario all` проходит **все 6 сценариев** (**Co-op**, **Versus**, **Dual-mouse**, **Different-profile**, **Relay**, **Desync control** — `0` расхождений), доказывая отсутствие регрессий после рефакторинга `INetTransport`.
4. Отчёт `docs/native-port/reports/T39.md` содержит результаты сборок/тестов, список резолвимых C-ABI символов Steamworks (с проверенной совместимостью версий SDK) и пошаговую инструкцию для двух друзей, как запустить матч через Steam (`steam_api64.dll` + `steam_appid.txt` + `F9`).

## Что сдать

- `src/net/net_transport.{h,cpp}`, `src/net/steam_loader.{h,cpp}`, `src/net/steam_transport.{h,cpp}` + обновления `src/net/lockstep_session.{h,cpp}`, `src/net/net_input_bridge.{h,cpp}`, `src/net/net_lobby_ui.{h,cpp}`, `CMakeLists.txt`.
- `tests/net_steam_test.cpp`.
- Отчёт [T39.md](../reports/T39.md).
