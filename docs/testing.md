# Тесты

| Проверка | Покрытие |
|---|---|
| InputChecks (input_checks.cpp) | Нейтраль, известный угол, калибровка, вертикальная ориентация контроллера, отбрасывание линейного ускорения, deadzone стика, невозможность инициализации только по гироскопу |
| InputContractChecks + input_strategy_checks.cpp | Однократные команды, repeat/UI capture, zoom, mouse tilt, потеря фокуса, одна стратегия, disconnect, ручной выбор/отказ/Auto, список подключённых возможностей; виртуальные SDL геймпады со стиком и IMU |
| test_versions.py | Числовая база тега, v/суффиксы, порядок и границы Android versionCode |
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
