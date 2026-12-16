# VulkanTest

Первое игровое поле учебного C++20-движка на Vulkan, SDL3 и GLM. Наклоняй шахматную площадку,
проведи футбольный шарик по случайному лабиринту до золотого кольца и дай ему остановиться
в центре. За стенами видны звёзды, а световые столпы помогают найти чекпоинты и цель.
[Как работает туман войны](docs/controls.md#туман-войны).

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
После потери устройства выбор повторяется. Кнопка Menu ставит игру на паузу. В меню можно
выбрать конкретное устройство и режим камеры, настроить максимальный наклон, посмотреть InputFrame, перезапустить попытку
или сгенерировать новое расположение маркеров. Кнопка Neutral выравнивает управление.
Подключить контроллер до запуска. Мышь задаёт наклон правым перетаскиванием и меняет масштаб колесом.
На клавиатуре WASD или стрелки задают наклон.
Удержание клавиши постепенно усиливает наклон, отпускание плавно возвращает его к нулю.
На сенсорном экране разведи два пальца на поле для приближения к шарику или сведи для отдаления.
Источник ввода и камера отдельно стартуют в Auto. Встроенные датчики и собственный дисплей
включают вид «за стеклом» с параллаксом. [Привязки и выбор камеры](docs/controls.md).

Симуляция считает поле с шагом 1/120 с. Она выдаёт позу шарика, применённый наклон и состояние
цели. Vulkan рисует этот снимок, а ImGui выводит меню и диагностику. GLM обеспечивает математику.
MotionEstimator обрабатывает датчики и калибровку.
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
Release теги сверяются с числовой основой VERSION, например v0.4.0-dev1 при VERSION=0.4.0.
[Changelog](CHANGELOG.md).
