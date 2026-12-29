# Шов аудио Xbox: T28

Исходный образ: `.cache/pvz-image.bin` (SHA-256
`27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea`).
Поведение, адреса и ABI сверяются по Xbox-коду и карте имён T24 (`docs/native-port/data/xbox-names.csv`,
`docs/native-port/data/xbox-name-hints.csv`, `docs/native-port/data/xbox-function-classes.csv`),
а не переносятся из Android или PC. Сам нативный аудио-бэкенд в T28 не пишется.

## 1. Архитектура аудио Xbox и источники звука

**Проверено по `.cache/pvz-image.bin` и `generated/default/`:** на Xbox 360 весь игровой звук
(SFX и музыка) проходит через статически слинкованный **FMOD Ex (FMOD 4)** (`middleware`,
строки `c:\anthill_builds\fmod4\src\...` по `0x8204B3C8..0x8204E77F`), который выводит микс через
`fmod_output_xenon.cpp` (`0x824299B0..0x8242BCC0`) в **XAudio2** и далее в ядровые импорты
XAudio Render Driver Client. Вступительный ролик WMV использует **XMedia2** поверх того же
экземпляра `IXAudio2*`.

Три источника звука в игре:

1. **SFX (`LawnApp::PlayFoley`, `LawnApp::PlaySample` → `Sexy::FModSoundManager` / `Sexy::FModSoundInstance`)**
   - `LawnApp::PlayFoley(FoleyType)` (`0x821A8258`, T24 `medium`) и `LawnApp::PlaySample` (`0x821ABDE8`,
     хук в `src/mouse_bridge.cpp`) передают управление в `SexyAppBase::PlaySample` (`0x82477418`) и
     далее в `Sexy::FModSoundManager` (vtable `0x82071A5C`, 19 функций в `0x8254A2E0..0x8254ACD8`) и
     `Sexy::FModSoundInstance` (vtable `0x82081EC4`, 16 функций в `0x82592A50..0x82593148`).
   - Загрузка ресурсов: `Sexy::ResourceManager::GetSoundThrow` (`0x824BFD18`, T24 `medium`) и
     `DoLoadSound` (`0x824BF438`, `0x824C2B08`).
   - Аппаратное декодирование XMA2: `fmod_codec_xma.cpp` (`0x823FBFB8`, `0x823FCEB8`) вызывает
     `0x82655DD0` (`__imp__XMACreateContext`) и `0x82655E98` (`__imp__XMAReleaseContext`).

2. **Динамическая музыка (`Music` → `Sexy::FModMusicInterface` + прямые вызовы FMOD)**
   - Основной интерфейс: `Sexy::FModMusicInterface` (vtable `0x820775CC`, 18 функций в
     `0x824E5250`, `0x82557E78..0x82559C10`), включая `IsPlaying` (`0x82558978`), `PlayMusic`
     (`0x82558BB0`), `StopMusic` (`0x82558288`), `PauseMusic` (`0x82558598`), `ResumeMusic`
     (`0x82558418`), `FadeOut` (`0x82558668`), `SetSongVolume` (`0x82557F50`), `SetVolume` (`0x82557FE8`).
   - Управление громкостью и восстановление канала: `SexyAppBase::SetMusicVolume` (`0x82477730` /
     `0x82477778`), `Music::PlayMusic` (`0x821C7E10`), `src/audio_fixes.cpp` (хук `sub_82199968`).
   - `Music::PlayMusic` (`0x821C7E10`) также вызывает `0x822DABE0` (проверка фоновой музыки Xbox
     Dashboard через XMP).
   - **Важный обход интерфейса в `game`:** функции `0x821C7638` и `0x821C81F0` (в T11 `0x821C81F0`
     ошибочно отнесена к `GridItem`, фактически относится к `Music`) вызывают обёртки FMOD
     `0x823B7A20` и `0x823B7AD0` напрямую, минуя `Sexy::FModMusicInterface`, для управления
     слоями/каналами XM (drums/hihats/horde).
   - Финальная песня: `0x821C7B30` ссылается на `sounds/ZombiesOnYourLawn.ogg` (`0x820C485C`) и
     `sounds/ZombiesOnYourLawn_jp.ogg` (`0x820C487C`).

3. **Звук вступительного ролика WMV (`PopCap_Logo_MedQual_720p.wmv`)**
   - `0x8219FB78` (инициализация дисплея и видео в `LawnApp`, адрес `0x8219FC58` ссылается на
     `game:\PopCap_Logo_MedQual_720p.wmv` по `0x820BEB20`) создаёт плеер через `0x822DB228`
     (`XMedia2CreateXmvPlayer`, `r3=IDirect3DDevice9*`, `r4=IXAudio2*`,
     `r5=XMEDIA_XMV_CREATE_PARAMETERS*`, `r6=IXMedia2XmvPlayer**`), а затем вызывает `0x822DAC68`,
     `0x822DAC58` (хук пропуска в `src/startup_video.cpp`) и `0x822DAC48`.
   - Общий экземпляр `IXAudio2*` создаётся в `0x824E50C0` через `0x8261ADB0` (`XAudio2Create`) и
     разделяется между FMOD Ex и XMedia2.

## 2. Выбор оптимального уровня шва

Сравнение двух границ:

| Критерий | Низкий шов: XDK / XAudio2 / XMA (`0x82618EF8..0x82655E98`) | Высокий шов: `Sexy::SoundManager` / `MusicInterface` + `Music` + `XMedia2` |
|---|---|---|
| Зависимость от FMOD Ex (PPC middleware) | Остаётся ~480 КБ PPC-кода FMOD Ex (`0x823B7520..0x8242C1A0`) и его потоков | Полностью убирает FMOD Ex из исполнения гостя |
| Аппаратный XMA2-декодер | Требует эмуляции `XMACreateContext` / `XMAReleaseContext` | Позволяет декодировать или заранее конвертировать `.xma` на хосте |
| Наблюдаемость и детерминизм | Видны только смешанные 1536-сэмпловые PCM-кадры на `XAudioSubmitRenderDriverFrame` | Видна точная трасса команд (`Play`, `Stop`, `AdjustPitch`, `PlayMusic`, `FadeOut`, слои XM) |
| Изоляция багов | Сохраняет баги управления каналами FMOD (`src/audio_fixes.cpp`) | Заменяет менеджмент каналов чистым хост-кодом |
| WMV-аудио | Обрабатывается внутри XMedia2 → XAudio2 | Требует отдельной обработки `XMedia2CreateXmvPlayer` (`0x822DB228`) или декодера WMV/WMA |

**Вывод:** оптимальным целевым швом нативного порта является **уровень `Sexy::FModSoundManager` /
`Sexy::FModSoundInstance` / `Sexy::FModMusicInterface`** плюс **два прямых вызова `Music → FMOD`
(`0x821C7638`, `0x821C81F0`)** и **отдельная граница WMV (`0x822DB228..0x822DAC48`)**.
При этом на переходном этапе встроенный `rex::audio::sdl::SDLAudioSystem` уже обеспечивает вывод
незаменённого гостевого XAudio-потока через `__imp__XAudioSubmitRenderDriverFrame`
(`src/audio_diagnostics.cpp`).

## 3. Доказательство полноты

Статический анализатор `scripts/analyze_audio_seam.py --check` сканирует все 11 009 функций
областей `game` и `sexy` (`docs/native-port/data/xbox-function-classes.csv`) в образе
`.cache/pvz-image.bin` и декодирует все прямые `b`/`bl` и условные переходы (включая tail calls) в:

- FMOD Ex (`0x823B7500..0x8242FFFF`);
- XDK XAudio2 / XMA (`0x82618000..0x8261CFFF`, `0x82634000..0x82634FFF`, `0x82655D00..0x826569FF`);
- XMedia2 / WMV и XMP (`0x822DB228`, `0x822DAC68`, `0x822DAC58`, `0x822DAC48`, `0x822DABE0`).

Результат проверки: **80** строк в [audio-seam.csv](data/audio-seam.csv), **54** прямых перехода из
`game`/`sexy` (`fmod-ex`: 48, `xdk-xaudio-xma`: 1 в `0x824E50C0 -> 0x8261ADB0`, `xmedia-wmv`: 5),
**`uncovered_count == 0`**, `csv_errors == []`.

Ограничения статического доказательства: косвенные вызовы через vtable (`SoundManager*`,
`SoundInstance*`, `MusicInterface*`, `IXAudio2*`, `IXMedia2XmvPlayer*`) закрыты включением самих
реализаций vtable в `audio-seam.csv`.

## 4. Форматы аудио-ассетов

По данным T09 (`docs/native-port/assets.md`, повторно сопоставленным со строками Xbox-образа и
проверкой `assets/en.pak` и `assets/PopCap_Logo_MedQual_720p.wmv` в текущей сессии):

| Источник | Кол-во | Формат / параметры | Где декодируется на Xbox | Нужен ли XMA2-декодер на хосте |
|---|---:|---|---|---|
| `main.pak:sounds/*.xma` | 195 | RIFF/WAVE XMA2 (`wFormatTag=0x166`, fmt 52 байта): 189×44100, 2×48000, 2×22050, 1×11025, 1×8000 Hz; 42 mono, 153 stereo | Аппаратный XMA-декодер через `fmod_codec_xma.cpp` → `XMACreateContext`/`XMAReleaseContext` | **Да**, если читать оригинальный Xbox `.pak` напрямую без предварительной конвертации в PCM/OGG |
| `main.pak:sounds/*.xm` | 3 | FastTracker XM 1.04: `mainmusic.xm` (20 778 068 Б, 236 orders, 200 patterns, 82 instruments), `mainmusic_drums.xm` (4 101 796 Б, 16/16/11), `mainmusic_hihats.xm` (600 798 Б, 236/200/56) | CPU в FMOD Ex (`fmod_codec_xm.cpp`, `0x8240DC98`, `0x8240E4B0`) | Нет (нужен XM-плеер с управлением order/channel) |
| `main.pak:sounds/*.ogg` | 2 | Ogg/Vorbis: `zombiesonyourlawn.ogg` (1 612 125 Б), `zombiesonyourlawn_jp.ogg` (3 065 020 Б) | CPU в FMOD Ex (`fmod_codec_oggvorbis.cpp`, `0x82417490..0x82417AA8`) | Нет (нужен Vorbis-декодер) |
| `assets/PopCap_Logo_MedQual_720p.wmv` | 1 | ASF-контейнер (8 445 545 Б): аудиопоток #1 — **WMA v2 (`0x0161`)**, 44100 Hz, 2 канала, 16 бит, `avgBps=8003`, `blockAlign=2973`; видеопоток #2 — 1280×720 VC-1 | `XMedia2CreateXmvPlayer` (`0x822DB228`) → XAudio2 | Нет (нужен WMA v2 декодер или перекодированный/пропускаемый интро-ролик) |
| `en.pak` | 21 | Аудио-файлов нет (только `.ptx`, `.txt`, `.xml`) | — | — |

## 5. Сравнение вариантов аудио-бэкенда на хосте (Windows + Linux)

Сравнение проверено по заголовкам `tools/rexglue-sdk/win-amd64/include/rex/audio/*.h`,
`rexglue-sdk-main/src/audio/CMakeLists.txt` и `rexglue-sdk-main/LICENSE`:

| Вариант | Лицензия | Поддержка Win + Linux | Зависимости и стоимость интеграции | XMA2 / миксинг / pitch / pan | Риски |
|---|---|---|---|---|---|
| **(а) `rex::audio::sdl::SDLAudioSystem`** (встроен в ReXGlue SDK) | **BSD-3-Clause** (`rexglue-sdk-main/LICENSE`) | Да (через `SDL3::SDL3`) | Нулевая (уже слинкован, работает через `XAudioSubmitRenderDriverFrame`) | `XmaDecoder` есть в SDK (через `libavcodec`), но миксинг/pitch/pan остаются в гостевом FMOD | Не заменяет FMOD Ex; нет командного шва на уровне `SoundManager`/`Music` |
| **(б) `miniaudio`** (один заголовок `miniaudio.h`) | **MIT-0 / Unlicense** | Да (WASAPI; PulseAudio/PipeWire/ALSA) | Низкая (1 заголовок, без системных библиотек), но нужен свой код декодеров XM/OGG/XMA2 | Встроенный миксер, `pitch`, `pan`, `volume`; XMA2 требует внешней конвертации или `libavcodec` | Дублирует аудио-слой `SDL3`, уже присутствующий в SDK |
| **(в) `SDL3` audio (`SDL_AudioStream`)** | **zlib** (уже в `rexaudio` через `PUBLIC rexcore SDL3::SDL3`) | Да (WASAPI; PipeWire/PulseAudio/ALSA) | Минимальная (не добавляет новых зависимостей в `CMakeLists.txt`) | `SDL_AudioStream` даёт ресемплинг, gain, pitch (`FrequencyRatio`); для XM/OGG/XMA2/WMA нужны декодеры (`libopenmpt`/MIT XM, `stb_vorbis`, пред-декод или `libavcodec`) | Требует аккуратного миксинга `pan` и синхронизации XM-слоёв поверх `SDL_AudioStream` |

**Рекомендация для решения владельца:** для нативной замены шва `Sexy::SoundManager`/`MusicInterface`
оптимален вариант **(в) `SDL3` audio (`SDL_AudioStream`)** (нулевые новые системные зависимости,
лицензия zlib, единый стек с ReXGlue SDK), либо **(б) `miniaudio`** при желании полностью
отвязаться от SDL3 в игровом аудио-слое; при этом **(а) `rex::audio::sdl::SDLAudioSystem`**
остаётся активным для незаменённых путей.

## 6. План доказуемости следующей задачи (нативный аудио-бэкенд)

1. **Детерминированная трасса команд шва:** по аналогии с `render_seam_trace.cpp` (T21) добавить
   запись JSONL-команд на уровне `FModSoundManager` / `FModSoundInstance` / `FModMusicInterface` /
   `Music` (`LoadSound`, `Play`, `Stop`, `SetVolume`, `SetPan`, `AdjustPitch`, `PlayMusic`,
   `FadeIn`, `FadeOut`, `SetLayerVolume`) и сравнивать трассы на шаговых реплеях.
2. **Реплеи регрессии:** `tests/replays/audio_settings.csv` (проверка ненулевого RMS через
   `pvz_audio_trace` и восстановления музыки меню), `tests/replays/audio_settings_zero.csv`
   (нулевой звук при нулевой громкости), `tests/replays/adventure_entry.csv` и
   `tests/replays/menu_panels.csv` (переключение сцен и SFX).
3. **Аудит обходов на запуске:** runtime-счётчик входов XDK (`XAudioSubmitRenderDriverFrame`,
   `XMACreateContext`, `XMedia2CreateXmvPlayer`) вне стека нативного шва — аналог `--check-audit`
   из T21.

## 7. Реализация шва и верификация T30

В задаче T30 выбранный командный шов (`Sexy::FModSoundManager`, `Sexy::FModSoundInstance`,
`Sexy::FModMusicInterface`, `0x821C7638`, `0x821C81F0`, `0x824E50C0` и граница WMV
`0x822DB228`/`0x822DAC58`/`0x822DAC48`) реализован в `src/audio/`.
По умолчанию включён `--pvz_native_audio=true`. Для запуска оригинального FMOD
нужен `--pvz_native_audio=false` без принудительного включения через `PVZ_NATIVE_AUDIO=1`.

- **Stage A (трасса и аудит):** `src/audio/audio_seam.cpp` пишет детерминированный JSONL через
  `--pvz_audio_seam_trace=<file>` (+ `--pvz_audio_seam_max_step=<N>`) с шаговыми метками и
  учётом потоков (`LoadingThread` при `step=0`), а `--pvz_audio_audit=true` выводит счётчики
  `PvZ AudioSeam Audit` (`seam_calls`, `fmod_bypass`, `xaudio_submit`, `xma_create`, `wmv_*`).
- **Stage B (нативный SDL3-бэкенд):**
  - `src/audio/xma_decoder.cpp` — парсер RIFF/WAVE (`0x0166` XMA2, `0x0165` XMA1, `0x0001` PCM)
    с декодированием через `rex::audio::XmaContext` из ReXGlue SDK без правки SDK.
  - `src/audio/xm_decoder.cpp` — чистая реализация парсера и 48 кГц микшера FastTracker II XM
    (1.04) с поддержкой per-channel gain (`0x821C7638`) и `GetOrder`/`SetOrder` (`0x821C81F0`).
  - `src/audio/ogg_decoder.cpp` — чистая реализация декодера Ogg Vorbis I без сторонних
    GPL/LGPL-зависимостей (`N/4`-FFT IMDCT).
  - `src/audio/sdl_mixer.cpp` — потокобезопасный микшер `MixerCore` (32 SFX-голоса, громкость,
    панорама, `pitch`, зацикливание, музыкальные треки + fade) на `SDL_AudioStream` (`48000 Hz`,
    stereo `f32`). При активном `--pvz_native_audio=true` вызовы инициализации/потоков FMOD Ex
    (`0x823B7520..0x823B7AD0`) глушатся во избежание параллельного воспроизведения и эха.
- **Уточнённые ABI в ходе T30:**
  - `PakInterface::GetFilePtr` (`0x824B2D20`) использует глобальный указатель `0x828A3498`.
  - В `FModSoundManager` (vtable `0x82071A5C`) слоты 7, 8, 10 (`0x8261DF00`) являются no-op заглушками;
    `0x824E50C0` создаёт мастеринг-голос XAudio2 до `FMOD::System_Create` (`0x823B7520`).
  - Обычно нативный проигрыватель возвращает `row` в старших 16 битах и `order` в младших.
    С [0.8.1](reports/0.8.1-replays.md) при воспроизведении ночной темы обработчик усиления
    (`0x821C81F0`, адрес возврата `0x821C826C`) получает только номер позиции с упреждением
    на 375 мс по шкале XM. Текущий звук и позиция для анимаций при этом не сдвигаются.
    `sub_82558668` (`FadeIn`), `sub_825587E0` (`FadeOut`) и `sub_82557F50` проверены по генерату.
- **Fallback для вступительного WMV (`PopCap_Logo_MedQual_720p.wmv`):**
  декодирование и аудио-вывод интро остаются на встроенной связке XMedia2 → `SDLAudioSystem`
  (через `XAudioSubmitRenderDriverFrame` во время `WmvStart..WmvStop`). В окне проигрывания
  ролика (`--pvz_skip_intro=false`) нативный `SDL_AudioStream` выводит тишину (`rms=0.000000`),
  а после `WmvStop ("ended")` музыка и SFX меню сразу стартуют через нативный SDL3-бэкенд без наложения.

