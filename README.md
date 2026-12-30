# AMStudio

[Русский](#русский) | [English](#english) | [Скриншоты / Screenshots](#screenshots) | [Сборка / Build](#build)

Настольная студия для создания музыки на C++20 и Qt 6. Начните с ритма, напишите мелодию и соберите трек в одном проекте.

A desktop music workstation built with C++20 and Qt 6. Sequence drums, write melodies and mix an arrangement in the same project.

![AMStudio 0.4.0: демопроект Afterglow в студийном режиме / Afterglow in Studio mode](docs/screenshots/studio.png)

## Русский

**Попробуйте Afterglow.** На стартовом экране откройте демопроект и нажмите `Пробел`. Вы услышите восемь тактов при 112 BPM. Переключитесь с «Песни» на «Паттерн», чтобы прослушать выбранную партию отдельно.

В **простом режиме** на экране один редактор. В **режиме студии** можно расположить рядом плейлист, редактор нот, каналы и микшер. Оба режима работают с одним проектом и общей историей правок.

| Задача | Возможности версии 0.4.0 |
| --- | --- |
| Написать партию | Секвенсор на 16 или 32 шага, свинг, аккорды, редактирование длительности и силы нажатия |
| Подобрать звук | Встроенные ударные и синтезаторы, загрузка и предпрослушивание сэмплов |
| Собрать песню | 16 дорожек, клипы паттернов и аудио, запись с микрофона, ввод через CoreMIDI на macOS |
| Свести трек | 16 каналов микшера и мастер, маршрутизация, восемь эффектов, автоматизация громкости |
| Сохранить результат | Редактируемый проект `.ams`, экспорт паттерна или песни в WAV, FLAC и MP3 |

### Первый трек

В [практикуме с иллюстрациями](docs/FirstTrack-RU.pdf) вы соберёте четыре такта с нуля: ударные, партия клавиш, сведение и экспорт. Откройте [учебный проект](docs/FirstTrack.ams) и сравните свой результат с [готовой записью WAV](docs/FirstTrack.wav). В приложении руководство открывается по `F1`.

[Подробное руководство и горячие клавиши](docs/Manual-RU.md) | [Сборка на macOS](#build)

### Работа с ИИ через MCP

Встроенный сервер Model Context Protocol позволяет агенту читать ноты, создавать паттерны, менять инструменты и микшер, расставлять клипы и показывать результат в открытом редакторе.

1. Откройте проект и нажмите **MCP → Включить MCP**.
2. Нажмите **Копировать JSON**, добавьте сервер `amstudio` в настройки своего MCP-клиента и переподключитесь.
3. Передайте агенту [инструкцию с примером композиции](docs/MCP.md) или попросите прочитать ресурс `amstudio://guide`.

Один вызов `apply_music` отменяется одним `Cmd+Z`. Если проект изменился после чтения, сервер отклонит устаревшую правку. Сохранять проект на диск решаете вы.

**Доступ выключен по умолчанию.** Пока MCP включён, подключаться могут локальные процессы вашей учётной записи. Клиент может передавать музыкальные данные удалённой модели. Смена проекта или выход из приложения закрывает доступ.

### Ограничения

Пять инструментальных каналов, до 128 паттернов и 64 тактов в плейлисте. На macOS можно подключить один внешний стереоэффект VST3 или AUv2 на мастер. После открытия проекта его нужно подключить заново. Сэмплы и записи не встраиваются в `.ams`: при переносе проекта сохраните пути к аудиофайлам.

## English

**Try Afterglow.** Open the demo from the Project Hub and press `Space` to hear eight bars at 112 BPM. Switch from Song to Pattern to audition the selected part on its own.

**Easy mode** shows one editor at a time. **Studio mode** lets you dock the playlist, piano roll, channel rack and mixer side by side. Switching layouts keeps your project and undo history intact.

| Task | Available in 0.4.0 |
| --- | --- |
| Compose | Sequence 16 or 32 steps, adjust swing, draw chords and edit note length and velocity |
| Shape sounds | Use the built-in drums and synth voices or preview and load your own samples |
| Arrange | Place pattern and audio clips on 16 tracks, record microphone takes and use CoreMIDI on macOS |
| Mix | Route 16 inserts to buses or the master, chain eight built-in effects and automate gain |
| Deliver | Save an editable `.ams` project or export a pattern or song as WAV, FLAC or MP3 |

### First track

Open the [example project](docs/FirstTrack.ams) or choose **Help → Open tutorial project**. The four-bar arrangement starts with drums, adds keys for two bars and returns to drums. Compare your mix with the [reference WAV](docs/FirstTrack.wav). The [illustrated walkthrough](docs/FirstTrack-RU.pdf) is in Russian.

### AI agents and MCP

The built-in Model Context Protocol server lets a local client inspect notes, write patterns, adjust instruments and effects, place clips and open the relevant editor. Your client supplies the model. AMStudio does not require a separate server or an HTTP port.

1. Open a project and choose **MCP → Enable MCP**.
2. Select **Copy JSON**, add `amstudio` to your client's server configuration and reconnect. The client runs the AMStudio executable with `--mcp` over `stdio`.
3. Ask the agent to read `amstudio://guide`, call `get_project` and use the returned revision for `apply_music`. The [agent guide](docs/MCP.md) includes a complete JSON example.

Each `apply_music` call is one undo step. The server rejects stale revisions. Only you can save the project to disk.

**Access is off by default.** While enabled, local processes running under your account can connect. Your client may send musical data to a remote model. Switching projects or quitting disconnects clients.

### Current limits

Projects support five instrument channels, up to 128 patterns and a 64-bar playlist. On macOS, the master accepts one external VST3 or AUv2 stereo effect. Reconnect it after reopening the project. Samples and recordings are referenced by path, not embedded in the `.ams` file.

## Screenshots

| Стартовый экран / Project Hub | Ритм / Step sequencer |
| --- | --- |
| [![Project Hub](docs/screenshots/project-hub.png)](docs/screenshots/project-hub.png) | [![Step sequencer](docs/screenshots/sequencer.png)](docs/screenshots/sequencer.png) |
| **Редактор нот / Piano roll** | **Сведение / Mixer** |
| [![Piano roll](docs/screenshots/piano-roll.png)](docs/screenshots/piano-roll.png) | [![Mixer](docs/screenshots/mixer.png)](docs/screenshots/mixer.png) |

## Build

**Проверенная конфигурация:** macOS на Apple Silicon, Qt 6.12.1, CMake и Ninja. Добавьте каталог `bin` вашего комплекта Qt и каталог Ninja в `PATH`. Команды ниже собирают приложение из исходников, запускают тесты и создают локальный `.app`.

**Tested configuration:** macOS on Apple Silicon, Qt 6.12.1, CMake and Ninja. Put your Qt kit's `bin` directory and Ninja on `PATH`. The commands below build from source, run the tests and package a local `.app`.

| Компонент / Component | Требования / Requirements |
| --- | --- |
| C++ | C++20 |
| CMake | 3.19+ |
| Qt | 6.5+ with Widgets, Svg, Network, Multimedia and Test |
| Generator | Ninja |

```sh
git clone https://github.com/fax0c13ty/AMStudio.git
cd AMStudio
qt-cmake -S . -B build/studio4 -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/studio4 --parallel
ctest --test-dir build/studio4 --output-on-failure
cmake --install build/studio4 --prefix "$PWD/build/release-0.4"
open build/release-0.4/AMStudio.app
```

На macOS при первой настройке CMake скачивает [заголовки VST3](cmake/Plugins.cmake) с проверкой SHA-256. Для экспорта WAV достаточно AMStudio. Для FLAC и MP3 нужен `ffmpeg`, для MP3 со встроенным `libmp3lame`.

On macOS, the first configure step downloads the [VST3 headers](cmake/Plugins.cmake) and verifies their SHA-256 checksum. WAV export is native. FLAC and MP3 require `ffmpeg` on `PATH`, with `libmp3lame` for MP3.

## Architecture

| Модуль / Module | Назначение | Responsibility |
| --- | --- | --- |
| [amcore](src/core/) | Модель проекта и обработка звука без Qt | Qt-free project model, sequencing and DSP |
| [amapplication](src/application/) | Сессия, история правок, файлы, запись и экспорт | Session state, undo history, project I/O, recording and export |
| [MCP](src/application/mcp/) | Локальное подключение и проверка команд агента | Local transport, tool schemas and validated edits |
| [amui](src/ui/) | Редакторы, панели и векторные контролы | Qt Widgets editors, docks and custom controls |
| [Tests](tests/) | Проверки интерфейса, MCP, экспорта и плагинов | UI, MCP, export and plug-in test suites |

## Third-party notices

Шрифты [Inter](assets/fonts/Inter-OFL.txt) и [JetBrains Mono](assets/fonts/JetBrainsMono-OFL.txt) распространяются по SIL Open Font License 1.1.

[Inter](assets/fonts/Inter-OFL.txt) and [JetBrains Mono](assets/fonts/JetBrainsMono-OFL.txt) are distributed under the SIL Open Font License 1.1.
