# T31. Нативный I/O-слой (`src/io/`): прямой ридер `.pak`/XCTD, переносимый VFS и сохранения

**Этап:** границы платформы · **Зависит от:** T29 (принята и влита в `master`) · **Объём:** большой · **Меняет поведение игры:** только под флагом · **Можно параллельно:** с T26, T30

## Цель

Заменить гостевой файловый I/O и эмуляцию XDK-хранилища переносимым нативным слоем
`src/io/` под флагом `--pvz_native_io=true` (выключен по умолчанию), сохранив 100%
побайтную совместимость с существующими профилями и сохранениями в `runtime-data/user/`
(включая Linux case-insensitive поиск путей).

**Решение владельца (25.11.2026):**
- При записи игрового сохранения `pvz_savegame.dat/game_0.dat` **сохранять запись
  328-байтного заголовка** `Headers/00000001/pvz_savegame.dat.header` для совместимости с
  Xenia.

Исходные данные — [docs/native-port/io-seam.md](../io-seam.md),
[docs/native-port/data/io-seam.csv](../data/io-seam.csv) и [docs/native-port/assets.md](../assets.md).

## Что сделать

1. **Прямой ридер `.pak` и распаковщик XCTD (`src/io/pak_reader.{h,cpp}`):**
   - Реализовать чтение стандартных Xbox `.pak` (`en.pak`, `de.pak`, `es.pak`, `fr.pak`,
     `it.pak`, `na.pak`) и XCTD-сжатых архивов (`main.pak`, `jp.pak`, framed LZX — закрыть
     открытые детали XCTD по Xbox-коду из T09/T29).
   - Построить case-insensitive индекс записей с нормализацией `\` → `/`.
   - Покрыть тестом: побайтная сверка выборки распакованных файлов из `main.pak` и `en.pak`
     с эталонным чтением через гостевой `PakInterface::ReadFile` (`0x824B2D20`).

2. **Переносимый VFS ассетов (`src/io/asset_vfs.{h,cpp}`):**
   - Нормализация `\` → `/`, снятие виртуальных префиксов `d:\`, `game:\`, `pvzsave:\`.
   - Регистронезависимый поиск поверх `std::filesystem` для POSIX/Linux (закрыть все случаи
     из раздела 5 `io-seam.md`: `images\gameIcon.dat`, `PopCap_Logo_MedQual_720p.wmv`,
     `ArcadeInfo.xml`, `pc/dualshock/*.ptx`, `mouse/`).
   - Совместимость с существующими перехватами порта (`src/controller_assets.cpp` на
     `PakInterface::ReadFile` `0x824B2D20`, `src/game_edition.cpp`, `b020_resource_manager.cpp`).

3. **Прямой слой сохранений и профилей (`src/io/save_storage.{h,cpp}`):**
   - Чтение/запись профильных файлов `runtime-data/user/584109FF/profile/User/`:
     `63E83FFF` (850 Б), `63E83FFE` (1000 Б), `63E83FFD` (160 Б) — с точным big-endian
     форматом и атомарной записью.
   - Чтение/запись/удаление контейнера уровня `pvz_savegame.dat/game_0.dat` с вычислением и
     проверкой 20-байтного SHA-1 (`[0..19]` по `[20..EOF]`), записью `__thumbnail.png` и
     **сохранением/записью 328-байтного заголовка** `Headers/00000001/pvz_savegame.dat.header`.
   - Лицензия XBLA (`LawnApp::CheckLicense` `0x821AFCA0`) без обращения к XAM.

4. **Подключение шва и аудит обходов (`src/io/io_seam.{h,cpp}`):**
   - Флаг `--pvz_native_io=true` (выключен по умолчанию): перенаправляет операции шва
     (`PakInterface`, `Xbox360PlayerInfo`, `StorageManager`, `LawnApp::CheckLicense` и
     резолверы свободных файлов из `io-seam.csv`) в `src/io/`.
   - Диагностический счётчик обходов XDK storage/file вызовов (аналог аудита T21).
   - Без флага поведение игры, `b006_profiles.cpp` и `controller_assets.cpp` не меняются.

5. **Доказательство эквивалентности:**
   - Модульный тест `tests/native_io_test.cpp`: нормализация путей и case-insensitive резолвер,
     чтение `main.pak` (XCTD) и `en.pak`, round-trip `63E83FFF`/`63E83FFE`/`63E83FFD` и
     `game_0.dat` (SHA-1 + 328 Б header).
   - Побайтная сверка записанных сохранений под `--pvz_native_io=true` против базового прогона
     на 4 реплеях из `io-seam.md`:
     - `game_settings.csv` и `services_settings_pad.csv` (`63E83FFF`, `63E83FFE` побайтно;
       `63E83FFD` побайтно вне допустимой неинициализированной зоны `+0x9EB..+0x9F7`);
     - `adventure_entry.csv` (`63E83FFF` и `pvz_savegame.dat/game_0.dat` включая SHA-1);
     - `zen_mouse.csv` (`63E83FFE` и `63E83FFF`).

## Входы и ограничения

- Работать в отдельном `git worktree` от текущего `master` (`3d9594e`).
- Переносимый C++23 (`std::filesystem`) без `Windows.h`; `.\build-linux.bat` должна
  собираться и линковаться без ошибок.
- Не править SDK, `generated/`, `assets/`, `src/render/*`, `src/audio*`.
- Не копировать код из GPL/LGPL-проектов (PvZ-Portable, PvZ TV Touch).
- Флаг `--pvz_native_io` выключен по умолчанию.
- Не коммитить, не пушить и не удалять worktree с junction-ссылками.

## Результат

- новые файлы в `src/io/` (`pak_reader`, `asset_vfs`, `save_storage`, `io_seam`);
- `CMakeLists.txt` и тест `tests/native_io_test.cpp`;
- обновления в `docs/native-port/io-seam.md` (уточнённый формат XCTD и результаты сверки);
- `docs/native-port/reports/T31.md` (все 7 разделов по `agent-guide.md`).

## Критерии приёмки

- [ ] `src/io/pak_reader` корректно читает и `en.pak`, и XCTD-сжатый `main.pak`; выборка
      файлов совпадает побайтно с чтением через игру.
- [ ] Побайтная сверка сохранений на 4 реплеях (`game_settings`, `services_settings_pad`,
      `adventure_entry`, `zen_mouse`) с `--pvz_native_io=true` против базового прогона
      пройдена (включая SHA-1 `game_0.dat` и 328-байтный Xenia-заголовок).
- [ ] Существующие хуки порта (`controller_assets.cpp` подсказки мыши/DualShock, импорт
      мини-игр) работают под `--pvz_native_io=true`.
- [ ] Регрессии T12: **276/276** без флага и **276/276** с `--pvz_native_io=true`.
- [ ] `.\build.bat`, `cmd /c "build.bat test < NUL"` (включая `native_io_test`) и
      `.\build-linux.bat` проходят без ошибок.
- [ ] `python -I scripts/analyze_io_seam.py --check` продолжает проходить с `uncovered=0`.

## Вне рамок

Включение `--pvz_native_io=true` по умолчанию; изменение формата сохранений; миграция
сохранений PC-версии; правка SDK.

## Важно про рабочие деревья

Worktree содержат junction-ссылки на основную папку. Не удалять их рекурсивно и не
вызывать `git worktree remove` — см. `agent-guide.md`.
