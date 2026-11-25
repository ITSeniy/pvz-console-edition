# T33. Vulkan-бэкенд (`src/render/vulkan_backend.cpp`): SPIR-V пайплайны `OnDraw` и паритет с D3D12

**Этап:** границы платформы · **Зависит от:** T27 (принята и влита в `master`) · **Объём:** большой · **Меняет поведение игры:** только Vulkan-бэкенд (`#ifndef _WIN32` / Linux) · **Можно параллельно:** с T32, T34

## Цель

Довести `src/render/vulkan_backend.cpp` до полного функционального паритета с
`src/render/d3d12_backend.cpp`, чтобы нативный рендер (`--pvz_native_render=true`, включая
произвольное разрешение/масштаб из T27 и WMV-интро из T26) реально рисовал кадры на Linux
через Vulkan, а не только компилировался с каркасом `Clear`/`Resolve`/`RefreshGuestOutput`.

## Что сделать

1. **Полный каталог 18 шейдеров + Present PWL LUT в SPIR-V (`src/render/vulkan_shaders.h`):**
   - Реализовать GLSL 450 (или HLSL → SPIR-V) эквиваленты всех 18 шейдеров из
     `src/render/d3d12_shaders.h` (`vs0`, `vs1`, `bink_vs`, `ps0..ps12`, `bink_ps0`,
     `bink_ps1`) и прохода Display Gamma PWL LUT (`present_vs`/`present_ps`) с одинаковой
     раскладкой `DrawUniforms` (1280 Б, `src/render/xenos_common.h`) и вершин `ExpandedVertex`.
   - Скомпилировать их в встраиваемые массивы `uint32_t[]` SPIR-V (`src/render/vulkan_shaders.h`)
     воспроизводимым скриптом (например, `scripts/compile_vulkan_shaders.py`, с проверкой
     SHA-256 и инструкцией пересборки через `glslc`/`dxc`, без обязательной зависимости от
     компилятора шейдеров во время обычной `cmake`/`build-linux.bat`).
   - Проверить валидность всех 20 SPIR-V модулей (magic `0x07230203`, header, отсутствуют
     пустые/битые модули) в `tests/native_render_test.cpp`.

2. **Реализация `OnDraw` и кэшей в `src/render/vulkan_backend.cpp`:**
   - Кэш `VkPipeline` по ключу `(vs, ps, blend_state, depth_state, color_format, has_depth)`
     (все режимы смешивания из `xenos_common.h`, включая обычный и аддитивный, без утечек).
   - Кэш `VkSampler` по параметрам фильтрации и `AddressU`/`AddressV` (`CLAMP`/`WRAP` для
     `PoolEffect` и Zombiquarium).
   - Загрузка аппаратных текстур (`VK_FORMAT_BC1_RGBA_UNORM_BLOCK`, `BC2`, `BC3`,
     `R8G8B8A8_UNORM`, `R8_UNORM` для планарных Y/U/V WMV и атласов шрифтов) с корректным
     `VkComponentMapping` (из `xenos_common.h`) и мипами.
   - Динамический ring-буфер вершин и uniform-буферов (1280 Б `DrawUniforms` + 20-байтные
     XMV и 32-байтные Sexy вершины через `ExpandVerticesToTriangleList`).
   - Корректные image layout transitions (`COLOR_ATTACHMENT_OPTIMAL` ↔ `SHADER_READ_ONLY_OPTIMAL`
     ↔ `TRANSFER_SRC_OPTIMAL`), `viewport` и `scissor` с учётом `TargetViewport` из T27
     (16:9 letterbox/pillarbox, `IsMainScreenRt` vs offscreen `rt/N`), `OnPresent` с PWL LUT
     и передачей результата в `VulkanPresenter::RefreshGuestOutput`.
   - Корректное освобождение всех Vulkan-объектов в `Shutdown()` (после `vkDeviceWaitIdle`).

3. **Проверки и переносимость:**
   - Строго без `<Windows.h>` и D3D12-заголовков; `.\build-linux.bat` должна компилироваться
     и линковаться без ошибок и предупреждений.
   - `.\build.bat` и `cmd /c "build.bat test < NUL"` на Windows не должны сломаться; расширить
     `tests/native_render_test.cpp` тестами SPIR-V модулей и ключей пайплайнов.
   - Если на машине доступен WSL2 / Linux с Vulkan (например, Lavapipe / Mesa), выполнить
     пробный рендер кадра и описать результат; если нет — честно указать в разделе 6 отчёта и
     приложить точную команду проверки на Linux-машине.

## Входы и ограничения

- Работать в отдельном `git worktree` от текущего `master` (`93abc89`).
- Не править SDK, `tools/linux-sysroot/`, `generated/`, `assets/`, `src/render/d3d12_*`.
- Не копировать код из GPL/LGPL-проектов.
- Не коммитить, не пушить и не удалять worktree с junction-ссылками.

## Результат

- `src/render/vulkan_shaders.h` (и исходники шейдеров + воспроизводимый скрипт компиляции);
- обновлённый `src/render/vulkan_backend.cpp` / `.h`;
- расширенные тесты в `tests/native_render_test.cpp`;
- `docs/native-port/render-seam.md` — статус Vulkan-бэкенда;
- `docs/native-port/reports/T33.md` (все 7 разделов по `agent-guide.md`).

## Критерии приёмки

- [ ] Все 18 шейдеров каталога T21b + Present PWL LUT скомпилированы в валидный SPIR-V и
      встроены в `src/render/vulkan_shaders.h` (проверяется тестом в `native_render_test`).
- [ ] `VulkanBackend::OnDraw` полностью реализован (пайплайны, дескрипторы, сэмплеры, BC1–3 +
      swizzle + YUV `R8`, viewport/scissor T27, `rt/N` + `Resolve`, Present PWL, чистый
      `Shutdown`).
- [ ] `.\build-linux.bat` компилируется и линкуется без ошибок; `src/render/vulkan_*` не
      содержит Win32/D3D12-зависимостей.
- [ ] `.\build.bat` и `cmd /c "build.bat test < NUL"` проходят полностью без регрессий.

## Вне рамок

Изменение `d3d12_backend.cpp`; включение `--pvz_native_render=true` по умолчанию; правка SDK.

## Важно про рабочие деревья

Worktree содержат junction-ссылки на основную папку. Не удалять их рекурсивно и не
вызывать `git worktree remove` — см. `agent-guide.md`.
