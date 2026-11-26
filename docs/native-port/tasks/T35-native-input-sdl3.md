# T35 — Нативный слой ввода `src/input/` (единый `SDLInputDriver` + T25 `Sexy::Gamepad::Update`)

Сначала прочитать [agent-guide.md](../agent-guide.md) и [input-seam.md](../input-seam.md).

## Цель

1. Реализовать переносимый нативный слой ввода в `src/input/` (Windows + Linux) на основе единого `rex::input::sdl::SDLInputDriver`, полностью убрав зависимость от `rex::input::xinput::XinputInputDriver` и `<Windows.h>` (решение владельца по итогам T34).
2. Добавить нативный шов `src/input/xinput_seam.{h,cpp}` для `XInputGetState` (`0x822CB588`), `XInputSetState` (`0x822CB598`) и `XShowKeyboardUI` (`0x822CA118`) под флагом `--pvz_native_input` (с поддержкой `LocalPlayers`, `BridgeMnkDriver` и `ReplayPad`).
3. Перенести `Sexy::Gamepad::Update` (`0x82580D88`) из PPC-тела (`src/gamepad_repeat.cpp`, ~1694 строки) в чистый C++ в форме T25 (`src/game/Gamepad.{h,cpp}` поверх `src/native/typed.h`) с сохранением политики 100 Hz автоповтора (`pvz_gamepad_repeat_fix`, `pvz_gamepad_repeat_trace`).
4. **Не трогать** ~39 хуков группы C в `src/mouse_bridge.cpp`, `src/service_mouse.cpp`, `src/challenge_mouse.cpp` (решение владельца по итогам T34).

## Входы

- [input-seam.md](../input-seam.md), [input-seam.csv](../data/input-seam.csv), [T34.md](../reports/T34.md).
- `src/input_backend.{h,cpp}`, `src/bridge_mnk_driver.h`, `src/local_players.h`, `src/gamepad_repeat.cpp`.
- Образец T25: `src/native/typed.h`, `src/game/Dialog.{h,cpp}`, `src/game/GamepadControls.{h,cpp}`.
- Тесты и реплеи: `tests/replays/feedback_coop_*.csv`, `feedback_vs_*.csv`, `cursor_modes.csv`, `t07b_*.csv`, `sun_hold_regression.csv`, CTest `gamepad_repeat_body`, `local_players`, `bridge_mnk`, `mouse_input`, `pointer_mapping`, `input_activity`.

## Требования к реализации

### 1. Единый `SDLInputDriver` без `XinputInputDriver`
- В `src/input/input_backend.{h,cpp}` (или перенесённом `src/input_backend.cpp` с сохранением заголовка-прокси при необходимости) полностью удалить `#include <rex/input/xinput/xinput_input_driver.h>` и `#ifdef _WIN32` ветку XInput.
- `CreatePvzInputSystem` на Windows и Linux использует `rex::input::sdl::SDLInputDriver` + `pvz::BridgeMnkDriver` + `ReplayPad` (`pvz_replay_controller`) + `NopInputDriver`.
- Если в конфиге/CLI передан устаревший `input_backend=xinput`, логировать предупреждение и использовать `sdl` (без падения).
- `src/input/*` не должно содержать `#include <Windows.h>` или Win32-зависимостей.

### 2. Нативный шов `src/input/xinput_seam.{h,cpp}`
- Добавить CVar `pvz_native_input` (`bool`, **default `false`** в рамках T35; решение о `default=true` принимает владелец на приёмке).
- Под `--pvz_native_input=true`:
  - `XInputGetState` (`0x822CB588`) напрямую запрашивает состояние из `pvz::input::GetState(user_index, out_state)` (опираясь на активный `InputSystem` / `LocalPlayers` / `ReplayPad`), записывает структуру `X_INPUT_STATE` в big-endian guest memory и возвращает `ERROR_SUCCESS` (`0`) или `ERROR_DEVICE_NOT_CONNECTED` (`1167`).
  - `XInputSetState` (`0x822CB598`) напрямую отправляет виброотдачу в `InputSystem` и возвращает `ERROR_SUCCESS` / `ERROR_DEVICE_NOT_CONNECTED`.
  - `XShowKeyboardUI` (`0x822CA118`) остаётся корректно обработанным (безопасная нативная заглушка / возврат отмены без обращения к XAM UI, если нет хост-диалога).
- При `--pvz_native_input=false` вызовы делегируются в оригинальные функции без изменения поведения.
- Добавить детерминированную диагностическую трассу `--pvz_input_seam_trace=<path>` (или счётчики аудита `--pvz_input_audit`) для подтверждения, что под `--pvz_native_input=true` прямых XDK-обращений в `__imp__XamInput*` — `0`.

### 3. Перенос `Sexy::Gamepad::Update` (`0x82580D88`) в форму T25
- Реализовать `src/game/Gamepad.h` и `src/game/Gamepad.cpp` поверх `src/native/typed.h`:
  - Чистый C++ метод без `PPCContext`, `ctx.r*`, `PPC_LOAD_*` в теле метода.
  - Точная семантика `0x82580D88` из `generated/default/pvz_recomp.92.cpp` и `src/gamepad_repeat.cpp`: чтение `XInputGetState`, deadzone/аналоговые стики, курки, фронты нажатий/отпусканий, вибрация (`XInputSetState` по таймеру), 100 Hz-автоповтор (`pvz_gamepad_repeat_fix`, `pvz_gamepad_repeat_trace`, `RepeatSteps`).
  - Тонкий `REX_HOOK_RAW(sub_82580D88)` вызывает типизированный метод; старое 1694-строчное PPC-тело в `src/gamepad_repeat.cpp` удаляется (или заменяется тонкой обёрткой/переносится в `src/game/Gamepad.cpp`).
- **Важно про CTest `gamepad_repeat_body`:** проверить, что именно проверяет этот тест; заменить/обновить его так, чтобы он тестировал новую чистую реализацию `Sexy::Gamepad::Update` (фронты, deadzone, автоповтор 100 Hz, переподключение контроллера, таймер вибрации) на синтетических гостевых буферах, без ослабления покрытия.

### 4. Ограничения
- Не редактировать `generated/`, `assets/`, `.cache/`, `rexglue-sdk/`, `tools/linux-sysroot/`.
- Не менять дефолты уже включённых флагов (`pvz_native_render`, `pvz_native_audio`, `pvz_native_io` остаются `true`; новый `pvz_native_input` в T35 — `false`).
- Не трогать хуки группы C в `src/mouse_bridge.cpp`, `src/service_mouse.cpp`, `src/challenge_mouse.cpp`.
- Код не копируется из GPL/LGPL-проектов.

## Критерии приёмки

1. `XinputInputDriver` и `<Windows.h>` полностью удалены из `src/input/*` и `src/input_backend.*`.
2. `Sexy::Gamepad::Update` (`0x82580D88`) переписан в чистом C++ в форме T25 (`0` вхождений `PPCContext` / `ctx.r` / `PPC_LOAD` в теле метода), 1694-строчное PPC-тело удалено.
3. Unit-тесты в `cmd /c "build.bat test < NUL"` проходят полностью (**44/44+**), включая тесты `Gamepad::Update` (T07b repeat, deadzone, vibration) и `xinput_seam`.
4. `.\build.bat` и `.\build-linux.bat` собираются без ошибок.
5. `python -I scripts/analyze_input_seam.py --check` возвращает `uncovered_count == 0`, `csv_errors == []`.
6. Полные регрессии T12 (`shop`, `services`, `multiplayer`, `feedback`) проходят **276/276** при `--pvz_native_input=false` и **276/276** при `--pvz_native_input=true` (при текущих дефолтных нативных Render + Audio + I/O), а также пройдены реплеи `t07b_coop_hold_matrix.csv`, `t07b_settings_hold_matrix.csv`, `t07b_repeat_acceleration.csv`, `cursor_modes.csv`.
7. В отчёте `docs/native-port/reports/T35.md` приведены доказательства, результаты прогонов и рекомендация владельцу по переводу `pvz_native_input` в `default=true`.

## Что сдать

- `src/input/*` (`input_backend.{h,cpp}`, `xinput_seam.{h,cpp}`) и `src/game/Gamepad.{h,cpp}` + обновлённые `CMakeLists.txt` и unit-тесты.
- Обновлённый [input-seam.md](../input-seam.md) (раздел о фактической реализации T35).
- Отчёт [T35.md](../reports/T35.md).
