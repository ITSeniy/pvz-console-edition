# Шов файлов, `.pak` и сохранений Xbox: T29

Исходный образ: SHA-256 `27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea`.
Поведение, пути и раскладки сверены по Xbox-коду (`.cache/pvz-image.bin`, `generated/default/*.cpp`),
существующим реализациям порта (`src/native/b006_profiles.cpp`, `src/native/b020_resource_manager.cpp`,
`src/controller_assets.cpp`, `src/game_edition.cpp`) и текущим файлам в `assets/` и `runtime-data/user/`.

## 1. Граница и доказательство полноты

Статический аудит: `python -I scripts/analyze_io_seam.py --check`.
Скрипт декодирует прямые ветвления (`b`/`bl` и условные прямые переходы, включая tail calls) во
всех функциях регионов `game` (`0x82120000..0x822B02B0`) и `sexy` (`0x82470058..0x825AFE08`) из
классификации T11 ([xbox-function-classes.csv](data/xbox-function-classes.csv)) и проверяет
покрытие по таблице [io-seam.csv](data/io-seam.csv).

В [io-seam.csv](data/io-seam.csv) **97 строк**:
- **29** XDK / Win32 / XContent / XUserProfile / XeCryptSha / CRT-stdio целей (`kind=xdk`);
- **59** вызывающих функций в `game` и `sexy`, порождающих **189** прямых рёбер (`uncovered == 0`):
  - **34** функциональные точки I/O-шва (`kind=seam`);
  - **18** точек отладочных/perf-логов (`kind=debug-log`);
  - **7** точек закрытия не-файловых/сетевых дескрипторов и перечислений (`kind=non-io-handle`: потоки, события, списки друзей);
- **9** высокоуровневых точек шва (`kind=seam`), не вызывающих XDK напрямую, но задающих оптимальный уровень замены (`PakInterface::ReadFile`, `PakInterface::FOpen`, `SexyAppBase::ReadBufferFromFile`, `SexyAppBase::LoadPTXImage`, `LawnPlayerInfo::SyncPlayerData`, `LawnPlayerInfo::SyncSummary`, `DefaultProfileMgr::Load`, `DefaultProfileMgr::Save`, `LawnLoadGame`).

Ограничение статического доказательства: оно доказывает полноту **прямых** ветвлений в указанное множество из 29 XDK/CRT целей. Косвенные вызовы (например, диспетчеризация через `0x827C1B6C` внутри `CreateFileA` `0x822CA200`) и вызовы из `middleware` (например, аудиопотоки FMOD, отнесённые к T28) проверяются отдельно.

## 2. Оба контура I/O

### Контур 1: Чтение ресурсов и внешних файлов (`assets/`)

| Узел / Адрес | Роль в Xbox | Что читает и как используется |
|---|---|---|
| `PakInterface::AddPakFile` (`0x824B2AC8`) | Открытие `.pak` (`CreateFileA`/`GetFileSize`/`ReadFile`) | Вызывается дважды из `0x8219F528` (`LawnApp`): грузит `d:\main.pak` (`0x820BEAA4`) и локализационный пакет (`na.pak`, `en.pak`, `jp.pak`, `de.pak`, `fr.pak`, `es.pak`, `it.pak` по `0x820BEA6C..0x820BEA9C`). |
| `PakInterface::ReadFile` (`0x824B2D20`) | Чтение ресурса целиком в память | Ищет путь в индексе `PakInterface+0x20` (`sub_824B4EE8` + `_stricmp` `0x825FA4A0`). **Уже перехвачен** в [controller_assets.cpp](../../src/controller_assets.cpp#L68-L118) для подмены `pc/dualshock/*.ptx` и `mouse/*.ptx` с аллокацией в физической памяти (`kSystemHeapPhysical`). |
| `PakInterface::FOpen` / `FindFirstFile` / `FindNextFile` / `FindClose` (`0x824B2E50`, `0x824B3320`, `0x824B3408`, `0x824B2988`) | Потоковое чтение и обход каталогов | Используется `ResourceManager`, `XMLParser` и `EncodingParser` при наличии индекса `.pak`; при отсутствии записи в `.pak` делает fallback на `FindFirstFileA` (`0x82616160`). |
| `SexyAppBase::LoadPTXImage` (`0x82480430`) | Загрузка текстур `.ptx` | Вызывает `PakInterface::ReadFile` (`0x824B2D20`). `b020_resource_manager.cpp` вызывает `app->GetImage` (`vtable+0x110`) и не обращается к XDK напрямую. |
| `LawnApp` startup (`0x8219FB78`) | Проверка/чтение внешних файлов | Открывает `game:\PopCap_Logo_MedQual_720p.wmv` (`0x820BEB20`) через `CreateFileA`/`GetFileSize`/`CloseHandle`; в `assets/` также лежат `ArcadeInfo.xml` и 14 PNG. |
| `0x82182C38`, `0x82284348`, `XMLParser` (`0x824EC180`), `EncodingParser` (`0x82556910`) | Чтение свободных файлов | Прямые вызовы `CreateFileA`/`GetFileSize`/`ReadFile`/`CloseHandle` для XML/текстовых/вспомогательных файлов. |
| [game_edition.cpp](../../src/game_edition.cpp) | Проверка собственной копии | Нативный слой (вне Xbox-кода): проверяет `.pvz-import.toml`, SHA-256 файлов и умеет читать STFS/XISO при импорте. |

### Контур 2: Чтение и запись сохранений и профилей (`runtime-data/user/`)

| Узел / Адрес | Роль в Xbox | Хранилище и API |
|---|---|---|
| `Xbox360PlayerInfo::LoadProfile` (`0x8254AD88`) | Загрузка профиля игрока | Вызывает `XUserReadProfileSettings` (`0x82657790` → `__imp__XamUserReadProfileSettings`) для 3 ID из `0x82071AC4`: `63E83FFF`, `63E83FFE`, `63E83FFD`. |
| `Xbox360PlayerInfo::SaveProfile` (`0x8254AE90`), `WriteSingleSetting` (`0x8254B190`) | Сохранение профиля игрока | Проверяет полную лицензию (`app->vtable+412`); при триале выставляет флаг отложенного сохранения (`self+151=1`), иначе вызывает `XUserWriteProfileSettings` (`0x826577F8`). |
| `LawnPlayerInfo::SyncPlayerData` (`0x821D8F60`), `SyncSummary` (`0x821D9030`) | Сериализация 3 секций профиля | Переведены в [b006_profiles.cpp](../../src/native/b006_profiles.cpp). Секции `0`, `1`, `2` соответствуют `63E83FFF`, `63E83FFE`, `63E83FFD`. |
| `StorageManager` (`0x8216FDA0` save, `0x821706E0` load, `0x82170C68` delete, `0x82170B80` device UI, `0x8216F8B8` read) | Сохранение/загрузка уровня `Board` | Монтирует `pvzsave:\` (`0x820B8E60`) через `XContentCreate` (`0x822CAAE8`), читает/пишет `game_0.dat`, ставит иконку `images\gameIcon.dat` (`XContentSetThumbnail` `0x822CAA58`), считает SHA-1 (`XeCryptSha*` `0x822CAB28..38`), сбрасывает буферы (`XContentFlush` `0x822CAA50`). |
| `LawnLoadGame` (`0x82205890`), `SyncBoard` (`0x82204E48`) | Десериализация `Board` | Проверяет 12-байтный raw header (`0xFEEDDEAD`, версия `8`), затем синхронизирует состояние поля. |
| `DefaultProfileMgr::Load`/`Save` (`0x825892B0`, `0x825894F0`) | Наследный PC-контур профилей | Переведён в `b006_profiles.cpp`; читает/пишет `userdata/users.dat` и `userdata/user%d.dat` через `SexyAppBase::ReadBufferFromFile` (`0x8247B1B0`) / `WriteBytesToFile` (`0x82478818`) / `EraseFile` (`0x82478578`). |
| `LawnApp::CheckLicense` (`0x821AFCA0`) | Проверка лицензии XBLA | Вызывает `XContentGetLicenseMask` (`0x822CAA60` → `__imp__XamContentGetLicenseMask`). |

## 3. Обоснование оптимального уровня шва

Оптимальный уровень для нативной замены — **высокоуровневый гибридный шов**:
1. **Ресурсный шов**: `PakInterface` (`0x824B2AC8`, `0x824B2D20`, `0x824B2E50`, `0x824B3320`, `0x824B3408`, `0x824B2988`, `0x824B2500`) + резолвер свободных файлов (`0x8219FB78` WMV, `0x82182C38`, `0x82284348`, `0x824EC180`, `0x82556910`).
2. **Шов сохранений и профилей**: `Xbox360PlayerInfo` (`0x8254AD88`, `0x8254AE90`, `0x8254B190`) + `StorageManager` (`0x8216F8B8`, `0x8216FDA0`, `0x821706E0`, `0x82170B80`, `0x82170C68`) + `LawnApp::CheckLicense` (`0x821AFCA0`).

Почему **не** низкоуровневый слой (`NtOpenFile` / XContent / эмуляция XDK-контейнеров):
- Порт уже перехватывает `PakInterface::ReadFile` (`0x824B2D20`) в `controller_assets.cpp` и уже перевёл `LawnPlayerInfo` / `DefaultProfileMgr` в `b006_profiles.cpp`.
- Низкоуровневые Win32-обёртки (`0x822CA200..0x822CAD20`) используют XDK-таблицу `0x827C1B6C`, символическое монтирование `d:\`, `game:\`, `pvzsave:\` и XAM-сессии STFS. Перенос логики на уровень `PakInterface` + `Profile/Save` позволяет убрать эмуляцию XDK-хранилища целиком, сохраняя 100% совместимость с `runtime-data/user`.

## 4. Форматы и совместимость сохранений (`runtime-data/user`)

Файлы профиля лежат в `runtime-data/user/584109FF/profile/User/` (без 24-байтной Xenia-обёртки; см. [assets.md](assets.md#L211-L232)):

| Файл | Размер | Секция `LawnPlayerInfo` | Структура (big-endian) и контрольная сумма |
|---|---:|---|---|
| `63E83FFF` | 850 Б | `section == 0` (`SyncSummary` `0x821D9030`) | `+0x00`: BE u32 `version=19` (`0x13`); `+0x04`: Adventure level (`field_21c`); `+0x08`: coins/10 (`field_220`); `+0x0C`: `flags` (`+0x218`); `+0x10..+0x19F`: `levels[100]` (`400` Б); `+0x1A0..+0x2DF`: `values_3b4[80]` (`320` Б, магазин/предметы); `+0x2E0..+0x2FB`: 7×BE u32 (`field_4f4..508`, `28` Б); `+0x2FC..+0x30B`: 2×BE double (`time_8f8`, `time_900`, `16` Б); `+0x30C..+0x311`: `bytes_91c[6]`; `+0x312..+0x351`: `bytes_92a[32]` + `bytes_94a[32]`. **Контрольной суммы нет.** |
| `63E83FFE` | 1000 Б | `section == 1` | Zen Garden: `50 × 20` байт (`records[50][20]` по `+0x510` в `LawnPlayerInfo`). **Контрольной суммы нет.** |
| `63E83FFD` | 160 Б | `section == 2` | `+0x00..+0x97` (`152` Б): сырой дамп `LawnPlayerInfo+0x96C..+0xA03` (настройки, `award_flags`, `bytes_998`, `bytes_9c9`, 3×BE float `+0x9F8..+0xA03` по файловым смещениям `0x8C..0x97`). Зона `+0x9EB..+0x9F7` (файловые смещения `0x7F..0x8B`, `13` Б) не инициализируется конструктором (наблюдение T20). `+0x98..+0x9F` (`8` Б): `field_910`. **Контрольной суммы нет.** |

Контейнер игрового сохранения `runtime-data/user/B13EBABEBABEBABE/584109FF/00000001/pvz_savegame.dat/`:
- `game_0.dat` (`83030` Б на проверенном образце): `+0..+19` — SHA-1 байтов `[+20..EOF]`; `+20` — LE u32 `12`; `+24` — BE `0xFEEDDEAD`; `+28` — BE `8`; `+32` — BE `0xC8CEBCAA`; `+36..` — сериализованный `Board` (`SyncBoard`).
- `__thumbnail.png` (`11222` Б): иконка сохранения из `images\gameIcon.dat` (`XContentSetThumbnail`).
- `../Headers/00000001/pvz_savegame.dat.header` (`328` Б): заголовок контейнера Xenia/STFS; нативному `src/io/` не требуется для работы игры, но должен сохраняться нетронутым при наличии.

## 5. Риски чувствительности к регистру на Linux

1. **Внутри `.pak`**: `PakInterface::ReadFile` сравнивает имена через `_stricmp` (`0x825FA4A0`), поэтому внутри архивов регистр не влияет. Но при чтении распакованных ресурсов с ФС Linux возникают прямые несовпадения:
   - `images\gameIcon.dat` (`0x8281681C` в `.rdata`) vs `images/gameicon.dat` в `main.pak`;
   - обратные слэши `\` в путях (`properties\LawnStrings.txt`, `properties\Layout.xml`, `images\SeedPacket_Larger.ptx`, `sounds\mainmusic.xm`).
2. **В корне `assets/`**: смешанный регистр `PopCap_Logo_MedQual_720p.wmv`, `ArcadeInfo.xml` и 14 PNG (`Chomp.png`, `CloseShave.png`, `HomeLawnSecurity.png` и др.) vs нижний регистр `main.pak`, `en.pak`..`na.pak`, `pc/dualshock/*.ptx`, а также `mouse/` рядом с исполняемым файлом.
3. **В `runtime-data/user/`**: смешанный регистр каталогов `User` (`584109FF/profile/User/63E83FFF`) и `Headers` (`B13EBABEBABEBABE/584109FF/Headers/...`), верхний регистр hex-ID (`584109FF`, `63E83FFF`, `B13EBABEBABEBABE`) и нижний регистр `pvz_savegame.dat/game_0.dat`, `pvz.toml`.

**Требование к `src/io/`**: нормализовать `\` → `/`, снимать виртуальные префиксы `d:\`, `game:\`, `pvzsave:\` и иметь регистронезависимый резолвер имён поверх `std::filesystem` для POSIX/Linux.

## 6. Архитектура `src/io/` и план доказуемости

Предлагаемая структура тонкого переносимого слоя `src/io/` (реализация вне рамок T29):
- `src/io/pak_reader.{h,cpp}` — прямой потоковый/буферный ридер Xbox `.pak` и распаковщик XCTD (framed LZX; закрытие открытых вопросов XCTD из [assets.md](assets.md#L181-L207)) с case-insensitive картой записей.
- `src/io/asset_vfs.{h,cpp}` — резолвер путей (`d:\`, `game:\`, `pc/dualshock/`, `mouse/`) поверх `std::filesystem` с нормализацией `\` и case-insensitive поиском на Linux, объединяющий `PakInterface::ReadFile` (`0x824B2D20`) и свободные файлы.
- `src/io/save_storage.{h,cpp}` — прямой читатель/писатель профилей `63E83FFF`/`63E83FFE`/`63E83FFD` и контейнера `pvz_savegame.dat/game_0.dat` (с вычислением/проверкой 20-байтного SHA-1) в `runtime-data/user/` с полной обратной совместимостью.
- `src/io/io_seam.{h,cpp}` — регистрация хуков уровня шва (`PakInterface`, `Xbox360PlayerInfo`, `StorageManager`, `LawnApp::CheckLicense`) и счётчиков обхода по аналогии с `T21`.

### План доказуемости
1. **Статическая полнота**: `python -I scripts/analyze_io_seam.py --check` (`uncovered == 0` по всем 189 прямым рёбрам из `game` и `sexy`).
2. **Побайтное совпадение чтения ресурсов**: сравнить буферы, возвращённые `src/io/pak_reader` + `asset_vfs`, с эталонными байтами `main.pak`, `en.pak`, `PopCap_Logo_MedQual_720p.wmv`, `ArcadeInfo.xml` и выборкой из `PakInterface::ReadFile`.
3. **Побайтное совпадение сохранений на 4 реплеях**:
   - `tests/replays/game_settings.csv` и `tests/replays/services_settings_pad.csv` — побайтное равенство `63E83FFF` и `63E83FFE`, и равенство `63E83FFD` вне допустимой неинициализированной зоны `+0x9EB..+0x9F7` (смещения `0x7F..0x8B`, принятой в T20);
   - `tests/replays/adventure_entry.csv` — побайтное равенство `63E83FFF` и `pvz_savegame.dat/game_0.dat` (включая SHA-1 `[0..19]`);
   - `tests/replays/zen_mouse.csv` — побайтное равенство `63E83FFE` (50 слотов Zen Garden) и `63E83FFF`.

## 7. Результаты T31: уточнение формата XCTD и реализация `src/io/`

В рамках T31 слой `src/io/` реализован на переносимом C++23 (`std::filesystem`, без `Windows.h`) под флагом `--pvz_native_io=true` (по умолчанию `false`, управляется также через `REX_PVZ_NATIVE_IO=true`) без изменения поведения базового режима, `src/controller_assets.cpp`, `src/game_settings.cpp` и `src/native/b006_profiles.cpp` (цепочки перехвата `0x824B2D20` и `0x821AFCA0` подключены через `COMPILE_DEFINITIONS` в `CMakeLists.txt`).

### Уточнённый формат XCTD (`main.pak`, `jp.pak`)
Открытые вопросы из [assets.md](assets.md#L181-L207) закрыты по Xbox-декомпрессору (`sub_824B3878`):
1. **Несжатые сегменты (`segment_len == 0`)**: в `main.pak` (сегмент 178) и `jp.pak` (сегменты 5 и 6) нулевой элемент таблицы длин означает несжатый 1 MiB блок (`0x100000` байт, либо остаток `uncompressed_size` для последнего сегмента), копируемый без LZX-фрейминга — в `xctd_rip.exe` они ошибочно давали `bad chunk size 0`.
2. **Выравнивание нечётных LZX-чанков (16-бит LE word padding)**: `lzx_decompress` читает 16-битные little-endian слова; если сжатая длина BE16-чанка нечётная (например, чанк 10 сегмента 33 в `jp.pak` длиной `11193` байт), в поток перед следующим чанком добавляется `1` нулевой байт-заполнитель (`if (chunk_len & 1u) seg_lzx.push_back(0u)`).
3. **Упаковка таблицы длин**: поддерживаются и 20-битная (упакованные в BE32 с шагом 3/2 и 24-битной маской), и 32-битная (`(flags & 0x00C00000u) != 0`) таблицы сегментов.
4. **Проверка архивов**: `tests/native_io_test.cpp` (`native_io`) подтверждает декодирование `main.pak` с точным SHA-256 `c43eb9e1aa5686c25e5b44ff11841b1619f3934bc3a0ccc8a87417c85cf29f04` и загрузку `jp.pak`, `de.pak`, `es.pak`, `fr.pak`, `it.pak`, `en.pak`.

### Реализованный контур и ключевые особенности
- `src/io/pak_reader.{h,cpp}`: чтение plain `.pak` (`0xBAC04AC0`) и XCTD (`0x0FF512ED`) через `lzx_decompress` (`<rex/system/lzx.h>`), case-insensitive индекс с нормализацией `\` → `/` и приоритет позднее смонтированных пакетов (`<lang>.pak` поверх `main.pak`).
- `src/io/asset_vfs.{h,cpp}`: нормализация путей, снятие виртуальных префиксов `d:\`, `game:\`, `pvzsave:\` до проверки `is_absolute()`, кэшированный регистронезависимый резолвер поверх `std::filesystem` (устраняет повторные системные вызовы при промахах поиска ресурсов) и атомарная запись (`.tmp.<seq>` + `rename`).
- `src/io/save_storage.{h,cpp}`: чтение/запись профильных секций `63E83FFF`/`63E83FFE`/`63E83FFD`, чтение/запись/удаление слотовых файлов контейнера `pvz_savegame.dat/game_<N>.dat` (включая `game_0.dat` и `game_18..27.dat`) с 20-байтным SHA-1 префиксом (`pvz::PortableHasher`), `__thumbnail.png` и сохранением/записью 328-байтного `Headers/00000001/pvz_savegame.dat.header` (`XCONTENT_AGGREGATE_DATA`).
- `src/io/io_seam.{h,cpp}`: перехват `PakInterface` (`AddPakFile`, `0x824B2428` status=1, `0x824B24A0` error=0, `0x824B3738`/`0x824B2500`, `ReadFile`, `FOpen`, `FindFirst/Next/Close`), свободных ридеров (`0x8216F8B8`, `0x82182C38`, `0x82284348`, `0x824EC180`, `0x82556910` через `PakRecord`), `FileExists`/`MkDir`, `StorageManager` (`Save`/`Load`/`Delete`/`SelectDevice`), `XUser{Read,Write}ProfileSettings` и `LawnApp::CheckLicense` с подсчётом обходов XDK. Подробности сверки и прогонов T12 — в [reports/T31.md](reports/T31.md).
