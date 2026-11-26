# Шов ввода Xbox (XInput / XAM / мышь / клавиатура): T34

Исходный образ: `.cache/pvz-image.bin` (SHA-256
`27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea`).
Адреса, импорты и классы сверены по `.cache/pvz-image.bin`, `generated/default/*.cpp`,
`docs/native-port/data/xbox-function-classes.csv`, `src/xbox_names.h` (T24),
`docs/native-port/data/hook-inventory.csv` (T03), `docs/input-inventory/handlers.md`,
а также по исходникам порта `src/input_backend.cpp`, `src/bridge_mnk_driver.h`,
`src/local_players.h`, `src/key_bindings.cpp`, `src/mouse_bridge.cpp`,
`src/service_mouse.cpp`, `src/challenge_mouse.cpp`, `src/gamepad_repeat.cpp`,
`src/native/b002_gamepad.cpp`, `src/native/b013_widget_manager.cpp` и `src/game/GamepadControls.cpp`.
Поведение игры и `src/*` в рамках T34 не меняются.

## 1. Инвентаризация шва ввода Xbox

### 1.1. Нижний уровень: XDK / XAM импорты и обёртки

**Проверено по `generated/default/pvz_init.cpp` и `.cache/pvz-image.bin`:** в таблице
импортов `default.xex` присутствуют ровно **3** XAM-импорта геймпада и **1** импорт
экранной клавиатуры:

| Адрес | Символ | Назначение и вызывающие в Xbox |
|---|---|---|
| `0x82759CAC` | `__imp__XamInputGetCapabilities` | Проверка возможностей устройства (вибромоторы) из `XInputSetState` (`0x822CB598`). |
| `0x82759CBC` | `__imp__XamInputGetState` | Чтение состояния геймпада (флаг `r4=1`) из `XInputGetState` (`0x822CB588`). |
| `0x82759CCC` | `__imp__XamInputSetState` | Установка виброотдачи из `XInputSetState` (`0x822CB598`). |
| `0x82759BCC` | `__imp__XamShowKeyboardUI` | Экранная клавиатура Xbox из `XShowKeyboardUI` (`0x822CA118`). |
| `0x822CB588` | `XInputGetState` (`xbox-platform`) | Обёртка: выставляет `r4=1` и делает tail-call в `__imp__XamInputGetState`. Вызывается из `LawnApp` (`0x821B0140` ×2), `NewOptionsDialog` (`0x821C9FC8`), `SeedChooserScreen::Draw` (`0x82208B18`) и `Sexy::Gamepad::Update` (`0x82580D88`). |
| `0x822CB598` | `XInputSetState` (`xbox-platform`) | Обёртка: проверяет caps через `0x82759CAC` и вызывает `0x82759CCC`. Вызывается из `Sexy::Gamepad::SetVibration` (`0x825809E8`) и `Sexy::Gamepad::Update` (`0x82580D88`). |
| `0x822CA118` | `XShowKeyboardUI` (`xbox-platform`) | Обёртка в `__imp__XamShowKeyboardUI`. Единственный вызывающий в `game` — `Board` (`0x8214D1B8`, проверка кодовой последовательности / ввод текста). |

**Важные отрицательные и смежные факты (проверено по `pvz_init.cpp`):**
- `XamInputGetKeystroke` **отсутствует** в `default.xex` — игра не использует событийную очередь клавиатурных/XInput keystroke-сообщений XAM, а опрашивает состояние раз за тик через `XInputGetState` (`0x822CB588`) в `Sexy::Gamepad::Update` (`0x82580D88`).
- `XamUserGetDeviceContext` (`0x8275A5DC`, вызывается через `0x82470058`) в данном образе используется только в `fmod_output_xenon.cpp` (`0x8242A924`, аудиовывод FMOD, отнесено к T28), а не в игровом вводе.
- Профили и локальные игроки P1/P2: `XamUserGetSigninState` (`0x82759B4C` / `0x822C9E48`) и `XamUserGetSigninInfo` (`0x8275A60C` / `0x82616510`) относятся к контуру профилей (T29), но связывают индексы игроков `0..3` с `LawnApp+0x9FC` (P1 `Xbox360PlayerInfo*`) и `LawnApp+0xAB4` (P2 user index, `-1` если второй игрок не подключён). Функция `0x821B0140` опрашивает оба слота через `XInputGetState` и при отключении контроллера выставляет флаг паузы `LawnApp+0xB06`.

### 1.2. Верхний уровень диспетчеризации (`Sexy` и `game`)

1. **`Sexy::Gamepad` (`0x825808E8..0x82581898`)**:
   - `Sexy::Gamepad::Update` (`0x82580D88`, хук в `src/gamepad_repeat.cpp:123`) опрашивает `XInputGetState`, формирует фронты кнопок и автоповтор, обновляет виброотдачу через `XInputSetState`.
   - Простые геттеры/сеттеры (`0x825808E8..0x82580CF0`) уже переведены в `src/native/b002_gamepad.cpp`; три из них (`0x82580A78`, `0x82580C58`, `0x82580C80`) дополнительно перехвачены в `src/mouse_bridge.cpp` для `Escape → Start` и прицеливания мышью в Heavy Weapon.
2. **`Sexy::WidgetManager` (`0x824A5*..0x824A6*`)**:
   - Маршрутизация фокуса и событий: `SetGamepadFocus` (`0x824A5F48`), `MouseMove` (`0x824A6140`), `MouseDrag` (`0x824A6198`), `GamepadButtonDown` (`0x824A6890`), `GamepadButtonUp` (`0x824A68C0`). Базовые методы контейнера/диспетчера частично перенесены в `src/native/b013_widget_manager.cpp`.
3. **Игровые контроллеры и экраны (`game`)**:
   - `BaseGamepadControls::Update` (`0x82189B40`), `GamepadControls::Update` (`0x8218B8A0`), `GamepadControls::OnButtonDown` (`0x8218A140`), `GamepadControls::Draw` (`src/game/GamepadControls.cpp`, T25), `ZenGardenControls::Update` (`0x82192080`), `TreeOfWisdomControls::Update` (`0x82191DA8`).
   - Экраны меню и кооп/Versus P1+P2: `MainMenu`, `ChallengeScreen` (`0x82169058`), `AwardScreen` (`0x8212BFE0`), `SeedChooserScreen` (`0x82208B18`), `StoreScreen` (`0x82217888`), `AlmanacDialog` (`0x82122DD0`), `HouseChooserDialog` (`0x8219ACD0`), `NewOptionsDialog` (`0x821C9FC8`).
   - Полная матрица 58 классов `Widget` и 4 классов `Controls` зафиксирована в [handlers.md](../input-inventory/handlers.md).

## 2. Доказательство статической полноты

Анализатор [analyze_input_seam.py](../../scripts/analyze_input_seam.py) сканирует все
функции областей `game` и `sexy` в `.cache/pvz-image.bin` по классификации T11
([xbox-function-classes.csv](data/xbox-function-classes.csv)), декодирует все прямые
переходы (`b`/`bl`/условные ветвления) в целевое множество `XDK_INPUT_TARGETS`
(`0x822CA118`, `0x822CB588`, `0x822CB598`, `0x82759BCC`, `0x82759CAC`, `0x82759CBC`,
`0x82759CCC`) и сверяет результат с [input-seam.csv](data/input-seam.csv):

- Команда: `python -I scripts/analyze_input_seam.py --check`
- Строк в `input-seam.csv`: **26** (`7` `xdk`, `19` `seam`)
- Прямых рёбер из `game` и `sexy`: **8** (`XInputGetState`: 5, `XInputSetState`: 2, `XShowKeyboardUI`: 1)
- **`uncovered_count == 0`**, `csv_errors == []`.

Ограничение статического доказательства: косвенные вызовы через vtable (`WidgetManager`,
`Widget`, `GamepadControls`) покрываются не таблицей ветвлений, а включением
соответствующих узлов диспетчеризации в `input-seam.csv` и инвентарём T11/handlers.

## 3. Аудит существующих хуков ввода порта

Всего в четырёх модулях ввода порта найдено **71** `REX_HOOK_RAW`:
- `src/mouse_bridge.cpp`: **51** хук (`38` `input`, `12` `render`, `1` `audio`);
- `src/service_mouse.cpp`: **14** хуков (`10` `input`, `4` `render`);
- `src/challenge_mouse.cpp`: **5** хуков (`2` `input`, `3` `render`);
- `src/gamepad_repeat.cpp`: **1** хук (`sub_82580D88`, `input`, добавлен в T07b после T03).

По назначению и хрупкости хуки делятся на три группы:

| Группа | Кол-во | Примеры адресов и файлов | Оценка и рекомендация |
|---|---:|---|---|
| **A. Чистый перевод и диспетчеризация ввода** (PC мышь/клавиатура → события `WidgetManager` / `Gamepad`) | 11 | `0x824AE518`, `0x824A5F48`, `0x824A85F0`, `0x824A6140`, `0x824A6198`, `0x824A6890`, `0x824A68C0`, `0x82580A78`, `0x82580C58`, `0x82580C80`, `0x82492A48` (`mouse_bridge.cpp`) | Безопасно оставить в тонком `src/input/` (или постепенно довести `WidgetManager` до `b013_widget_manager.cpp`). |
| **B. Рендер-адаптации курсора, подсветки, клиппинга и подсказок** (не логика ввода) | 20 | `0x82146A60` (`Board::Draw`), `0x82188310`, `0x82196600`, 9 хуков `Sexy::Graphics` (`0x8249B408..0x8249DA90`) в `mouse_bridge.cpp`; `0x82123220`, `0x82123CD8`, `0x821249A8`, `0x821923C0` в `service_mouse.cpp`; `0x8249C6A8`, `0x821684F0`, `0x82167958` в `challenge_mouse.cpp`; `0x821ABDE8` (подавление звука наведения, `audio`) | Остаются в рендер/UI-контуре (часть соприкасается с T33); в `src/input/` не переносятся. |
| **C. Подправка внутренней логики Xbox-функций** (инжекция координат курсора, сбор солнца, перетаскивание, выбор семян, повтор кнопок, экраны сервисов/мини-игр) | 40 | `0x82580D88` (`gamepad_repeat.cpp` — копия PPC-тела); `0x8218B8A0` (`GamepadControls::Update`), `0x8218A140` (`OnButtonDown`), `0x8218D0F8`, `0x8216EF50`/`0x8216ED60`/`0x8216F3D0` (`Coin`), `0x821516D8`/`0x82165B58` (`Challenge`), `0x82208B18`/`0x8220AFA8`/`0x82206A18`/`0x8220B7B0` (`SeedChooserScreen`/`ImitaterDialog`), `0x82143880`/`0x82146678` (`Board`), `0x8212A658`/`0x8212BFE0` (`AwardScreen`) в `mouse_bridge.cpp`; `0x82189B40`, `0x82192080`, `0x82191DA8`, `0x82139808`, `0x82217888`, `0x8219ACD0`, `0x82122DD0` в `service_mouse.cpp`; `0x82169058`, `0x82166FB0` в `challenge_mouse.cpp` | **Кандидаты для T25 (`src/game/*.cpp`)** только если конкретный метод будет модифицироваться (как уже сделано для `GamepadControls::Draw`). Массово переписывать без нужды не требуется. |

## 4. Архитектура переносимого слоя `src/input/` и план доказуемости

### 4.1. Текущие зависимости от Windows / XDK и их замена

Сейчас в `src/input_backend.cpp:11-13` подключён `#include <rex/input/xinput/xinput_input_driver.h>` под `#ifdef _WIN32`, а остальной стек уже опирается на переносимые интерфейсы SDK:
- `rex::input::sdl::SDLInputDriver` (SDL3 gamepad/events, кроссплатформенный Windows + Linux);
- `pvz::BridgeMnkDriver` (`src/bridge_mnk_driver.h`, поверх `rex::input::mnk::MnkInputDriver` и `rex::ui::VirtualKey`, без Win32 `<Windows.h>`);
- `pvz::LocalPlayers` (`src/local_players.h`) и `ObservedDriver` (`src/input_backend.cpp`) для привязки P1/P2 (мышь + геймпады, Sony/Xbox глифы);
- `ReplayPad` (`pvz_replay_controller`) для детерминированных реплеев.

### 4.2. Предлагаемая структура `src/input/` (реализация вне рамок T34)

- `src/input/input_backend.{h,cpp}` — перенесённый `CreatePvzInputSystem` **только** на `SDLInputDriver` (Windows + Linux) + `BridgeMnkDriver` + `ReplayPad` + `NopInputDriver`, с удалением зависимости от `xinput_input_driver.h` и `<Windows.h>`.
- `src/input/xinput_seam.{h,cpp}` — нативная реализация шва `XInputGetState` (`0x822CB588`), `XInputSetState` (`0x822CB598`) и `XShowKeyboardUI` (`0x822CA118`), напрямую читающая/пишущая состояние в `InputSystem` / `LocalPlayers` и возвращающая `ERROR_SUCCESS` / `ERROR_DEVICE_NOT_CONNECTED` без XDK-таблиц.
- `src/input/gamepad_repeat.{h,cpp}` — перенос `Sexy::Gamepad::Update` (`0x82580D88`) в чистую форму T25 (без PPC-ассемблерного тела в `src/gamepad_repeat.cpp`) с сохранением политики 100 Hz-тика `RepeatSteps`.
- `src/input/mouse_dispatch.{h,cpp}` — обёртка над `WidgetManager` (`0x824A5F48`, `0x824A6140`, `0x824A6198`, `0x824A6890`, `0x824A68C0`), `key_bindings` и `input_replay`.

### 4.3. План доказуемости и совместимости с T12

1. **Статическая полнота**: `python -I scripts/analyze_input_seam.py --check` (`uncovered_count == 0`).
2. **Сборка и модульные тесты**: `cmd /c "build.bat test < NUL"` (включая unit-тесты `LocalPlayers`, `key_bindings`, `input_replay`).
3. **Реплеи T12 (P1/P2, мышь + геймпад)**:
   - Кооп и смена устройств: `tests/replays/feedback_coop_mouse_pad.csv`, `feedback_coop_pad_mouse.csv`, `feedback_coop_two_pads.csv`;
   - Versus P1+P2: `tests/replays/feedback_vs_join_mouse.csv`, `feedback_vs_join_pad.csv`, `feedback_vs_mouse_p2_sun.csv`;
   - Режимы курсора и автоповтор T07b: `tests/replays/cursor_modes.csv`, `t07b_coop_hold_matrix.csv`, `t07b_settings_hold_matrix.csv`, `t07b_repeat_acceleration.csv`, `sun_hold_regression.csv`.

## 5. Фактическая реализация T35

1. **Единый `SDLInputDriver` (`src/input/input_backend.{h,cpp}`):**
   - `XinputInputDriver` и `#ifdef _WIN32` ветка XInput полностью удалены; в `src/input/*` отсутствуют `<Windows.h>` и Win32-зависимости.
   - `CreatePvzInputSystem` на Windows и Linux использует `rex::input::sdl::SDLInputDriver`, `pvz::BridgeMnkDriver`, `ReplayPad` (`pvz_replay_controller`) и `nop::NopInputDriver`. Устаревший параметр `input_backend=xinput` логирует предупреждение и переключается на `sdl`.
   - Заголовок `src/input_backend.h` сохранён как прокси к `src/input/input_backend.h`.
   - Экспортированы `pvz::input::{GetState, SetVibration, GetCapabilities}`, обращающиеся к активному `rex::input::InputSystem` через `rex::Runtime::instance()->input_system()`.
2. **Нативный шов `src/input/xinput_seam.{h,cpp}`:**
   - Добавлен CVar `pvz_native_input` (`bool`, default `false` на этапе T35) и диагностические CVar `pvz_input_seam_trace`, `pvz_input_audit`.
   - При `--pvz_native_input=true` хуки `sub_822CB588` (`XInputGetState`), `sub_822CB598` (`XInputSetState`) и `sub_822CA118` (`XShowKeyboardUI`) работают напрямую через `pvz::input::GetState`/`SetVibration` и безопасную заглушку `ERROR_CANCELLED` (`1223`) без вызова XDK/XAM-оригиналов (`xdk == 0`).
   - При `--pvz_native_input=false` вызовы делегируются в `__imp__sub_*`.
3. **Перенос `Sexy::Gamepad::Update` (`0x82580D88`) в форму T25 (`src/game/Gamepad.{h,cpp}`, `src/gamepad_repeat.cpp`):**
   - 1694-строчное PPC-тело в `src/gamepad_repeat.cpp` удалено; `REX_HOOK_RAW(sub_82580D88)` вызывает типизированный метод `pvz::game::Gamepad::Update(repeat_steps)` поверх `src/native/typed.h` (0 вхождений `PPCContext` / `ctx.` / `c.r` / `sub_8` / `0x82` / `PPC_LOAD` в `src/game/Gamepad.cpp`).
   - Сохранена политика 100 Hz-автоповтора (`pvz_gamepad_repeat_fix`, `pvz_gamepad_repeat_trace`, `RepeatSteps`), точная радиальная мёртвая зона (`9000.0f`), порог цифровых направлений стика (`24575`), порог триггеров (`30`), обработка отключения (`1167`) и таймер вибрации (`0.01f`).
   - CTest `gamepad_repeat_body` переведён на `tests/gamepad_update_test.cpp` (тестирует чистый `Gamepad::Update` на синтетических гостевых буферах), добавлен CTest `xinput_seam` (`tests/xinput_seam_test.cpp`).
   - Хуки группы C в `src/mouse_bridge.cpp`, `src/service_mouse.cpp`, `src/challenge_mouse.cpp` не затрагивались.
