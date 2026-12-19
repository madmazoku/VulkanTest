# Исходники и производные

| Путь | Содержимое | В Git |
|---|---|---|
| src/ | Собственный C++: приложение, Vulkan, ввод, обработка датчиков. version.h.in — шаблон генерируемого заголовка | Да |
| assets/ | Исходные GLSL и ресурсы приложения. CMake создаёт встроенные шейдеры и текстуру травы и гравия в каталоге сборки под out/ | Да |
| android/ | Исходники и конфигурация оболочки: app/src (manifest/Activity), Gradle scripts/wrapper | Да |
| android/gradle/ | Wrapper jar и описание версии Gradle: это вход сборки, не кеш | Да |
| third_party/ | sdl, imgui, glm: внешние submodules. Исходники есть на диске, основной Git хранит URL и SHA | Только ссылки |
| tests/ | C++ и Python проверки поведения | Да |
| tools/ | Скрипты сборки, генерации текстуры, запуска, упаковки и GitHub | Да |
| docs/ | Референс, инструкции, договорённости | Да |
| .github/workflows/ | CI и выпуск релизов | Да |
| .agents/skills/ | Репозиторные навыки агента | Да |
| signing/ | Постоянный Android-ключ/пароли. Это невоспроизводимые локальные данные, а не build-cache | Нет; нужна резервная копия |
| out/ | Воспроизводимые результаты и рабочие данные инструментов | Нет |
| .git/ | История и служебные данные Git/submodules | Управляется Git |
| .vs/, .idea/ | Метаданные IDE, если IDE их создаёт | Нет |

В корне CMakeLists.txt, CMakePresets.json, VERSION, CHANGELOG, README и настройки формата/Git —
исходная конфигурация. android/local.properties, если создан Android Studio, содержит локальный
путь SDK и исключён из Git.

## out/

| Путь | Для чего |
|---|---|
| out/build/windows-debug, windows-release, linux-debug, linux-release | CMake cache, object files, executable/DLL/so и тесты |
| out/android/build/root, app | Gradle intermediates, отчёты, APK в app/outputs/apk |
| out/android/cxx | Android CMake/Ninja staging и результаты C++ по ABI/конфигурации |
| out/android/gradle | Проектный кеш Gradle |
| out/packages/ | Дерево desktop-пакета перед архивированием |
| out/releases/ | Готовые ZIP/tar.gz/APK и SHA-256 для устройств |
| out/tools/ | Загруженные локальные инструменты проверки |
| out/*.log, *.png, *manifest.json | Диагностика конкретных проверок |

out/review-source был одноразовым экспортом Git index для проверки состава первого коммита,
без игнорируемых ключей/кешей. Это не второй проект и не вход сборки. После проверки он удалён.
При необходимости такой экспорт создаётся заново.

out можно удалить при остановленных сборках: он восстановится, но локальные пакеты/логи потеряются.
signing, src, android и third_party удалять как кеш нельзя. Общий кеш скачанных Gradle/Maven
зависимостей остаётся вне проекта в пользовательском .gradle. IDE может создавать собственные
служебные каталоги. Python-тесты запускать с -B, чтобы не создавать __pycache__ в исходниках.
