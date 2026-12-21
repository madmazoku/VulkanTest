# Релизы, подпись и установка

## Версия и тег

VERSION содержит только major.minor.patch, например 0.2.0. Публикация тега запускает Release workflow.
Допускается необязательный v: 0.2.0 и v0.2.0 эквивалентны. Суффиксы сохраняются в версии приложения
и имени пакета, а GitHub Release отмечается prerelease.

| VERSION | Тег | Результат |
|---|---|---|
| 0.2.0 | v0.2.0 | обычный релиз |
| 0.2.0 | v0.2.0-dev1 | prerelease |
| 0.2.0 | v0.2.0-rc.1 | prerelease |
| 0.2.0 | v0.2.1-dev1 | отказ: другая числовая база |

Стандартные Android-суффиксы: devN, alphaN, betaN, rcN, также с точкой перед N; N=0..199.
Порядок versionCode: dev → alpha → beta → rc → stable, далее следующая числовая версия.
Для произвольного суффикса нужен явный числовой VULKANTEST_VERSION_CODE; в Actions — repository
variable ANDROID_VERSION_CODE. Он должен возрастать относительно ранее распространявшихся APK.
Ограничения кодирования проверяет tools/version.py: minor/patch <=999, итоговый код <=2100000000.

```powershell
python tools/version.py --tag v0.2.0-dev1 --json
```

Тег должен указывать на коммит из истории master. Workflows не создают теги автоматически.
При создании тега обновить [бюджет кадра](../frame-budget.md) для выбранной ревизии
на доступных устройствах. Отсутствие устройства отметить в сводке. Это локальная
проверка, выпуск от неё не зависит.
После явно разрешённого выпуска:

```text
git switch master
git pull --ff-only origin master
git tag -a v0.2.0-dev1 -m "VulkanTest 0.2.0-dev1"
git push origin v0.2.0-dev1
```

Все три платформы должны успешно собраться. Только после этого создаётся GitHub Release
с Windows ZIP, Steam Deck tar.gz, Android APK и SHA-256 sidecars. Повторный запуск не должен
перезаписывать уже опубликованный релиз; для исправленного выпуска создаётся новая версия/тег.

## Постоянная подпись Android

Ключ создаётся бесплатно локально, без Google Play:

```powershell
python tools/create-signing-key.py
```

Создаются signing/vulkantest-release.jks и signing/local.properties. Папка полностью исключена
из Git. Пароли не выводятся. Повторный запуск сохраняет существующий ключ и не перезаписывает файлы.
Сделать независимую резервную копию обоих файлов; при потере ключа обычное обновление установок
с этой подписью станет невозможно. Gitignore не является шифрованием локального диска.

Для CI после авторизации gh:

```powershell
python tools/upload-signing-secrets.py --repo madmazoku/VulkanTest
```

Создаются repository Actions secrets ANDROID_KEYSTORE_BASE64, ANDROID_KEYSTORE_PASSWORD,
ANDROID_KEY_ALIAS, ANDROID_KEY_PASSWORD. Их значения передаются через stdin и не выводятся.
Release job восстанавливает временный ключ на runner и удаляет его после сборки.
В PR сборки эти секреты не передаются. Не помещать подпись в artifacts, архивы и логи.

Локальная Release-сборка:

```powershell
$env:VULKANTEST_VERSION = '0.2.0-dev1'
.\tools\build-android.cmd release
```

Без локального ключа или CI-секретов Release APK завершается ошибкой, без скрытого перехода
на debug/unsigned. Debug продолжает использовать стандартный локальный debug key.

## Windows

Скачать Windows ZIP из GitHub Releases, распаковать целиком и запустить VulkanTest.exe.
Сохранить рядом SDL3.dll, runtime DLL, assets и licenses. Установленный GPU-драйвер должен
поддерживать Vulkan; сам SDK пользователю игры не требуется. Подключить DualSense до запуска.

Локальная упаковка:

```powershell
.\tools\build-windows.cmd windows-release
python tools/package_desktop.py --build out/build/windows-release --platform windows-x64
```

В обычном PowerShell package tool сам найдёт CMake внутри Visual Studio, если его нет в PATH.
Staging-каталог существует только внутри out; скрипт не удаляет прежнюю упаковку автоматически.

## Steam Deck

Текущий локальный архив собран в Ubuntu 24.04/WSL, а не в Steam Runtime SDK. Это предварительная
проверка: доступность нужных glibc/libstdc++ на Deck не гарантируется. Публикуемый CI-архив собирается
в Steam Runtime 4 SDK. На Deck не нужно устанавливать компилятор, SDK или менять системные библиотеки.


1. Скачать steamdeck-x64.tar.gz и перейти в Desktop Mode.
2. Распаковать весь архив в пользовательский каталог, например ~/Games/VulkanTest.
3. Запустить launch.sh; при необходимости дать ему право исполнения: chmod +x launch.sh.
4. В Steam добавить launch.sh как Non-Steam Game и вернуться в Gaming Mode.
5. Это нативная Linux-сборка: не выбирать Proton. При выборе совместимости использовать
   Steam Linux Runtime 4.0, под SDK которого собран пакет, а не старый sniper/scout.

Для проверки из Konsole в каталоге распакованного пакета:

```sh
chmod +x launch.sh
./launch.sh 2>&1 | tee deck-input.log
```

Открыть Menu и выбрать Controller stick в списке источников. На игровом поле шарик должен катиться в сторону отклонения левого стика.
Затем выбрать Controller motion для встроенного контроллера Deck, нажать Neutral и наклонять устройство. В меню должны меняться Tilt и счётчики Samples. При встроенном экране проверить Behind glass, при переходе на стик или внешний экран — Tilt board. [Привязки и режимы камеры](../controls.md). Если вместо датчиков Steam Virtual Gamepad, проверить
запуск из Desktop Mode после полного выхода из Steam: Steam Input может предоставлять виртуальный
контроллер вместо устройства с IMU. При недоступном motion можно проверить Controller stick.
Ошибка GLIBC/GLIBCXX может означать несовместимость текущего WSL-пакета; сохранить лог и использовать
пакет из правильной runtime-среды. Не обновлять ради этого системные библиотеки SteamOS вручную.

SDL3 лежит в lib, executable использует RPATH $ORIGIN/lib. Графический драйвер берётся с Deck.
Доступность IMU через SDL/HIDAPI и влияние Steam Input нужно проверить на реальном Deck;
успешная Linux-сборка и virtual-controller tests этого не доказывают.

Локальная Linux-упаковка из соответствующей build-среды:

```sh
cmake --preset linux-release
cmake --build --preset linux-release --parallel
ctest --preset linux-release
python3 tools/package_desktop.py --build out/build/linux-release --platform steamdeck-x64
```

CI использует официальный Steam Runtime 4 SDK, закреплённый по digest в build.yml.
При обновлении digest повторять сборку и аппаратную проверку.

## Android: установить релиз

APK является устанавливаемым пакетом. Варианты:

- Скопировать APK на телефон, открыть его файловым менеджером и разрешить установку из этого источника.
- Через USB debugging: adb install -r path/to/VulkanTest-0.2.0-dev1-android-arm64.apk.

После установки открыть VulkanTest из списка приложений. Компьютер для запуска не нужен.
Из PC: adb shell am start -n org.vulkantest.app/.MainActivity.

Обычные обновления Release APK подписываются постоянным ключом и ставятся поверх предыдущей версии.
Текущая debug-установка подписана другим ключом: для первого перехода на release её нужно удалить
(это удалит данные приложения) либо в дальнейшем развести debug/release по package ID.
Не удалять приложение ради обновления, если совпадающая Release-подпись уже настроена.

## Что проверяется автоматически

Версия/тег, подпись APK при сборке, три платформенные сборки, CTest для desktop,
форматирование и гигиена проекта. Реальное выполнение на устройствах и доступность IMU
остаются отдельной аппаратной проверкой. SHA-256 sidecars помогают проверить целостность загрузки.

Локальные APK: `out/android/build/app/outputs/apk/{debug,release}/`. Скрипт сборки также кладёт именованный APK в `out/releases/`; debug имеет суффикс `-debug.apk`.

Источники: [Valve Steam Runtime](https://github.com/ValveSoftware/steam-runtime), [SDL Steam Deck HIDAPI](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK).

Оси встроенных датчиков Android рассчитаны на фиксированную портретную ориентацию. Android 16+ на больших экранах
может игнорировать portrait-ограничение приложения; планшеты/foldables с поворотом дисплея требуют
отдельной проверки и последующего преобразования осей. [Правила Android](https://developer.android.com/about/versions/16/behavior-changes-16#large-screens).
