# T30. Нативный аудио-слой (`SDL3` audio): трасса команд и пилот под флагом

**Этап:** границы платформы · **Зависит от:** T28 (принята и влита в `master`) · **Объём:** большой · **Меняет поведение игры:** только под флагом · **Можно параллельно:** с T26, T31

## Цель

Заменить гостевую аудио-подсистему Xbox (`FMOD Ex` + XDK XAudio2/XMA) нативным
переносимым аудио-слоем в `src/audio/` поверх **`SDL3` audio (`SDL_AudioStream`)** под
флагом `--pvz_native_audio=true` (выключен по умолчанию), сохранив точное поведение SFX,
динамической музыки (слои XM) и регуляторов громкости/паузы на Windows и Linux.

**Решения владельца (25.11.2026):**
- **Уровень шва:** `Sexy::FModSoundManager` / `Sexy::FModSoundInstance` /
  `Sexy::FModMusicInterface` + два прямых вызова `Music → FMOD` (`0x821C7638`, `0x821C81F0`)
  и отдельная обработка звука WMV (`0x822DB228..0x822DAC48`).
- **Хост-бэкенд:** **`SDL3` audio (`SDL_AudioStream`)** — уже слинкован в SDK (`rexaudio`
  зависит от `SDL3::SDL3`), без новых системных зависимостей, лицензия zlib.

Исходные данные — [docs/native-port/audio-seam.md](../audio-seam.md) и
[docs/native-port/data/audio-seam.csv](../data/audio-seam.csv).

## Порядок работы

Работа идёт в два этапа (можно выполнить в одной ветке с промежуточной проверкой Этапа А
или остановиться после Этапа А при выявлении блокеров по декодерам XMA2/XM).

### Этап А. Трасса аудио-шва и декодеры (диагностика)

1. **Трасса команд шва** (`--pvz_audio_seam_trace=<file>`):
   - Записывать в JSONL детерминированные команды на входе шва (`LoadSound`, `Play`, `Stop`,
     `SetVolume`, `SetPan`, `AdjustPitch`, `PlayMusic`, `FadeIn`, `FadeOut`, `SetLayerVolume`,
     WMV start/stop) с привязкой к логическому шагу.
   - Два прогона одного шагового реплея (`audio_settings.csv`, `adventure_entry.csv`,
     `menu_panels.csv`) должны давать побайтно одинаковую трассу команд.
   - Добавить runtime-аудит обходов: счётчик вызовов XDK (`XAudioSubmitRenderDriverFrame`,
     `XMACreateContext`, `XMedia2CreateXmvPlayer`) вне стека шва.
2. **Декодеры ассетов** (для 195 `.xma`, 3 `.xm`, 2 `.ogg` из `main.pak` и WMA v2 из WMV):
   - Проверить переиспользование `rex::audio::XmaDecoder` из SDK (если публично доступен)
     либо чистый декодер совместимой лицензии (MIT/BSD/zlib/Unlicense; без GPL/LGPL).
   - Покрыть декодирование и миксинг (`volume`, `pan`, `pitch`, `loop`, слои `mainmusic.xm`
     + `mainmusic_drums.xm` + `mainmusic_hihats.xm`) переносимыми модульными тестами в `tests/`.

### Этап Б. Живой нативный звук под `--pvz_native_audio=true`

1. Реализовать `src/audio/` поверх `SDL_AudioStream` (Windows + Linux):
   - воспроизведение всех 195 SFX (`PlaySample` / `PlayFoley`) с `volume`, `pan`, `pitch`,
     `loop`, `stop`, лимитом голосов и корректной паузой/сворачиванием;
   - воспроизведение музыки: `mainmusic*.xm` (включая динамические слои барабанов/хэтов и
     кроссфейды `0x821C7638`, `0x821C81F0`) и OGG (`zombiesonyourlawn*.ogg`);
   - звук вступительного ролика `PopCap_Logo_MedQual_720p.wmv` (либо штатный fallback через
     `SDLAudioSystem` на время интро, если WMA v2 декодер выносится отдельно — явно указать
     в отчёте).
2. При `--pvz_native_audio=true` гостевой FMOD Ex не должен запускать параллельное
   воспроизведение (не должно быть двойного звука/эха).
3. Без флага `--pvz_native_audio=true` существующие `src/audio_fixes.cpp` и
   `src/audio_diagnostics.cpp` работают в точности как прежде.

## Входы и ограничения

- Работать в отдельном `git worktree` от текущего `master` (`3d9594e`).
- Не править SDK, `generated/`, `assets/`, `src/render/*`.
- Переносимый код без `Windows.h`; `.\build-linux.bat` должна собираться и линковаться.
- Не копировать код из GPL/LGPL-проектов (PvZ-Portable, PvZ TV Touch, GPL-версии FFmpeg).
- Новые флаги выключены по умолчанию.
- Не коммитить, не пушить и не удалять worktree с junction-ссылками.

## Результат

- новые файлы в `src/audio/` (трасса шва, декодеры, `SDL_AudioStream` микшер, хуки шва);
- `CMakeLists.txt` и модульный тест `tests/native_audio_test.cpp`;
- обновления в `docs/native-port/audio-seam.md` (уточнённые ABI/контракты декодеров);
- `docs/native-port/reports/T30.md` (все 7 разделов по `agent-guide.md`).

## Критерии приёмки

- [ ] `--pvz_audio_seam_trace` даёт побайтно одинаковую трассу на двух прогонах
      `audio_settings.csv`, `adventure_entry.csv` и `menu_panels.csv`.
- [ ] С `--pvz_native_audio=true` проходят `audio_settings.csv` (ненулевой выходной сигнал,
      регулировка громкости и восстановление музыки меню) и `audio_settings_zero.csv`
      (тишина при нулевой громкости), без двойного звука с FMOD.
- [ ] Регрессии T12: **276/276** без флага и **276/276** с `--pvz_native_audio=true`.
- [ ] `.\build.bat`, `cmd /c "build.bat test < NUL"` (включая `native_audio_test`) и
      `.\build-linux.bat` проходят без ошибок.
- [ ] `python -I scripts/analyze_audio_seam.py --check` продолжает проходить с `uncovered=0`.

## Вне рамок

Включение `--pvz_native_audio=true` по умолчанию; удаление `rexaudio` из SDK; правка рендера
или файлового слоя.

## Важно про рабочие деревья

Worktree содержат junction-ссылки на основную папку. Не удалять их рекурсивно и не
вызывать `git worktree remove` — см. `agent-guide.md`.
