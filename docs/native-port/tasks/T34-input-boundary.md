# T34. Граница ввода (XInput / XAM / мышь / клавиатура): исследование шва и план выпрямления

**Этап:** исследование границ · **Зависит от:** T24, T25 (приняты) · **Объём:** средний · **Меняет поведение игры:** нет · **Можно параллельно:** с T32, T33

## Цель

Завершить исследование четвёртой (последней) платформенной границы рантайма — **ввода** —
по проверенному шаблону T28 (аудио) и T29 (файлы/сохранения). Составить полную карту
ввода Xbox (`XInput`/`XAM` → `Sexy::WidgetManager` / `GamepadControls` / `BaseGamepadControls`),
сопоставить её с существующими хуками порта (`mouse_bridge.cpp`, `service_mouse.cpp`,
`challenge_mouse.cpp`, `gamepad_repeat.cpp`, `input_backend.cpp`) и определить:
- какой минимальный нативный слой ввода нужен, чтобы убрать зависимость от XDK `XInput`/`XAM`;
- какие из текущих хрупких хуков ввода в `src/mouse_bridge.cpp` стоит перенести в чистые
  точечные методы **T25** (`src/game/*.cpp`), а какие трогать не нужно.

## Что сделать

1. **Инвентаризация шва ввода.**
   - Опираясь на `src/xbox_names.h` (T24), `docs/native-port/data/hook-inventory.csv` (T03),
     `docs/input-inventory/handlers.md` и существующие модули `src/input_backend.cpp`,
     `src/mouse_bridge.cpp`, `src/service_mouse.cpp`, `src/challenge_mouse.cpp`,
     `src/gamepad_repeat.cpp`, `src/key_bindings.cpp`, составить полную таблицу точек ввода:
     - XDK / XAM-вызовы (`XInputGetState`, `XInputSetState`, `XInputGetCapabilities`,
       `XamInputGetKeystroke`, профили/контроллеры локальных игроков P1/P2);
     - верхний уровень диспетчеризации в `Sexy` и `game` (`WidgetManager`, `GamepadControls`,
       `BaseGamepadControls`, `ZenGardenControls`, `TreeOfWisdomControls`, экраны меню,
       кооп/Versus P1+P2).
2. **Доказательство статической полноты.**
   - Написать воспроизводимый анализатор `scripts/analyze_input_seam.py` с `--check` и
     фиксацией SHA-256 входов, который находит все прямые переходы из `game` и `sexy` в
     XDK/XAM-функции ввода и сверяет их с `docs/native-port/data/input-seam.csv`
     (`uncovered == 0` или явный список исключений).
3. **Аудит существующих хуков ввода порта.**
   - Сгруппировать все хуки ввода из `hook-inventory.csv` (`mouse_bridge.cpp`, `service_mouse.cpp`,
     `challenge_mouse.cpp`, `gamepad_repeat.cpp`) по назначению и хрупкости:
     - какие хуки чисто переводят PC мышь/клавиатуру в события игры (и должны остаться или
       переехать в тонкий `src/input/`);
     - какие хуки «подправляют» внутреннюю логику Xbox-функций (кандидаты на точечный перенос
       в чистую форму **T25** `src/game/*.cpp`, только если мы планируем их модифицировать).
4. **План нативного слоя ввода и доказуемости.**
   - Описать архитектуру тонкого переносимого слоя `src/input/` (поверх SDL3 gamepad/keyboard/
     mouse, уже присутствующего в SDK, без `<Windows.h>` / Win32 `XInput` на Linux) с
     сохранением 100% совместимости со всеми существующими реплеями `tests/replays/*.csv` и
     регрессиями T12 (P1/P2 кооп, Versus, PC/Console курсор, `gamepad_repeat`).

## Входы и ограничения

- Работать в отдельном `git worktree` от текущего `master` (`93abc89`).
- Это исследовательская задача: поведение игры, `src/*` и `CMakeLists.txt` не менять.
- Не копировать код из GPL/LGPL-проектов.
- Не коммитить, не пушить и не удалять worktree с junction-ссылками.

## Результат

- `docs/native-port/input-seam.md` — карта ввода Xbox, аудит хуков порта, архитектура
  `src/input/` и список кандидатов для T25;
- `docs/native-port/data/input-seam.csv` — таблица операций шва (адрес, роль, ABI,
  вызывающие, достоверность, доказательство);
- `scripts/analyze_input_seam.py` — воспроизводимый статический анализатор с `--check` и
  SHA-256 входов;
- `docs/native-port/reports/T34.md` (все 7 разделов по `agent-guide.md`).

## Критерии приёмки

- [ ] Все прямые XDK/XAM-вызовы ввода из `game` и `sexy` учтены скриптом
      `analyze_input_seam.py --check` (`uncovered == 0` или каждый остаток объяснён).
- [ ] Проведён полный аудит всех хуков ввода порта (`mouse_bridge.cpp`, `service_mouse.cpp`,
      `challenge_mouse.cpp`, `gamepad_repeat.cpp`) со ссылками на адреса и строки.
- [ ] Предложена архитектура `src/input/` (Windows + Linux) с сохранением совместимости
      реплеев T12 (P1/P2, мышь + геймпад).
- [ ] `cmd /c "build.bat test < NUL"` проходит без изменений (**44/44**).

## Вне рамок

Реализация `src/input/`; переписывание `mouse_bridge.cpp`; правка SDK.

## Важно про рабочие деревья

Worktree содержат junction-ссылки на основную папку. Не удалять их рекурсивно и не
вызывать `git worktree remove` — см. `agent-guide.md`.
