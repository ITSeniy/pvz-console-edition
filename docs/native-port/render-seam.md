# Шов рендера Xbox: T21 / T21b

Исходный образ: SHA-256
`27e8e044a0b7e232ce43e1de2cf06b377040f3d24e67a86047b337bb46d257ea`.
Поведение и ABI сверяются с Xbox, не переносятся из Android/PC.
Текущая реализация — диагностический регистратор самодостаточного потока команд (schema 4,
`replayable:true`) и автономный оффлайн-проигрыватель (`tools/render_seam_player.cpp`).
Реальное окно T23 выполняется отдельным этапом: принято решение строить **собственный тонкий слой
D3D12 + Vulkan поверх провайдеров SDK без правки самого SDK**.

## Граница и доказательство полноты

В [render-seam.csv](data/render-seam.csv) 84 строки: 70 входов шва и
14 адаптеров/операций CPU. У каждой строки есть Xbox-адрес, роль, аргументы,
уровень достоверности, диапазон тела, прямые вызывающие и незакрытые вопросы.
`verified` означает проверенную часть контракта по Xbox; `partial-xbox` —
проверенные признаки вместе с явным списком неизвестного в `unknown`.
Наличие имени класса в T11 само по себе не повышает достоверность ABI.

Шов состоит из D3D-операций Sexy, операций ресурсов и прямой записи состояния
бассейна. Нижний уровень `826156D0` позволяет получить уже преобразованные
вершины после разбиения по текстурам и клипа. Это существенно для Tod/Reanimation:
перехват только `Graphics::DrawImage` пропускает основную отрисовку.

Основные семейства:

| Адреса | Роль |
|---|---|
| `8249F9E0`, `824A03F0`, `824A2990`, `824A33B8` | Инициализация, draw mode, завершение сцены, освобождение |
| `824A0600`, `824A0960`, `824A0D50`, `824A0FF8`, `824A1228` | Примитивы, resolve, прямоугольники |
| `824A1520`, `824A17F8`, `824A1EB0`, `824A21C8` | Эмиссия, клип, пакеты текстурированных вершин |
| `824A2A80`, `824A2C58`, `824A2EA8` | Заполненные примитивы/полигоны |
| `824A3EF0`…`824A4E48` | Матрица, float/int blit, stretch, mirror, rotation, triangles |
| `824C7618`…`824D3118` | Жизненный цикл, блокировки и перенос пикселей DDImage |
| `824DD9B0`…`824DE320` | Второй pipeline, Canvas/отрисовка в изображение |
| `824E55B0`, `824E56F0`, `824E5E40` | Display: освобождение, present, создание устройства |
| `82480430`, `824BEE48`, `824BF168` | PTX и изменения пикселей ресурсов |
| `821DA128` | PoolEffect, включая inline sampler state |

Статический анализ: `python -I scripts/analyze_render_seam.py --check`.
Он читает образ и размеры **всех** функций из T11, декодирует прямые `b/bl`
и условные прямые ветвления, включая tail calls. Неизвестные VMX128-инструкции
не обрывают обход. Консервативно просматривается весь диапазон функции;
непосредственные данные внутри диапазона могут дать лишнюю ветвь, но не
исчезновение реальной ветви.

Кандидаты XDK: `822AD2B0 <= address < 822C9CA0`, обёртка draw `826156D0`,
XG-обёртки `82617A38..82617CB8`. Первый диапазон выбран по коду функций
устройства/ресурсов: это не вся область `xbox-platform`. С `822C9CA0`
начинаются системные XAM-обёртки через `82759B3C`. `82617A38` — обёртка
запроса описания текстуры; её нельзя считать созданием ресурса.

Важные поправки к использованию T11:

* `822AD2B0`…`822AFFFF` помечены там как `game`, но содержат XDK setters.
  Их внутренние вызовы исключены из множества внешних игровых вызывающих.
* `8247DE10`, `8249FE18`, `824A31F0`, `824A3298` помечены как middleware,
  хотя содержат нужные операции загрузки/поверхностей. Они также включены.

В фиксированном образе найдены 222 прямые ветви из `game/sexy` и 232 с
учётом указанных дополнительных диапазонов. За пределами CSV — ноль.
`--check` также сверяет CSV с реальными макросами `SEAM`/`XDK` в C++, проверяет
уникальность адресов, существование функций, хеш образа и наличие явных
неизвестных у неполного ABI. Таблица не строится заново при `--check`.

Это доказательство **прямых** вызовов относительно выбранного множества XDK.
Оно не доказывает отсутствие другого неизвестного XDK entry, косвенного вызова
или inline записи устройства. PoolEffect — пример последнего.

Независимая проверка на запуске считает входы шва и XDK. Стек шва и глубина
вложенных XDK-вызовов локальны потоку; счётчики общие под mutex. Внешний
XDK-вход без стека шва записывается вместе с LR, без ограничения числа разных LR.
Внутренний XDK→XDK вызов не объявляется отдельным обходом. Счётчики включают
загрузку и невыбранные перерисовки, поэтому живут в отдельном `.audit.json`.
Для разбора: `--check-audit <файл>`; ненулевой код при найденных обходах.

## ABI и данные

Полные строки ABI и оставшиеся пробелы — в CSV. Ниже контракты, особенно
важные для продолжения T23. Указатели гостя 32-битные, память big endian.
Значения float/double нельзя читать как little-endian host-структуру.

### Матрица и треугольники

`824A3FB8`: `r3=D3DInterface*`, `r4=Image*`, `r5=clip Rect*`,
`r6=Color*`, `r7=mode`, `r8=source Rect*`, `r9=Matrix3x3*`,
`f1/f2=translation`; входной byte `sp+67` участвует в выборе ветви.
Семантика всех дополнительных bool не установлена.
Матрица — девять BE float, Rect — четыре BE s32, Color — четыре BE s32 R/G/B/A.

`824A45C0`: `r3=D3DInterface*`, `r4=vertices*`, `r5=triangleCount`,
`r6=Color*`, `r7=mode`, `r8=Image*`, `f1/f2=translation`,
byte `sp+57` — filter flag с неполностью установленной семантикой.
Далее `824A21C8` обрабатывает клип и разбиение.
Количество на входе — треугольники; у нижнего XDK draw — **вершины**.
`DDImage::BltTrianglesTex` (`824CB300`) передаёт r5 vertices → r4,
r6 count → r5, r8 Color → r6, r9 mode → r7, r4 Image → r8
(`824CB37C..3A0`). Нельзя механически перенести ABI матричного blit на triangles.

Нижний `826156D0` имеет проверенный контракт:
`r3=device*`, `r4=primitiveType`, `r5=vertexCount`, `r6=vertexData*`,
`r7=strideBytes`. `826156FC` вычисляет `count*stride`, `82615704`
копирует именно этот диапазон. Обычный путь использует stride 32;
вызовы с другим stride регистратор отвергает, а не угадывает размер.

У обычного emitted vertex float x/y/z/w находятся в `+0/+4/+8/+C`,
упакованный цвет в `+10`, float u/v в `+14/+18`, padding в `+1C`.
См. записи `824A0E48..0E6C`, `824A1C28..1C44` и соседние инструкции.
`824A0D64..0DB4` собирает цвет как `0xAARRGGBB`; в BE-памяти это A,R,G,B.
Это отличается от host `ImmediateVertex::color`: нужна явная конвертация.

Padding +1C не инициализируется в некоторых triangle batches: в первых записях
он давал разные хеши при одинаковых используемых атрибутах. Его не включает
в fetch декларация, построенная в `824E6394..6434`: FLOAT4 `001A23A6` по +0,
D3DCOLOR `00182886` по +10, FLOAT2 `002A23B9` по +14. `822B3F08` хранит три
12-байтных элемента с object+34; `822B3EF0` задаёт активный object в device+2ED8.
Регистратор на каждом draw проверяет эту декларацию и сохраняет 28 используемых
байтов вместе с нулевым padding. Иная декларация отвергается. Значения
координат, UV и цвета не округляются и не маскируются.

Типы примитивов передаются численно: наблюдаемые 4 — список треугольников,
5 — strip, 6 — прямоугольники. Разбор каждого редкого типа вне этих значений
не выполнен. Raw blob сохраняет точные слова, без округления float.

### Rotation, stretch и mirror

Пробел T08 по `8249C378` закрыт: `f3` передаётся в rotated Image slot без
конверсии в integer. Это **double rotation**, который `824A4CF0` сужает
инструкцией `frsp f1,f29` перед построением матрицы. `f1/f2` — x/y,
`f4/f5` — центр, `r10` — optional source Rect; при null строится полный Rect.

`824D0DD0` (stretch) и `824CFDB0` (mirror stretch) принимают:

| Регистр | Данные |
|---|---|
| r3 | destination DDImage* |
| r4 | source Image* |
| r5 | destination FRect*, четыре float |
| r6 | source Rect*, четыре s32 |
| r7 | clip Rect* |
| r8 | Color* |
| r9 | draw mode |
| r10 | fast-stretch flag |

Это видно по сохранению r5..r10 в прологе и вызовам `824D0ED0` /
`824CFEB0`: передача соответственно в `824A4BC0` / `824A4A78`.
Оба GPU-адаптера вычисляют масштаб из размеров `r5+8/+C` и `r6+8/+C`;
mirror меняет знак/смещение матрицы. Software fallback этих больших функций
пока не переведён в отдельную спецификацию пиксельного алгоритма.

### Graphics clip

`8249C4E0` проверяет Graphics byte `+4D`. При ненулевом значении
копирует `+50..5C` в текущий clip `+20..2C`; иначе получает размеры destination
и устанавливает `(0,0,width,height)`. Это не безусловная очистка до экрана.
`8249B478` отдельно копирует `+60..6C` в `+20..2C`.

В `82499FA8` указатели относятся к **GraphicsState**, то есть к Graphics+4.
Копирование сохраняет прежние saved-поля, а source current clip
`state+1C..28` записывает в destination `state+5C..68` (Graphics+60..6C).
Конструктор `8249F148` обнуляет saved-поля. Поэтому `+60..6C` — исходный
clip при копировании состояния; `+50..5C` — отдельный сохранённый предел.
Не установлены все места установки флага `+4D` и полный публичный контракт
включения этого предела. Это оставшийся пробел, а не предполагаемый clip stack.

### Blend, filter и состояние

`824A03F0` различает режимы 0/1/2/3/4. Коэффициенты blend проверены по Xbox:

| Mode | RGB source / destination | Действие над выходом pixel shader |
|---|---|---|
| 0, 3 | 6 / 7, `824A05A0..5B4` | `Cs*As + Cd*(1-As)` |
| 1, 4 | 6 / 1, `824A0574..588` | `Cs*As + Cd` |
| 2 | 6 / 7, `824A0498..4AC` | Те же blend factors, но дополнительные shader constants |

`822AD468` пишет source bits 0..4, `822AD4F8` destination bits 8..12
в cached word +2EF8, затем в RB_BLENDCONTROL +2938/+2958/+295C/+2960.
SDK `xenos.h:700..706` задаёт 1=one, 6=source alpha, 7=one-minus-source-alpha;
`registers.h:779..796` задаёт поля RGB/alpha и op.
Инициализация `8249FAE0..FB0C` включает separate alpha (`822AD6D8(1)`),
ставит alpha source/destination в 1 (`822AD5F8` / `822AD668`), alpha op 0=add
(`822AD588`). В измеренном потоке Versus наблюдаются слова `01010706`
и `01010106`: RGB op=0=add, alpha=`As+Ad`. Переполнение ограничивает формат target.

Это формулы над **выходом shader**, не доказательство эквивалентности всех пяти
режимов обычному умножению RGBA текстуры на vertex color. Режимы 2/3/4
имеют дополнительные shader/constant/filter ветви; их полный shader-контракт
остаётся неизвестным в CSV. Поток сохраняет фактическое состояние XDK.

В draw записываются sampler0, VS/PS float constants `device+780..277F`
и render-state range `device+2934..2963`. В texture-fetch words 1/5
удаляются адресные биты: содержимое текстуры задаётся отдельным ID и хешем.
Первый сырой прототип регистрировал также все вложенные entry/leave. Он показал
расхождение меню на шаге 40: разные ветви ленивой инициализации и `+2940`.
Сама геометрия и текстуры всех 5150 шагов совпали.

Итоговая форма пишет raster-операции и состояние при draw; вложенные setters
остаются в независимых счётчиках. `+2940` — формат depth surface:
`822B02EC..300` заполняет его при SetDepthStencilSurface. Когда
`RB_DEPTHCONTROL` (`+2934`) имеет нулевые stencil/z-enable/z-write bits 0..2,
поле не участвует в raster-операции и его слот в снимке равен нулю.
При включённой глубине значение сохраняется. Xbox `822AD9D8` меняет
z-enable bit 1 именно в +2934, `822ADA18` — z-write bit 2; обе операции
вызываются с нулём в `8249FBA0..FBB4`. Биты подтверждены
`rexglue-sdk/include/rex/graphics/registers.h:798..819`.
Это выбор используемых аргументов команды; сравнение файлов остаётся строгим,
без допусков и последующей нормализации трасс.

## PoolEffect: смысл +480 и +18

**Проверено по Xbox и раскладке fetch constant в SDK.**
Путь устройства: `Graphics.dest+70 → display+30 → interface+60`.
Установщик текстуры `822C78B0` строит адрес fetch constant как
`device + (samplerIndex+30)*18`. Для sampler0 это **device+480**.

В `821DA824` очищается поле bits 10..12 первого fetch word (clamp U),
в `821DA840` — bits 13..15 (clamp V). Нулевой код — repeat.
После третьего слоя каустики `821DA864/880` вставляют `1<<11` и `1<<14`:
то есть код 2 в каждом трёхбитном поле, **clamp-to-edge**, а не mirror.
Это устанавливает конкретное значение; прежний sampler word целиком не сохраняется.
Источники значений: `r20=1` в `821DA438`, masks/rotates в `821DA820..88C`;
`xenos.h:104..112`, `xenos.h:1185..1190`.

`ld/std device+18` с OR `0x80000000` помечает изменённый sampler fetch
для отправки GPU. `822C78B0` использует ту же dirty-маску при привязке sampler0.
Это dirty state, не дополнительный режим смешивания. Запись может происходить
inline, поэтому регистратор читает fetch state на draw.

## Текстуры и изменения CPU

Общая точка наблюдения — реальная привязка перед `826156D0`:
`device+31B0` содержит texture object для sampler0 (вычисление индекса в
`822C78BC..D4`, запись в `822C79C4`). У header слова fetch расположены
в `+1C..30`. `822C78DC..796C` переносит их в fetch constants устройства.
В частности, **width/height лежат в header+24**, а не в header+28.

Регистратор читает пиксели по **GPU-адресу**, который реально получает
выборка, берёт только используемые строки, удаляет padding, сохраняет blob и SHA-256.
Header хранит CPU (виртуальную) базу в fetch1 (`+20`). XDK SetTexture переводит
её в GPU-адрес в `822C78E4..793C`: `clrlwi r30,fetch1,3` плюс бит 12 от
`(fetch1 >> 20) + 0x200`, то есть `+0x1000` для кучи 4 КБ `0xE0000000..`.
Тот же перевод T22 применяет к writeback ring-буфера (`822B6098..60B4`).
До доработки 19.11.2026 регистратор брал `fetch1 & FFFFF000` без поправки.
Снимок был сдвинут на страницу назад: 4 КБ чужой кучи перед текстурой плюс
хвост pitch-строки, а последние 4 КБ текстуры не хешировались. Из-за этого
поток зависел от неинициализированной памяти (возврат приёмки, шрифты
3541×36 и 1703×23). Draw проверяет, что пересчитанная база совпадает
с fetch-константой устройства `device+484`; счётчики `texture_base_matches`/
`texture_base_mismatches` пишутся только в аудит. Header содержит
`"texture_base":"xdk-gpu-address-822C78E4"`.

Декодеры изображений пишут каждый пиксель width×height (проверено):
PNG `8247D7D0` блокирует текстуру `822C7520` (`8247DC2C`) и в цикле
`8247DC44..DC7C` вызывает `png_read_row` для каждой из height строк с шагом pitch;
GIF `8247E638` после блокировки (`8247EB6C`) декодирует `824EABA8(width, height, bits, pitch)`.
Измерение: заливка 0xA5 и 0x3C сразу после блокировки, проверка перед unlock
(`822C5B28` из `8247DCC8`/`8247EBB0`) — пересечение незаписанных пикселей внутри
width×height пусто у всех 13 загруженных в menu_panels текстур; не записан только
pitch-padding. Данные: `runtime-data/t21/probe-gpubase-fill-{a5,3c}`, исходник зонда
`runtime-data/t21/fill-probe/`.
Идентификатор — SHA-256 описания размеров/формата/endian/swizzle и SHA пикселей.
Guest pointer в ID не входит. Каждое использование сравнивает строки с прошлым
снимком `memcmp`; любое изменение пересчитывает SHA и даёт новую версию.
Кэш хеша не полагается на одни dirty-флаги игры. Повторное использование
адреса с тем же описанием и теми же пикселями корректно даёт тот же content ID.

Поддержаны все реально встречающиеся в PvZ форматы, detiling по схеме Xenos и mip chains:
linear и tiled **format 2** (`k_8`, атласы шрифтов), **format 6** (`k_8_8_8_8`, RGBA8 и tiled
EDRAM/Resolve поверхности), **format 18/19/20** (`k_DXT1/3/5`), а также вспомогательные
форматы 3/4/5/8/9/15/16/25 для автономного проигрывателя. Канал выбирает сохранённый
swizzle `(swizzle >> 1) & 0xFFF`, байты сохраняются с исходным endian и не перекодируются
с потерями.
Pitch из fetch0 — в пикселях /32 (`tiled` в тайлах 32×32, с упаковкой линейных 4×4-блоков по
формулам Xenos SDK); в `.blobs/data.bin` извлекаются точные используемые байты базового уровня
и mip-цепочки (отдельные уровни и packed mip tail). В итоговой матрице из 12 сценариев (плюс
Zombiquarium) число `unsupported_format` равно **0**.

### Каталог host-шейдеров для T23

Из `.cache/pvz-image.bin` (`824E643C..824E656C`, а также встроенные Bink `82008578..82008848`)
верифицированы и занесены по SHA-256 микрокода Xenos **все 18 шейдеров** (3 VS и 15 PS):

| Имя | Тип | Семантика входов, констант и выходов |
|---|---|---|
| `vs0` | VS | Позиция `xy*c0.zw + c0.xy`, `zw`, цвет `AARRGGBB`, `uv0`; `vport_scale`/`pix_center` по PA regs |
| `vs1` | VS | Прямой pass-through clip/screen-space позиции, `uv0` и цвета |
| `bink_vs` | VS | Pass-through позиции (`xyz1`) и `uv0` для полноэкранного декода Bink |
| `ps0` | PS | Основной textured blit: `c50.x > 0 ? float4(vc.rgb, tex0.a * vc.a) : tex0 * vc` |
| `ps1` | PS | Чистый vertex color `vc` (без выборки текстуры) |
| `ps2` | PS | Десатурация/яркость над `tex0*vc`: `lerp(luma, rgb, 1 - 2*c1.z) * (2*c1.y)` |
| `ps3` | PS | Планарный BT.601 Y/Cb/Cr (`tf0/tf1/tf2`) → RGB * `vc` |
| `ps4` | PS | Упакованный BT.601 Y/Cb/Cr из `tf0` → RGB * `vc.rgb`, alpha = `vc.a` |
| `ps5` | PS | 16-tap box filter по `c0..c15.xy` (усреднение `1/16`) |
| `ps6` | PS | 13-tap взвешенная свёртка (`offsets c0..c12`, веса `c16..c28`) |
| `ps7` | PS | 16-tap направленный шаг по `c0.xy * k`, `k=0..15` |
| `ps8` | PS | Билинейная выборка в `pool`/`clamp`-окне `c64..c67` с границей `0` (PoolEffect) |
| `ps9` | PS | Спецэффект: `tex0.rgb * 0.3 * vc.rgb + dot(tex0.rgb * vc.rgb, 0.495)` |
| `ps10` | PS | Затемнённый/усиленный эффект: `tex0.rgb * 0.2 * vc.rgb + dot(tex0.rgb * vc.rgb, 0.33)` |
| `ps11` | PS | Маска альфы: `float4(vc.rgb, tex0.a * vc.a)` |
| `ps12` | PS | Вспышка/подмешивание цвета `c0`: `lerp(tex0.rgb * vc.rgb, c0.rgb, c0.a)`, alpha = `tex0.a * vc.a` |
| `bink_ps0` | PS | Bink планарный YCbCr (BT.601), opaque alpha = 1 |
| `bink_ps1` | PS | Bink планарный YCbCr (BT.709 / studio), opaque alpha = 1 |

В 12 сценариях матрицы фактически используются пары `vs0` с `ps0`, `ps1`, `ps10`, `ps12`.
На выходе кадра Xenos `Present` применяет дефолтную кривую **Xbox 360 Display Gamma PWL**
(`type=2`, `sRGB → Linear → BT.709`, 128 PWL-сегментов с нормировкой `/ 65472.0` по DXBC
`@1801504`); слой T23 должен учитывать это при сравнении с Xenos или выводе на хост.
Референсное эталонное декодирование BC1/BC3 на хосте следует спецификации D3D10 `(2*c0+c1)/3`
(известная аппаратная дельта NVIDIA RTX в младших битах интерполяции зелёного даёт до ±6 LSB
при 100%-совпадении `vs0/ps*` геометрии и PWL-гаммы; `--nvidia-bc-quirk` в плеере подтверждает её).

| Путь | Где доступны байты | Как узнавать об изменении |
|---|---|---|
| PTX `82480430` | Результат Pak ReadFile `(data,size)` до XG header; footer в `data+size-16`, width/height → Image+24/+28; XG calls `824807BC/7CC` | Ресурс обычно immutable; фактические строки всё равно сверяются при draw |
| MemoryImage | `824D5CC8`: CPU ARGB32 pointer Image+38, размер width×height×4; `824D5C60` меняет размеры/сбрасывает pixels | Наблюдать результат CPU-операции/сравнивать пиксели; одного Image+44 недостаточно |
| Каустика бассейна | `821D9CE8` создаёт 128×64; `821D9EA0` обновляет MemoryImage из PoolEffect+4 | Обновление до третьего слоя в `821DA800`; строковое сравнение после загрузки в texture |
| Кэши семян | `ReanimatorCache`/DDImage; `821DEFC0`, `821DE058`, `821E1560` и CPU/GPU копии | Повторная генерация и изменение содержимого; отдельная проблема resolve описана ниже |
| ImageFont | Glyph/layer draw `8255D8F0`, Graphics call `8255E4B4`; текстуры обычных Image | Тот же фактический texture binding и сравнение строк; font metrics для lowered vertices уже не нужны |
| controller_assets.cpp | `LoadImage` → `82480430`; собственный Pak ReadFile выделяет physical payload | Нет предположения о имени файла/адресе; те же pixels/ID |
| seed_image_fixes.cpp | Direct DrawReanimatorFrame для seed preview; корректировка source/matrix TodBlt | В шов приходят уже исправленные вершины/источник; существующие хуки не редактировались |

## Отрисовка в Image и незакрытые части потока

Это обязательная часть будущего независимого пути. По `DDImage+70` выбираются
GPU и CPU ветви; методы `824CB1C0`, `824CB300`, `824D0DD0`, `824CFDB0`
могут вызвать D3DInterface или software fallback.
CPU destination получает пиксели, затем может стать источником текстуры.
Кэши Reanimation/seed используют этот механизм. Прямое чтение финального
texture binding покрывает **CPU-доступные** версии результатов.

Альтернативный pipeline `824DDC38`, поверхности `824DE320`, копирование
`824DDFE8` нельзя исключать только потому, что его нет в списке T08.
`824DDFE8` делает XDK resolve, меняет bindings и sampler, описывает поверхности
через `82617A38`, рисует quad, затем продолжает копирование/resolve.
`824E56F0` передаёт кадр через `822B2138` (существующий startup_video hook).
`824A31F0/3298` создают/освобождают поверхности; эти функции в T11 — middleware.

`822BC9A8` — Resolve (`Source → DestTexture`): `rt_specs` отслеживает все `ColorSurface`,
`DepthSurface` (`822C7670`) и `ResolveTexture` (`822C7550` в `824DE320`/`824E5E40`) и
выдаёт явный жизненный цикл `rt_create` / `rt_destroy` через ID `rt/N` без гостевых указателей.
Команда `resolve` сохраняет `seam`, `flags`, `source`, `destination`, `descriptor`,
`source_rect_be`, `destination_point_be`, `dest_slice`, `dest_mip`, `clear_color_f32_be`,
`clear_depth_bits`, `clear_stencil` и `clear_surface` (`rt/N` либо `null`).
`clear` (`822B1740`, вызываемый из `822B1868` и `824DDC38`) записывает `target`, `depth`, `flags`,
`color_f32_be`, `depth_bits`, `stencil` и `rects_be`.

Включены `prelude` (хронологический повтор пред-`StartStep` offscreen `Canvas`/`Resolve`
проходов, исключая временные loading swapchain resolves) и `teardown` (`rt_destroy` всех
живых `rt/N`). Если игра читает свежевыделенную `resolve_texture` до её первого `Resolve`
(подтверждено в `versus` на шаге `3851` для `rt/335` перед первым `Resolve` на шаге `3852`),
регистратор вставляет явный нулевой `clear` перед чтением, фиксируя поведение неиспорченной
нулевой VRAM (что подтверждено сравнением `poison=0` vs `poison=165`). Тем самым поток
описывает все offscreen/GPU-only поверхности на уровне команд рендера без CPU readback.

В SDK уже существует отдельный путь CPU readback:
`rexglue-sdk/src/graphics/command_processor.cpp:48..55` задаёт
`readback_resolve=none/fast/some/full`; `full` описан как немедленный синхронный
readback, `fast/some` возвращают предыдущий кадр. Этот путь в T21 не включался
и не доказывался как источник snapshot. Для его применения ещё нужны проверка
порядка исполнения guest/CP, detiling реально используемых texels и проверка
на выбранных render-to-Image сценариях. Наличие cvar само по себе этого не заменяет.

## Диагностическая стабилизация CRT RNG

Глобальный Mersenne Twister `828924E8` и CRT `rand` — разные генераторы.
`pvz_deterministic_seed` раньше фиксировал только wrapper `824943A0`.
Xbox CRT `825F9810` записывает seed в thread-local object+14, а `825F9840`
вычисляет `state = state * 214013 + 2531011` и возвращает bits 16..30.
Это проверяется дизассемблированием обоих entry.

Есть два нестабильных входа:

* `82482110` вызывает `822CA100` (чтение системного счётчика), затем
  `82482114` передаёт результат в CRT srand. LR на входе — `82482118`.
* `82281388` обрабатывает поля частицы; r31 сохраняет входной r4.
  `8228170C` вычисляет seed как `particleAddress * multiplier`, где multiplier
  — particle+24 минус 1, с переходом к particle+20 минус 1 при нулевом +24.
  `8228176C` вычисляет `particleAddress * particle[+24]`. Следующие srand
  имеют LR `82281714` / `82281784`. Полученные rand меняют float-позиции
  `+3C/+40` (`8228174C/7C` и далее). Даже фиксированное время/MT не делает
  эти значения независимыми от раскладки heap.

Владелец явно разрешил стабилизировать эти входы **только под флагом T21**.
Новый hook `825F9810` для LR `82482118` передаёт `pvz_deterministic_seed`.
Для двух particle LR вместо адреса берётся ID 1, 2, … в порядке первого
обращения к этой particle storage; само умножение по модулю 2³² и CRT generator
сохранены. Остальные srand передаются без изменения. Аудит содержит
`crt_initial_seeds`, `crt_particle_reseeds`, `particle_ids`; адресов в ID нет.
Header помечает эту политику в `rng_policy`.

### Диагностическая заливка кучи

`--pvz_render_seam_poison=<0..255>` (по умолчанию `-1`, выключено; действует только
вместе с `pvz_render_seam_trace`) заливает этим байтом свежие выделения CRT `malloc`
`825F91C8` и физический аллокатор XDK `822CB398` (размер r3, `MmAllocatePhysicalMemoryEx`
в `822CB3F0`; через `822CBBB0` им пользуется создание ресурсов D3D). Повторы с разными
байтами гарантированно имеют разное содержимое неинициализированной памяти; зависимость
потока от неё видна как побайтная разница. Число залитых выделений — в аудите.
Негативный контроль: со старой формулой адреса повторы с 0x00 и 0xA5 расходятся
на шаге 337, команда 48 (`runtime-data/t21/rework-negative-control-misaligned`).

Это намеренное изменение диагностических случайных траекторий, а не доказательство
детерминизма обычной игры. При пустом флаге hook сразу вызывает оригинал с теми же
регистрами. Никакие различающиеся вершины не исключаются из сравнения.

## Формат и использование

```powershell
.\smoke.ps1 -Seconds 90 -ReplayWindow --pvz_replay_frame_locked=true `
  --pvz_deterministic_seed=42 --pvz_deterministic_clock=1792195200 `
  "--pvz_input_replay=$PWD/tests/replays/native-proof/menu.csv" `
  "--pvz_render_seam_trace=$PWD/runtime-data/t21/menu.jsonl" `
  --pvz_render_seam_steps=5000
```

Предпочтительнее воспроизводимый runner (новый output обязателен):

```powershell
python -I scripts/analyze_render_seam.py --run-case menu `
  --baseline E:/src/PVZXboxRecomp/runtime-data/zen-shop-probe-user `
  --output E:/src/PVZXboxRecomp-t21/runtime-data/t21/menu-repeat
python -I scripts/analyze_render_seam.py --check-trace runtime-data/t21/menu-repeat/0/seam.jsonl
python -I scripts/analyze_render_seam.py --check-audit runtime-data/t21/menu-repeat/0/seam.jsonl.audit.json
python -I scripts/analyze_render_seam.py --compare-traces `
  runtime-data/t21/menu-repeat/0/seam.jsonl runtime-data/t21/menu-repeat/1/seam.jsonl
```

Повторы с разной кучей: `--poison-plan off,0,165,90` задаёт байт заливки на каждый
повтор (их число равно длине списка), `--load-repeat 3` запускает в этом повторе второй
экземпляр игры без трассы как параллельную нагрузку. `byte_equal` требует одного SHA
у всех повторов. Тот же список принимает `--run-suite`.

Без frame-locked replay и корректного десятичного `pvz_deterministic_seed`
новый флаг отвергается. Пустой флаг — передача в прежнее
тело без чтения guest-данных, создания файлов и удержания scheduler.
Новый флаг удерживает следующий логический update до первого root draw,
как T14; часы `RenderClockSeconds()` привязаны к `replay_step/100` только
в диагностическом режиме. Тексты/структура существующей T14-трассы не менялись.

Режим T21 также подавляет повторный root draw уже нарисованного логического
шага: методы Draw меняют счётчики Board/Reanimation, поэтому неучтённые
повторы могут менять следующие записываемые кадры. Возвращается bool первого
вызова (`824A75E4` возвращает r19), без повторного исполнения тела. Число
подавленных повторов находится в `.audit.json`; это не часть потока команд.
При пустом новом флаге эта ветвь не исполняется.

По явному решению владельца сравниваемый диапазон начинается с фиксированного
шага первого `wait_title` в step replay. До него real Clear при ленивой
инициализации D3D возникал на разных логических шагах; эти операции не были
исключены постобработкой. До начала записи продолжаются все независимые counters
и scheduler hold. Header содержит `first_step`, затем кадры идут без пропусков.
`pvz_render_seam_start_step=0` выбирает этот шаг автоматически; положительное
значение задаёт явную границу исследования. `--pvz_render_seam_start_step=1`
включает загрузку для повторного исследования; этот диапазон не входит
в итоговую матрицу. Нестабильные Clear обнаружены в ранних полных записях.

Выходы:

* `<file>` — JSONL header, последовательные frame records с `step`, финальный totals.
* `<file>.blobs/data.bin` и `index.jsonl` — упакованные пиксели, вершины,
  снимки состояния. Индекс задаёт SHA-256, offset, size; это host-смещение
  внутри файла, не guest-адрес. Проверяются каждый хеш, непрерывность индекса,
  отсутствие дубликатов и лишнего хвоста. Недостающий или повреждённый blob — ошибка.
* `<file>.audit.json` — независимые lifetime counters и все LR вне шва.

Текущая **schema 4** использует pack, проверенную декларацию вершин, полный жизненный цикл
`rt_create` / `rt_destroy`, `prelude` / `teardown`, typed `clear` / `resolve` / `present`,
tiled + mip-chain текстуры и верифицированный каталог 18 шейдеров (`replayable:true`).
Чтение schema 1/2/3 оставлено в валидаторе для диагностики ранних трасс.
`draw` содержит `seam`, `vs`, `ps`, `target`, `depth`, `primitive`, `count`, `stride`,
`vertices_sha256`, `texture`, `sampler`, `state_sha256`, `viewport_be` и `render_target_texture`.
JSON числа не используются для преобразования float: вершины/state/viewport остаются точными BE blobs.
Порядок raster records сохраняется.

`--check-trace ... --require-replayable` проверяет не только целостность JSON/blobs, но и
`schema >= 4`, `replayable == true`, полный жизненный цикл и запись каждого `rt/N`,
принадлежность всех `vs`/`ps` каталогу 18 шейдеров и `0` `unsupported_format` на всех рисуемых
текстурах. Дополнительно автономный проигрыватель `tools/render_seam_player.cpp` воспроизводит
поток команд и сверяет выходные кадры PPM с эталоном Xenos через `scripts/compare_frames.py`.

Интеграция с существующими hooks сделана через compile definitions только
для соответствующих TU в CMake. Прежние root draw, clip, present и alpha-resource
bodies получили приватные имена; новые wrappers вызывают именно эти bodies.
`mouse_bridge.cpp`, `challenge_mouse.cpp`, `seed_image_fixes.cpp`, SDK и generated
не правились. При включении обоих флагов T14 получает те же выбранные root draws;
диагностические часы/CRT policy T21 также действуют. Отдельный запуск только T14
сохраняет прежнюю логику и формат.

## Куда выводить на хосте: решение владельца

Сверены локальные заголовки SDK. Ссылки ниже — пути и строки именно доступной
копии SDK; они не обещают API другого релиза.

Полные пути сокращённых имён в таблице: `rexglue-sdk/include/rex/ui/immediate_drawer.h`,
`rexglue-sdk/include/rex/ui/graphics_provider.h`,
`rexglue-sdk/include/rex/ui/d3d12/d3d12_provider.h`,
`rexglue-sdk/include/rex/ui/vulkan/provider.h`.
SHA-256 `immediate_drawer.h` —
`59c12634492d3e60d470ad5c0ae15bc2b40f78f0101eb16cf5ad7e18a447709c`;
его байты совпадают с заголовком используемого bundled SDK в
`tools/rexglue-sdk/win-amd64/include/rex/ui/immediate_drawer.h`.

| Возможность | ImmediateDrawer | Что потребуется |
|---|---|---|
| Текстурированные треугольники и линии | Есть: `immediate_drawer.h:41..66` | Конвертация BE/ARGB, rectangle/strip triangulation |
| Прямоугольный клип | Есть: `immediate_drawer.h:80..87` | Перевод координат; матрицы/clip geometry уже выполняет Sexy |
| Nearest/linear | Есть при CreateTexture: `immediate_drawer.h:21..25`, `100..103` | Другой sampler не задаётся в каждом draw; разные версии/объекты |
| Repeat | CreateTexture `is_repeated`, `immediate_drawer.h:102` | Независимые U/V clamp и pool transitions не представлены полностью |
| Аддитивное/другие blend modes | Параметра нет в `ImmediateDraw`, `immediate_drawer.h:68..88` | Расширение реализации/SDK или иной renderer |
| Render target / resolve | В публичном API нет выбора target, `immediate_drawer.h:91..146` | Собственный pass/resource слой |
| Обновление texture pixels | Есть CreateTexture; UpdateTexture отсутствует, `100..127` | Пересоздание и безопасное удаление после GPU fence |
| Доступ к своему устройству | Через provider, не ImmediateDraw | D3D12Provider `GetDevice/GetDirectQueue`, `d3d12_provider.h:37..38`; VulkanProvider `vulkan_device/vulkan_instance`, `provider.h:28..30` |

`src/achievement_toast.h:20..25` подтверждает, что ImmediateDrawer уже доступен
порту. Общий provider создаёт presenter и drawer: `graphics_provider.h:47..52`.
Наличие device/queue не решает автоматически договор с presenter о render pass,
синхронизации, lifetime и размере target — это отдельная интеграционная работа.

| Вариант | Цена и ограничения |
|---|---|
| ImmediateDrawer без изменения SDK | Минимальная интеграция с существующим UI/presenter; достаточен для обычных textured triangles/clip. Для полного шва API не хватает blend/targets/update; полный T23 на одном этом интерфейсе планировать нельзя |
| Свой слой D3D12 + Vulkan через provider SDK | Свои shaders/pipelines, blend/sampler states, target/resolve, uploads, descriptors, barriers/fences и lifetime в **двух** API. При этом остаётся существующая оболочка окна/устройства; SDK менять не обязательно |
| Внешняя библиотека рендера | Один общий draw/resource API возможен, но нужны выбор лицензии/зависимости, совместимость с уже созданным device/presenter, передача final texture, два графических API или дополнительная копия. Сосуществование двух владельцев окна/устройства не решается самой библиотекой |

Оценки даны в компонентах работы, не в неподтверждённых днях.
**Принятое решение владельца для T23:** реализуется **собственный тонкий слой D3D12 + Vulkan
поверх провайдеров SDK без правки SDK**. Спецификация `rt/N`, форматов, mip chains,
перечень 18 шейдеров и Display Gamma PWL выше определяют минимальный контракт этого слоя.

### Реализация T23 (Этапы А и Б)

- В `src/render/` вынесен переносимый in-process интерфейс `ISeamSink` (`seam_sink.h`),
  общие декодеры/утилиты Xenos (`xenos_common.h/.cpp`), фасад `native_renderer.h/.cpp`,
  реализация **D3D12** (`d3d12_backend.h/.cpp`, `d3d12_shaders.h`, все 18 шейдеров + PWL LUT
  + `blit_to_presenter_cs`, аппаратная загрузка BC1/BC2/BC3 с `Shader4ComponentMapping`) и
  реализация **Vulkan** (`vulkan_backend.h/.cpp`) поверх `D3D12Provider` / `VulkanProvider`
  без правки SDK.
- При `--pvz_native_render_shadow=true` (Этап А) или `--pvz_native_render=true` (Этап Б)
  перехватчики `src/native/render_seam_trace.cpp` отправляют `rt_create`/`rt_destroy`/`clear`/
  `draw`/`resolve`/`present` напрямую в `ISeamSink` in-process без записи JSONL и без изменения
  нумерации `rt/N` диагностической трассы T21b.
- В режиме `--pvz_native_render=true` `PvzApp` (`src/pvz_app.h`) создаёт выделенный `Presenter`
  через `provider->CreatePresenter()`, подключает к нему окно, `ImmediateDrawer` и `ImGuiDrawer`
  (ImGui, окно импорта, `PcMenuDialog` и `achievement_toast.h` рисуются поверх нативного кадра),
  а `OnPresent` передаёт готовый 1280×720 кадр через `Presenter::RefreshGuestOutput`. Все три
  пути захвата (`--pvz_capture_frame`, F12 и T22 `--pvz_capture_steps`) берут показанный
  нативный кадр из `native_presenter_->CaptureGuestOutput`.
- При кросс-компиляции Linux (`build-linux.bat`) с минимальным sysroot без `libwayland-dev`/
  `libxcb-dev` подключаются fallback-заголовки непрозрачных типов в `src/render/linux_wsi_shims/`
  (только `AFTER`-поиск при отсутствии системных заголовков).
- Подробные результаты сверки Этапов А и Б, регрессии T12 (276/276) и замеры времени кадра — в
  [reports/T23.md](reports/T23.md).

### Реализация T26 (WMV-ролик, dirty-трекинг текстур и обход Xenos)

- **Вступительный WMV-ролик (`assets/PopCap_Logo_MedQual_720p.wmv`):** цикл заставки в `822DAC58` →
  `822DD5E0` (после `Clear` белым `822B1868` и перед `Resolve`/`Present` `822B2798`) загружает
  3 планарные Y/U/V `k_8` текстуры и рисует полноэкранный четырёхугольник через
  `sub_82615718` (`DrawVertices`, поток вершин 0 в `device+0x315c`, stride 20 байт
  `device+0x31a0 * 4`, декларация `0x827C860C`: `FLOAT3@0` + `FLOAT2@12`), а не через `DrawPrimitiveUP`
  (`826156D0`). Перехватчик `XDK(82615718)` направляет `DrawVertices` в `LiveDraw(c, b, true)`,
  а `DrawCmd::vertex_stride` (`xenos_common.cpp::ExpandVerticesToTriangleList`) декодирует
  20-байтные XMV-вершины с цветом по умолчанию `{1,1,1,1}` и `w=1`.
- **Dirty-трекинг текстур вместо побайтного `FastHash64`:** в `BuildLiveTexture` (`render_seam_trace.cpp`)
  удалён побайтный пересчёт `FastHash64` на каждом `LiveDraw`. `LiveTextureCacheEntry` хранит флаг
  `dirty`, который выставляется при `D3DTexture_UnlockRect` (`822C5B28`), `D3DSurface_UnlockRect`
  (`822C5B40`, родительская текстура по `+24`), `CreateTexture` (`822C7550`), `XGSetTextureHeader*`
  (`82617C48`, `82617CB8`), а `Release` (`822B7928`, `ref==0`) удаляет запись через `LiveRtDestroy`.
  При `!dirty` и совпадении 6 слов дескриптора (`ShouldReuseLiveTexture`) возвращается закэшированный
  `content_key` без хеширования байтов. Трасса T21b (`Texture()`) не затронута.
- **Обход Xenos при `--pvz_native_render=true` без `--pvz_native_render_shadow=true` (`IsBypassXenos()`):**
  - В `Xdk<Address>` (`render_seam_trace.cpp`, при `!tracing && IsBypassXenos()`) после вызова
    нативного приёмника (`LiveDraw`/`LiveClear`/`LiveResolve`) пропускаются тела `826156D0`
    (`DrawPrimitiveUP`), `82615718` (`DrawVertices`), `822B1740` (`Clear`) и `822BC9A8` (`Resolve`).
  - Синхронизации/сбросы ring buffer (`822B5B00` flush, `822B5C00` insert fence, `822B4D00`
    fence wait) синхронизируют writeback-счётчик (`device+10896` ← `device+10908`) без ожидания Xenos CP.
  - В `src/startup_video.cpp` (`sub_822B2138`) при `IsBypassXenos()` пропускается `__imp__sub_822B2138`
    (`VdSwap`/`VdPersistDisplay`), сохраняя `FrameClock::Wait()`, `t22::Capture` (`native_presenter_`)
    и `CaptureIntro`. При `--pvz_native_render_shadow=true` (и без флагов) Xenos остаётся полностью
    активным.
- Подробные результаты замеров, сверок и регрессий T26 — в [reports/T26.md](reports/T26.md).

## Проверки и воспроизведение исследования

Точные результаты запусков и состояние критериев T21b — в [reports/T21b.md](reports/T21b.md)
(исторические данные T21 — в [reports/T21.md](reports/T21.md)).
Большие blobs, кадры, профили и журналы хранятся только в `runtime-data/t21/` и `runtime-data/t21b/`.
`static.json` содержит SHA входов, все найденные ветви и вызывающие операции.

```powershell
python -I scripts/analyze_render_seam.py --check
python -I scripts/analyze_render_seam.py --dump 824A3FB8 824A45C0 821DA128
python -I scripts/analyze_render_seam.py --self-test
.\build.bat test
```

Для нового worktree нужны junction на read-only assets/generated/tools/.cache.
На этой машине clang-cl находится в `C:/Program Files/LLVM/bin/clang-cl.exe`.
После configure установлен `CMAKE_SUPPRESS_REGENERATION=ON`, затем
`--freeze-build` заменяет **только локальную Ninja-команду codegen** проверкой
248 зафиксированных входов. Это предотвращает перегенерацию общих Xbox inputs.
`--verify-frozen` проверяется до и после сборки. После нового configure процедуру
нужно повторить; изменения общих generated для T21 не нужны.

## Статус Vulkan-бэкенда (T33)

`src/render/vulkan_backend.cpp` доведён до функционального паритета с `d3d12_backend.cpp`
(только `#ifndef _WIN32`; без `<Windows.h>`/D3D12). Состав:

| Область | Реализация |
|---|---|
| Шейдеры | `src/render/vulkan_shaders.h`: 20 модулей SPIR-V 1.0 (18 шейдеров каталога + `present_vs/ps` с PWL LUT). Генерирует `scripts/compile_vulkan_shaders.py` без внешнего компилятора (на машине нет `glslc`, а `dxc.exe` из Windows SDK собран без SPIR-V); `--check` сверяет файл побайтно и прогоняет валидатор |
| Раскладка | set 0: b0 = `DrawUniforms` (1280 Б), 1..3 = `tex0..tex2` (SAMPLED_IMAGE), 4 = SAMPLER; вершина `HostVertex` (40 Б): loc0 pos, loc1 col, loc2 uv. Вершинные стадии инвертируют Y (аналог `dxc -fvk-invert-y`), viewport — с положительной высотой |
| Pipeline-кэш | `VulkanPipelineKey` = (vs, ps, blend_state, depth_state, color_format, has_depth), `vulkan_backend.h`; все режимы blend из `xenos_common.h`; динамические viewport/scissor; уничтожаются в `Shutdown()` |
| Sampler-кэш | `VulkanSamplerKey`: фильтры, AddressU/V (WRAP/CLAMP/…), mip-диапазон и смещение — как в D3D12 |
| Текстуры | BC1/BC2/BC3 (если устройство даёт `textureCompressionBC`, иначе CPU-декод в RGBA8), RGBA8, R8 (планарные Y/U/V, шрифты), R8G8; `VkComponentMapping` из swizzle; мип-цепочки; LRU-кэш 1024 с защитой текстур текущего draw |
| Буферы | кольцо 32 МиБ (вершины + 1280-байтные uniform + загрузка текстур), сбрасывается в `FlushAndWait`; пул дескрипторов сбрасывается там же |
| Проходы и layout | render pass (с глубиной и без) с явными зависимостями; `COLOR_ATTACHMENT_OPTIMAL` ↔ `SHADER_READ_ONLY_OPTIMAL` ↔ `TRANSFER_SRC/DST`; подряд идущие draw в одну цель остаются в одном проходе |
| T27 | viewport/scissor/rect-clear/Resolve масштабируются `ScaleLogicalViewport`/`ScaleLogicalRect` для `IsMainScreenRt`; offscreen `rt/N` остаются логического размера |
| Present | проход PWL LUT в `shadow_output`, letterbox/pillarbox, blit в `VulkanPresenter::RefreshGuestOutput`; readback без CPU-гаммы (как D3D12) |
| Завершение | `vkDeviceWaitIdle`, затем освобождение всех объектов |

Отчёт и проверки: [reports/T33.md](reports/T33.md).
