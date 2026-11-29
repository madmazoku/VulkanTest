# VulkanTest

Учебный C++20-проект собственного небольшого движка: Vulkan, SDL3, GLM и диагностический UI ImGui.
Сейчас проверяет относительный наклон телефона/DualSense, стик, мышь и клавиатуру. Физики шарика пока нет.

**[Индекс документации](docs/README.md)** · [Папки проекта](docs/structure.md) · [Референс кода](docs/code-reference.md) ·
[Разработка](docs/development.md) · [Релизы и установка](docs/releases/README.md) · [GitHub/PR](docs/github.md)

## Получить исходники

```text
git clone --recurse-submodules https://github.com/madmazoku/VulkanTest.git
```

SDL, ImGui и GLM находятся в third_party как submodules с закреплёнными коммитами.
При уже существующем клоне: git submodule update --init --recursive.

## Visual Studio 2026 / Windows

Открыть корень VulkanTest через File → Open → Folder. Выбрать Windows x64 Debug,
startup item VulkanTest.exe и нажать F5. Требуются Desktop C++, CMake/Ninja, Windows SDK,
Vulkan SDK и Python 3.10+ для инструментов. [Подробности сборки](docs/building.md).

```powershell
.\tools\build-windows.cmd
.\out\build\windows-debug\VulkanTest.exe
```

## Телефон Android

Нужны Android SDK/NDK и Java; версии закреплены в [инструкции](docs/building.md).
Телефон подключить с разрешённой USB debugging и разблокировать.

```powershell
.\tools\build-android.cmd
.\tools\run-android.cmd
```

На телефоне приложение называется **VulkanTest** и запускается из списка приложений без компьютера.
Только запуск с PC: adb shell am start -n org.vulkantest.app/.MainActivity.
Готовые подписанные APK будут в GitHub Releases после разрешённого push релизного тега.

## Управление и архитектура

На старте выбирается одна стратегия: телефон → motion-геймпад → обычный геймпад → мышь → клавиатура.
После потери устройства выбор повторяется. Остальные стратегии не опрашиваются. Экран показывает
только активное устройство, его команды и IMU-диагностику. Calibrate / neutral задаёт нейтраль;
Settings выбирает источник ввода (Auto или вручную) и чувствительность; Map/Zoom пока демонстрируют действия.
Подключить контроллер до запуска. Мышь — правое перетаскивание/колесо, клавиатура — WASD/стрелки.
[Полные привязки и установка релизов](docs/releases/README.md).

GLM обеспечивает векторную математику, наш MotionEstimator — обработку датчиков и калибровку.
Абсолютная позиция и устойчивый yaw не вычисляются. Steam Deck имеет Linux preset/CI-сборку,
но реальная доступность IMU требует проверки на устройстве.

## Перед коммитом

```powershell
.\tools\format-code.ps1 -Check
python tools/check_project.py
python -B -m unittest discover -s tests -p "test_*.py" -v
```

Также собрать desktop/CTest и Android. [Правила разработки](docs/development.md) требуют поддерживать
референс и руководства вместе с кодом. Ключи находятся локально в Git-ignored signing/;
резервную копию хранить отдельно. В публичный репозиторий они не попадают.

Основная ветка master. Изменения через PR, содержащий текущий master и прошедший CI;
[репозиторный навык add-to-master](.agents/skills/add-to-master/SKILL.md) описывает процедуру.
Release теги сверяются с числовой основой VERSION, например v0.1.0-dev1 при VERSION=0.1.0.
[Changelog](CHANGELOG.md).
