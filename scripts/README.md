# Сборка плагина

В этой папке находятся скрипты для сборки `obs-subtitles-plugin` из исходников и
упаковки готового плагина в архив для установки.

## Требования

- Windows 10/11 x64.
- Visual Studio Build Tools 2022 (MSVC), CMake, Ninja, Python 3, Git.
- Rust (MSVC toolchain) и OBS Studio 33.x — нужны для подготовки библиотеки TinyASR
  и SDK OBS.
- Репозиторий склонирован, а окружение подготовлено по шагам «Сборка» из основного
  [README](../README.md) (пункты 2–3: `tinyasr.lib` и SDK OBS в `sdk/`).
- Архивы моделей `third_party\tinyasr\models\*.tzf.gz`. Если нужного архива нет, он
  будет скачан автоматически с GitHub-репозитория TinyASR.

## Варианты сборки

Скрипты отличаются набором языковых моделей, которые попадут в итоговый архив.

| Скрипт | Языки | Размер архива |
|---|---|---|
| `build_single_model.bat` | русский, украинский, английский (`en-ru-uk.tzf`) | ~40 МБ |
| `build_multi_models.bat` | базовые + выбранные дополнительные языки | ~40 МБ + ~40 МБ за каждую модель |
| `build_all_models.bat` | все 91 язык/диалект TinyASR | ~1.5 ГБ |

Базовые языки (`ru`, `uk`, `en`) входят в любую сборку. Модели, не попавшие в
архив, не появятся в списке выбора языка в фильтре.

## Сборка с базовыми языками

```bat
scripts\build_single_model.bat
```

Обычная сборка для русского, украинского и английского языков.

## Сборка с выбранными языками

Перечислите нужные модели через пробел:

```bat
scripts\build_multi_models.bat fr-de zh en-es-it-pt
```

Имя модели — это имя файла из `third_party\tinyasr\models` без `.tzf.gz`.
Доступные модели: `am`, `ar`, `be`, `bg-sr-hr-bs-sl-mk`, `bn`, `el`,
`en-es-it-pt`, `en-fa`, `en-km`, `fa`, `fr-de`, `gu-bn-pa-si-or-as`, `he`,
`hi-mr-ur`, `hu-fi-et`, `id-ms`, `ja`, `ka-hy`, `kk-ky`, `ko`, `ku`, `lt-lv`,
`mn`, `my`, `nl-sv-no-da-is-af`, `pl-cs-sk`, `ro-sq`, `ta-te-kn-ml`, `tg`,
`th-lo`, `tk`, `tr-az`, `tt-ba`, `uz`, `vi`, `yue`, `zh`.

Какие языки содержит каждая модель — см. таблицу в основном [README](../README.md).

Если аргументы не указаны, используется набор по умолчанию: `fr-de zh`.

## Сборка со всеми языками

```bat
scripts\build_all_models.bat
```

Включает базовую модель и все остальные модели TinyASR. Требуется ~1.5 ГБ
свободного места на диске; сборка и упаковка занимают больше времени.

## Что получается после сборки

В папке `output/` (она исключена из git через `.gitignore`):

```
output/
├── obs-subtitles-plugin-en-ru-uk.zip   # сборка с базовыми языками
├── obs-subtitles-plugin-multi.zip      # сборка с выбранными языками
├── obs-subtitles-plugin-all.zip        # сборка со всеми языками
├── en-ru-uk/obs-subtitles-plugin/      # распакованная версия en-ru-uk
├── multi/obs-subtitles-plugin/         # распакованная версия multi
└── all/obs-subtitles-plugin/           # распакованная версия all
```

(Присутствуют только папки и архивы тех вариантов, которые вы собирали.)

Внутри архива лежит готовая папка плагина:

```
obs-subtitles-plugin/
├── obs-subtitles-plugin.dll
└── data/
    ├── locale/{en-US.ini, ru-RU.ini}
    └── models/
        ├── en-ru-uk.tzf
        ├── silero_vad.onnx
        ├── tinypar.tpar
        └── other/
            ├── languages.json
            └── <выбранные модели>.tzf
```

## Установка

1. Закройте OBS Studio.
2. Распакуйте архив в `C:\ProgramData\obs-studio\plugins\` (нужны права
   администратора). Должно получиться:

   ```
   C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin\obs-subtitles-plugin.dll
   C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin\data\locale\...
   C:\ProgramData\obs-studio\plugins\obs-subtitles-plugin\data\models\...
   ```

   Вместо распаковки архива можно скопировать готовый каталог
   `output\<вариант>\obs-subtitles-plugin\` в `C:\ProgramData\obs-studio\plugins\`.

3. Запустите OBS Studio. В списке источников сцены появится «Субтитры (TinyASR)»,
   а в фильтрах источников аудио — «Распознавание речи (TinyASR)».

## Примечания

- Скрипты пересобирают DLL через `tools\build_plugin.bat`; запускать
  `tools\prepare_models.py` для сборки релизного архива не нужно.
- Модели не хранятся в git: они распаковываются из `third_party\tinyasr\models`
  во время упаковки.
- `output/` добавлена в `.gitignore` — собранные архивы в репозиторий не попадают.
