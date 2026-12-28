# obs-subtitles-plugin (TinyASR)

Нативный плагин OBS Studio для **субтитров в реальном времени** на основе
[TinyASR](https://github.com/dkaraush/tinyasr) (Telegram Messenger) — локальное распознавание
речи без интернета, стриминговый вывод слов по мере речи.

Базовая модель `en-ru-uk` (~38 МБ, INT4) поддерживает русский, украинский и английский.
В отдельной папке `models/other/` поставляются модели **остальных языков** TinyASR
(37 файлов, всего 91 язык/диалект): французский и немецкий, испанский/итальянский/португальский,
китайский, японский, корейский, арабский и его диалекты и т. д.

## Что умеет

- **Аудио-фильтр «Распознавание речи (TinyASR)»** — добавляется на любой источник с аудио
  (микрофон, Media Source с видео, системный звук и т.п.). Захватывает звук через
  `filter_audio`, ресемплит 48→16 кГц и распознаёт через потоковый сеанс TinyASR.
  В свойствах выбирается язык из полного списка установленных моделей; нужная модель
  (`models/en-ru-uk.tzf` или `models/other/<model>.tzf`) загружается автоматически.
- **Источник «Субтитры (TinyASR)»** — добавляется в сцену; показывает текст выбранного канала в
  фиксированном блоке (настраиваемые «Ширина блока»/«Высота блока»). В блок помещаются только
  последние строки (старые уходят вверх — виджет не растёт), текст центрируется и переносится по
  словам. Настраиваются шрифт, цвет текста, подложка (цвет, скруглённые углы, обводка), отступы.
  Блок всегда имеет размер, поэтому источник можно свободно двигать и масштабировать в сцене даже
  до появления речи.
- **Скрытие при тишине**: если новых слов нет N секунд (настраивается в фильтре, по умолчанию 4 с;
  0 — никогда), текст очищается и виджет становится прозрачным.
- **Несколько каналов одновременно**: на каждый источник аудио вешается свой фильтр → у каждого
  свой канал; в сцену добавляются отдельные источники-субтитры, каждый со своим каналом, цветом
  и позицией (например, голос стримера слева, переводимое видео — справа). Каналы могут
  распознавать разные языки (и модели) одновременно.
- Потоковые обновления: незавершённые слова уточняются по мере речи (события `partial`),
  по завершении фразы (`eou`) текст фиксируется (`commit`).

## Модели и языки других стран

Раскладка модели в каталоге данных плагина:

```
data/obs-plugins/obs-subtitles-plugin/models/
├── en-ru-uk.tzf          базовая модель: ru, uk, en (обязательна)
├── silero_vad.onnx       VAD (нужен всем моделям)
├── tinypar.tpar          модель абзацев/переносов (опционально)
└── other/                ОТДЕЛЬНАЯ ПАПКА ДЛЯ МОДЕЛЕЙ ДРУГИХ ЯЗЫКОВ
    ├── languages.json    манифест: код языка -> название -> файл модели
    ├── am.tzf
    ├── ar.tzf
    ├── fr-de.tzf
    ├── zh.tzf
    └── ...               (37 моделей .tzf, ~1.4 ГБ)
```

- `models/other/*.tzf` — модели распознавания TinyASR для всех языков, кроме `ru/uk/en`.
  Они распаковываются из `third_party/tinyasr/models/*.tzf.gz`.
- `models/other/languages.json` — манифест (генерируется `tools/prepare_models.py` из заголовков
  моделей). Плагин читает его, чтобы заполнить список языков в фильтре и найти файл модели для
  выбранного кода языка. Если языка нет в списке — установите/распакуйте модели заново.
- Язык выбирается в свойствах фильтра: **«Язык распознавания»** (например, `French (fr)` или
  `Chinese (Simplified) (zh-Hans)`). Плагин сам загрузит `models/other/fr-de.tzf` / `zh.tzf`;
  одна модель используется всеми каналами, работающими с её языками, и выгружается после
  освобождения последнего канала.
- Модели не хранятся в git (слишком большие). После клонирования репозитория выполните
  `python tools\prepare_models.py` — см. раздел «Сборка».
- Если архив `.tzf.gz` отсутствует в `third_party/tinyasr/models/`, скрипт скачает его с
  `https://raw.githubusercontent.com/dkaraush/tinyasr/main/models/<имя>.gz`.

<details>
<summary>Список моделей в models/other/ (37 файлов)</summary>

| Файл модели | Языки |
|---|---|
| `am.tzf` | Amharic |
| `ar.tzf` | Arabic, Arabic (Algerian), Arabic (Egyptian), Arabic (Gulf), Arabic (Iraqi), Arabic (Levantine), Arabic (Libyan), Arabic (Mauritanian), Arabic (Moroccan), Arabic (Sudanese), Arabic (Tunisian), Arabic (Yemeni) |
| `be.tzf` | Belarusian |
| `bg-sr-hr-bs-sl-mk.tzf` | Bosnian, Bulgarian, Croatian, Macedonian, Serbian, Serbian (Latin), Slovenian |
| `bn.tzf` | Bengali |
| `el.tzf` | Greek |
| `en-es-it-pt.tzf` | Italian, Portuguese, Spanish |
| `en-km.tzf` | Khmer |
| `fa.tzf` | Persian |
| `fr-de.tzf` | French, German |
| `gu-bn-pa-si-or-as.tzf` | Assamese, Gujarati, Odia, Punjabi, Sinhala |
| `he.tzf` | Hebrew |
| `hi-mr-ur.tzf` | Hindi, Hindi (Devanagari), Marathi, Marathi (Devanagari), Urdu |
| `hu-fi-et.tzf` | Estonian, Finnish, Hungarian |
| `id-ms.tzf` | Indonesian, Malay |
| `ja.tzf` | Japanese, Japanese (Hiragana), Japanese (Katakana) |
| `ka-hy.tzf` | Armenian, Georgian |
| `kk-ky.tzf` | Kazakh, Kyrgyz |
| `ko.tzf` | Korean |
| `ku.tzf` | Kurdish (Kurmanji), Kurdish (Sorani) |
| `lt-lv.tzf` | Latvian, Lithuanian |
| `mn.tzf` | Mongolian |
| `my.tzf` | Burmese |
| `nl-sv-no-da-is-af.tzf` | Afrikaans, Danish, Dutch, Icelandic, Norwegian (Bokmål), Norwegian (Nynorsk), Swedish |
| `pl-cs-sk.tzf` | Czech, Polish, Slovak |
| `ro-sq.tzf` | Albanian, Romanian |
| `ta-te-kn-ml.tzf` | Kannada, Malayalam, Tamil, Telugu |
| `tg.tzf` | Tajik |
| `th-lo.tzf` | Lao, Thai |
| `tk.tzf` | Turkmen |
| `tr-az.tzf` | Azerbaijani, Turkish |
| `tt-ba.tzf` | Bashkir, Tatar |
| `uz.tzf` | Uzbek (Cyrillic), Uzbek (Latin), Uzbek (Mixed) |
| `vi.tzf` | Vietnamese |
| `yue.tzf` | Cantonese |
| `zh.tzf` | Chinese (Simplified), Chinese (Traditional) |

</details>

## Требования

- OBS Studio **33+** (проверено на 33.0.3), Windows 10/11 x64.
- Для сборки: Rust (MSVC-таргет), Visual Studio Build Tools 2022 (MSVC), CMake + Ninja, Python 3,
  Git.

## Сборка

```bat
:: 1) Модели TinyASR (базовая + models/other для других языков) — распаковать в data
python tools\prepare_models.py

:: 2) Статическая библиотека TinyASR (Rust -> C API, MSVC)
cd third_party\tinyasr
cargo build --release --features c-api
cd ..\..

:: 3) SDK OBS (obsconfig.h + import-library obs.lib из установленного OBS)
python tools\build_obs_sdk.py --sdk-dir sdk

:: 4) Плагин (Configure + build через vcvars64 + Ninja)
tools\build_plugin.bat
```

Шаг 1 распаковывает базовую модель в `data/obs-plugins/obs-subtitles-plugin/models/` и все
остальные `.tzf` в `models/other/`, а также генерирует `models/other/languages.json`.
Нужен клон `third_party/tinyasr` (он уже содержит `models/*.tzf.gz`); отсутствующие архивы
скрипт скачает сам. Модели в git не входят — после свежего клона обязательно выполните шаг 1.

Результат: `build\obs-subtitles-plugin.dll`.

### Релизные пакеты (1 / несколько / все модели)

Готовые архивы для GitHub Releases (в `output/`, добавлена в `.gitignore`) собираются
скриптами из папки `scripts/`:

- `scripts\build_single_model.bat` — только `en-ru-uk.tzf` (ru/uk/en), ~40 МБ;
- `scripts\build_multi_models.bat` — базовая + выбранные модели (по умолчанию `fr-de zh`);
- `scripts\build_all_models.bat` — базовая + все модели других языков (~1.49 ГБ).

Подробная инструкция, выбор моделей и структура `output/` — в
[scripts/README.md](scripts/README.md). Для релизной упаковки `tools\prepare_models.py`
запускать не нужно: модели распаковываются в `output/` из `third_party\tinyasr\models\*.tzf.gz`.

## Установка

OBS 33 для сторонних плагинов использует путь `C:\ProgramData\obs-studio\plugins\<plugin>\`
(DLL + `data\` рядом). Скрипт установки (запускать от администратора / с подтверждением UAC):

```powershell
powershell -ExecutionPolicy Bypass -File tools\install_plugin.ps1
```

Он копирует:

```
C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin\obs-subtitles-plugin.dll
C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin\data\locale\{en-US,ru-RU}.ini
C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin\data\models\{en-ru-uk.tzf, silero_vad.onnx, tinypar.tpar}
C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin\data\models\other\{*.tzf, languages.json}
```

Альтернатива: `cmake --install build` с `-DOBS_INSTALL_PREFIX=C:/ProgramData/obs-studio`
(или своим путём для portable-установки). Установка с моделями других языков занимает ~1.5 ГБ.

Для установки из релизного архива (`output\obs-subtitles-plugin-en-ru-uk.zip` и т.п.)
распакуйте его в `C:\ProgramData\obs-studio\plugins\` — внутри архива уже лежит папка
`obs-subtitles-plugin\` с DLL и `data\`.

## Использование

1. В OBS: **Источники → + → «Субтитры (TinyASR)»** — добавьте источник в сцену, выровняйте.
2. На нужный источник аудио (микрофон / видео): **ПКМ → Фильтры → + → «Распознавание речи (TinyASR)»**.
3. В фильтре выберите язык (по умолчанию `ru`) и говорите — текст появится в источнике субтитров.

Свойства фильтра: язык (базовые `ru`/`uk`/`en` + все языки из `models/other/languages.json`),
цвет канала, название канала (по умолчанию — имя исходного источника), качество распознавания
(точное beam=4 / быстрое жадное), очистка при тишине (секунды).

Свойства источника субтитров: канал (авто — первый созданный), шрифт, цвет текста, цвет и
включение подложки, скругление углов, обводка, отступы, ширина и высота блока.

Для второго канала: добавьте второй фильтр на другой источник аудио и второй источник
«Субтитры (TinyASR)», выберите в нём новый канал и свой цвет/позицию. Для другого языка —
выберите язык во втором фильтре; модель переключится автоматически (например, `ru` для
микрофона и `en` для Media Source могут использовать одну базовую модель, а `fr` — модель
`models/other/fr-de.tzf`).

## Архитектура

```
src/plugin-main.cpp        OBS_DECLARE_MODULE, регистрация типов
src/asr-filter.cpp         фильтр: filter_audio → очередь PCM (без блокировки аудио-потока)
src/asr-worker.cpp/.h      поток на канал: audio_resampler 48k→16k, загрузка модели по языку
                           (shared-кэш моделей), tinyasr_session_push, разбор JSON-событий
                           (commit/partial/eou), публикация текста
src/model-catalog.cpp/.h   каталог языков: базовая модель + models/other/languages.json
src/channel-registry.cpp/.h общий потокобезопасный реестр каналов (текст/цвет/поколение)
src/caption-source.cpp     источник субтитров: video_render (gs_texture → gs_draw_sprite)
src/text-render.cpp/.h     растеризация UTF-8 → RGBA (stb_truetype), перенос строк, премульт. альфа
src/font-lookup.cpp/.h     поиск TTF/OTF в реестре шрифтов Windows
sdk/                       сгенерированный SDK OBS (obsconfig.h, obs.lib) из установленного OBS
data/obs-plugins/.../      locale + модели (устанавливается в data плагина)
tools/                     сборка SDK/моделей/плагина, установка, smoke-тесты TinyASR
```

Потоки: `filter_audio` (аудио-поток OBS) только копирует/микширует в очередь; распознавание —
в отдельном потоке на канал; отрисовка — в `video_render` (видео-поток), текстура
пересобирается лишь при изменении текста/настроек. Модель TinyASR для каждого языка
загружается по требованию и общая для всех каналов с этим языком (сеансы — отдельные).

## Заметки и ограничения

- Один сеанс распознавания = один язык (язык выбирается в настройках фильтра). Автоопределение
  языка не используется — выбирайте язык вручную; языки с несколькими вариантами (например,
  `zh-Hans`/`zh-Hant`, `ja`/`ja-Hira`/`ja-Kana`, диалекты арабского) выбираются отдельно.
- Встроенных source-level caption API в OBS 33 нет — субтитры рисуются собственным источником.
- Базовая модель (`models/`) и модели других языков (`models/other/`) лежат распакованными
  (~1.5 ГБ суммарно) — без зависимостей от gzip/сети во время работы.
- Точность/скорость: на тестовом CPU распознавание шло быстрее реального времени (~8×).
  Память: загруженная модель занимает ~40 МБ; выгружается, когда её не использует ни один канал.

## Лицензия

GPL-3.0-or-later (полный текст — в [LICENSE](LICENSE)). Проект использует и распространяет
TinyASR (GPL-3.0-or-later, включая модели), модели обучены преимущественно на YODAS v3
(ESPnet, CC BY 3.0), VAD — Silero VAD (MIT), узбекская модель — совместно с
[kotib.ai](https://kotib.ai/); также nlohmann/json (MIT), stb_truetype (MIT/PD) и
OBS Studio (GPL-2.0-or-later). Подробности и обязательная атрибуция — в
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
