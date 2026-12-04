# Тесты

| Проверка | Покрытие |
|---|---|
| InputChecks (input_checks.cpp) | Нейтраль, известный угол, калибровка, вертикальная ориентация контроллера, отбрасывание линейного ускорения, deadzone стика, интеграция гироскопа и устойчивость после NaN/Inf |
| InputContractChecks + input_strategy_checks.cpp | Однократные команды, repeat/UI capture, zoom, mouse tilt, потеря фокуса, одна стратегия, disconnect, ручной выбор/отказ/Auto, список подключённых возможностей; виртуальные SDL геймпады со стиком и IMU; motion → stick/motion/Auto и проверка реального SetSensorsEnabled |
| UiInputChecks (ui_input_checks.cpp) | Настоящий headless ImGui frame: фон полноэкранной панели пропускает колесо/короткий drag, widget/popup блокируют колесо; right-drag сохраняет владельца при пересечении UI |
| SwapchainChecks (swapchain_checks.cpp) | Zero/max-zero/dynamic/clamped/rotated extent, requested-size tracking, image-count limits, SurfaceLost/OutOfDate/DeviceLost classification; GPU не нужен |
| CameraChecks (camera_checks.cpp) | Положение виртуального экрана, совпадение угла взгляда с наклоном по обеим осям, устойчивость у предельного угла, высокие стены под стеклом, параллакс, масштаб при разных aspect, привязка камеры к кромке при падении и поворот света комнаты в `BehindGlass`. В Tilt board проверяет вертикальное положение камеры и симметрию встречных наклонов. Также проверяет Auto, ручной режим и отмену pinch. |
| BoardChecks (board_checks.cpp) | Площадь пола без проёмов, общие рёбра пола и скосов, поиск по всему пути сферы против полного перебора, круглые области на полу и стенах, повторное использование меша. Эталонный заезд 0,75 ед. при 10°, порог движения и длина выбега, повтор раскладки с настройками и сохранение заезда при отклонении радиуса. Разгон, выталкивание со старта, остановка без удара, вращение, отскок и удержание мяча стенками, быстрый пролёт/захват цели, отклик наклона после победы, маршрут от старта до победы, валидация `LevelDefinition` (включая границы цели и перекрытие чекпоинтов) и границы случайной раскладки; наклон кромки ямы, удержание падающего мяча в проёме, длительность падения, заполнение и сброс прогресса, смена чекпоинта, возрождение на старте и чекпоинте |
| test_embed_shaders.py | Валидация размера/заголовка SPIR-V, аргументов `NAME=PATH` и генерации C++-массивов шейдеров |
| test_android_package.py | Упаковка APK отклоняет неверные versionName/versionCode, принимает явный override и пишет checksum |
| test_versions.py | Числовая база тега, v/суффиксы, Android versionCode и абсолютный Python, включая virtualenv |
| test_git_policy.py | Во временном Git: актуальный master принят, устаревший PR отклонён, merge master восстанавливает прохождение |
| check_project.py | Нежелательные файлы/распространённые секреты, обязательные документы, Markdown-ссылки, VERSION в CHANGELOG |
| clang-format, actionlint, Gitleaks | Формат собственного кода, корректность workflows, поиск секретов — статические проверки |

```powershell
python -B -m unittest discover -s tests -p "test_*.py" -v
python -B tools/check_project.py
.\tools\format-code.ps1 -Check
.\tools\build-windows.cmd
```

Затем CTest через Visual Studio либо ctest --preset windows-debug в терминале с CMake в PATH.
Для Linux: ctest --preset linux-debug. Release имеет аналогичные presets.

Виртуальные контроллеры создаются на время теста; настоящие IMU не нужны. Это не доказывает
доступность датчиков конкретного телефона/Deck. VulkanTest --smoke рисует 240 кадров и проверяет
ошибки Vulkan validation, если слой включён; это не полноценный UI-тест Settings и не тест физики.
Подпись APK и versionName/versionCode проверяются Android SDK после сборки.
Аппаратная проверка описана в [инструкции установки](releases/README.md).

Тесты MotionState покрывают отсутствующий, будущий и устаревший timestamp, включая свежий
акселерометр при устаревшем гироскопе. --renderer-checks выполняется локально с настоящим GPU:
отрисовка демонстрационных маркеров, дуг и световых столпов, resize с запросом image count 2 → 4 → 2 (с учётом лимитов GPU), повторный shutdown и восстановление контекста. В логе Swapchain/ImGui image counts должны совпадать. Отсутствие validation layer проверяется
отдельным запуском с пустым VK_LAYER_PATH. Это не инъекция всех возможных Vulkan ошибок:
DEVICE_LOST/OUT_OF_MEMORY/SUBOPTIMAL требуют отдельной аппаратной либо fault-injection проверки.
CI запускает actionlint 1.7.12 с проверкой SHA-256 скачанного бинарника; shellcheck отдельно не запускается.

Планировщик extent и классификация SurfaceLost проверены синтетическими входами. Потеря реальной поверхности при vkCreateSwapchainKHR не эмулируется этим тестом; аппаратный smoke проверяет обычный resize и смену image count.
