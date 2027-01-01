# Сборка и проверка

## Windows / Visual Studio 2026

Установлены Desktop C++, CMake/Ninja, Windows SDK и Vulkan SDK. Нужен Python 3.10+ для инструментов. Шейдеры собирает glslc или glslang из Vulkan SDK.
На всех платформах CMake вызывает [генератор травы и гравия](../tools/bake_turf.py) при первой
сборке и при изменении генератора. Он использует стандартную библиотеку Python.
Заголовок `generated/turf_data.h` остаётся в каталоге сборки. Трава, атласы растений, гравий и все уровни
детализации входят в приложение, отдельные файлы при установке не нужны.

Открыть корень проекта через File → Open → Folder, выбрать Windows x64 Debug и startup item
VulkanTest.exe. F5 запускает отладчик, Ctrl+F5 — без отладчика.

```powershell
.\tools\build-windows.cmd
.\out\build\windows-debug\VulkanTest.exe
.\tools\build-windows.cmd windows-release
```

Версия читается из VERSION. Для локального prerelease задать VULKANTEST_VERSION, например 0.4.0-dev1.
Режим --smoke рисует 240 кадров и завершается. Windows Debug использует validation/debug_utils, если они установлены.
Режим --renderer-checks меняет размер окна, дважды вызывает shutdown и восстанавливает Vulkan.
Он меняет геометрию ямы во время работы и пробует обе камеры. Для проверки нужны Debug-сборка
и слой Vulkan validation. Без них сценарий проигрывается целиком, но завершается с кодом 3.
С параметром `--capture-frames папка` он сохраняет [кадры для сравнения двух сборок](testing.md#сравнение-кадров-двух-сборок).
Для ручного просмотра чекпоинтов и круглого участка другого покрытия запусти игру с `--preview-markers`. На Android передай параметр при запуске через ADB.

```powershell
adb shell am force-stop org.vulkantest.app
adb shell am start -n org.vulkantest.app/.MainActivity --ez preview_markers true
```

Параметры `--preview-markers`, `--preview-sky`, `--profile-budget` и `--renderer-checks` вместе не работают: игра назовёт лишний в журнале и завершится с кодом 1. `--capture-frames` нужен режим `--renderer-checks`.

Для [замера бюджета кадра](frame-budget.md#инструменты-и-воспроизводимость) запусти оптимизированную сборку с `--profile-budget`.
На Android параметр называется `profile_budget`:

```powershell
adb shell am start -n org.vulkantest.app/.MainActivity --ez profile_budget true
```

Для [отдельного просмотра неба](testing.md#звёздное-небо) на ПК используй `VulkanTest.exe --preview-sky`.
На Android запусти установленную сборку через ADB.

```powershell
adb shell am force-stop org.vulkantest.app
adb shell am start -n org.vulkantest.app/.MainActivity --ez preview_sky true
```

Чтобы вернуться к игре на Android, останови приложение и запусти его без параметра.

## Android

Java 25 (JBR Android Studio либо Temurin), SDK API 37, NDK 30.0.16248370, Android CMake 4.1.2. Компилятор шейдеров glslc входит в NDK.
Gradle wrapper 9.4.1 и AGP 9.2.1 закреплены в проекте. Нужен Python 3.10+ в PATH (python на Windows, python3 на Linux);
VULKANTEST_PYTHON задаёт имя команды или полный путь Python для Gradle и упаковки.
В CMake передаётся абсолютный sys.executable, полученный от этого процесса; virtualenv сохраняется.
ANDROID_HOME указывает SDK; локальный android/local.properties также допустим и исключён из Git.

```powershell
.\tools\build-android.cmd
adb devices
.\tools\run-android.cmd
```

Телефон разблокировать, включить developer options/USB debugging и подтвердить доверие этому PC.
Установленное приложение запускается из списка приложений под именем VulkanTest, без PC и USB.
Только запуск с PC: `adb shell am start -n org.vulkantest.app/.MainActivity`.
APK и native staging создаются в out/android, готовый APK также копируется в out/releases.
Подпись и Release APK описаны [отдельно](releases/README.md).

## Linux и Steam Deck

Обычная Linux-сборка требует C++20, CMake >=3.24, Ninja, Vulkan development headers/loader
и development-пакеты SDL для X11/Wayland/udev. Например, на Ubuntu:

```sh
sudo apt-get install cmake ninja-build g++ pkg-config glslang-tools libvulkan-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev libudev-dev libwayland-dev libxkbcommon-dev libegl1-mesa-dev libdrm-dev libgbm-dev
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel
ctest --preset linux-debug
```

CI собирает Linux/Steam Deck в закреплённом официальном Steam Runtime 4 SDK (digest в workflow),
чтобы пакет не зависел от случайного набора библиотек build-машины. Локальная Ubuntu/WSL-проверка
не равнозначна выполнению на Steam Deck. Реальные IMU и управление на Deck нужно проверить на устройстве.

## Проверки перед коммитом

```powershell
.\tools\format-code.ps1 -Check
python tools/check_project.py
python -B -m unittest discover -s tests -p "test_*.py" -v
.\out\build\windows-debug\LevelChecks.exe
.\out\build\windows-debug\CheckChecks.exe
.\out\build\windows-debug\GeneratorChecks.exe
.\out\build\windows-debug\BoardChecks.exe
.\out\build\windows-debug\PlayChecks.exe
.\out\build\windows-debug\ViewChecks.exe
.\out\build\windows-debug\InputChecks.exe
.\out\build\windows-debug\UiChecks.exe
.\out\build\windows-debug\AppChecks.exe
.\out\build\windows-debug\RenderChecks.exe
```

CTest также доступен через preset соответствующей сборки. C++-проверки не требуют настоящих датчиков:
используются временные SDL virtual controllers. Это не проверяет реальную производительность GPU/IMU.

Получение всех исходников после клонирования: `git submodule update --init --recursive`.
Нужные DLL/so и лицензии включаются в пакет, исходники third_party не копируются в историю VulkanTest.

Форматтер для локальных проверок и CI — ровно clang-format 22.1.3. UiChecks запускается через CTest без окна/GPU и проверяет захват мыши настоящим ImGui.
