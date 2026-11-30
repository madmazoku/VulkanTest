# Референс кода

Обновлять вместе с изменениями ответственности, состава модулей и публичных интерфейсов.

| Модуль | Класс / интерфейс | Что делает и зачем |
|---|---|---|
| [main.cpp](../src/main.cpp) | main, diagnostic | Создаёт окно, ведёт цикл приложения, передаёт события одному источнику ввода, показывает диагностический UI и обрабатывает Android pause/resume. |
| [renderer](../src/renderer.h) | initRenderer, beginRendererFrame, renderFrame, shutdownRenderer | Владеет Vulkan instance/device/swapchain и backend ImGui. Проверяет VkResult при создании ресурсов, откатывает частичную инициализацию; shutdownRenderer noexcept и идемпотентен. SUBOPTIMAL кадр презентуется до пересоздания. Validation/debug_utils опциональны, счётчик ошибок атомарный за всю сессию. initRenderer возвращает false при временной потере поверхности. beginRendererFrame откладывает нулевой extent и пересоздаёт Vulkan-backend ImGui при новом swapchain, сохраняя UI/SDL. Пересоздаёт поверхность при потере. Это стартовая обвязка диагностического UI, не универсальный рендерер. |
| [swapchain plan](../src/swapchain_plan.h) | SwapchainPlan, planSwapchain, swapchainResult | Чистая политика requested size / actual extent, лимитов image count и классификации retry/surface loss; не владеет GPU-ресурсами. |
| [input](../src/input.h) | InputSystem | Владеет ровно одной стратегией, делегирует события/getFrame, меняет по явному selectSource либо при отключении устройства (Auto). Недоступный ручной выбор сохраняет текущую стратегию. Добавляет только экранные логические команды. |
| [UI routing](../src/ui_input.h) | uiInputContext, RightDragOwner | После controls учитывает hover текущих items и popup, пропуская фон панели; владелец right-drag сохраняется до отпускания. |
| [контракт данных](../src/input/input_frame.h) | InputFrame, InputUpdate, ButtonState, Action, MotionDiagnostics | Единые tiltX/Y [-1,+1], zoomDelta за кадр и pressed/down/released. Сырые значения IMU и свежесть вынесены отдельно от команд игры. |
| [контракт стратегии](../src/input/input_strategy.h) | IInputStrategy | source, onEvent, getFrame, connected, activate, calibrate, diagnostics. activate вызывается после уничтожения прежней стратегии, чтобы восстановить состояние общего SDL handle. InputSystem не знает конкретную модель устройства. |
| [выбор](../src/input/select_input.cpp) | makeSdlInputStrategy, availableSdlInputSources | Android с доступным акселерометром → телефон; иначе motion-pad → обычный pad → мышь → клавиатура. Принимает optional InputSource: nullopt означает Auto; ручной выбор возвращает nullptr при отсутствии устройства. Перебирает устройства только при выборе; список Settings сканируется при открытии popup. |
| [телефон](../src/input/strategies/phone_input.h) | PhoneInput | Владеет Android SDL Sensor handles, получает IMU-события, оценивает относительный наклон. Класс компилируется только на Android. |
| [геймпад](../src/input/strategies/gamepad_input.h) | GamepadInput | Общая база двух pad-стратегий: владение одним SDL_Gamepad handle, проверка подключения и привязки физических кнопок. Сам по себе не создаётся. |
| [motion-pad](../src/input/strategies/gamepad_motion_input.h) | GamepadMotionInput | Конструируется без включения IMU; activate включает акселерометр/гироскоп, деструктор выключает их. Принимает события, выдаёт наклон и команды контроллера. Подходит DualSense и SDL-совместимому Steam Deck IMU. |
| [pad со стиком](../src/input/strategies/gamepad_stick_input.h) | GamepadStickInput | Преобразует левый стик в виртуальный наклон с мёртвой зоной; датчики не требуются. |
| [мышь](../src/input/strategies/mouse_input.h) | MouseInput | Правое перетаскивание задаёт сохраняемый наклон, колесо — zoom; нейтраль обнуляет наклон. |
| [клавиатура](../src/input/strategies/keyboard_input.h) | KeyboardInput | WASD/стрелки задают наклон; клавиши преобразуются в действия. Учитывает захват клавиатуры UI. |
| [нажатия](../src/input/action_tracker.h) | ActionTracker | Маленький stateful helper: превращает удержание/короткие импульсы в pressed/down/released. |
| [IMU](../src/input/motion_state.h) | MotionState, applyMotionTilt | Хранит образцы/счётчики/возраст, отвергает устаревшие показания, нормирует углы в команды наклона. |
| [оценка наклона](../src/motion.h) | MotionEstimator, Angles, Vec3, stickAxis | Комбинирует гравитацию и гироскоп, задаёт нейтраль. Vec3 — alias glm::vec3; математические примитивы предоставляет GLM. stickAxis — правило мёртвой зоны ввода. |
| [Activity](../android/app/src/main/java/org/vulkantest/app/MainActivity.java) | MainActivity | Минимальное расширение SDLActivity: загружает SDL3/main, передаёт smoke-параметр. |

## Поток данных

```text
SDL events -> одна IInputStrategy -> InputFrame -> диагностический UI / будущая игра
                          ^
               выбор на старте или при потере устройства
```

Потеря фокуса и отсутствие свежего IMU-образца не означают физическое отключение устройства.
Неактивные стратегии не создаются и не опрашиваются. Steam Deck не получает отдельный класс,
пока для него используется тот же SDL API. Абсолютная позиция и устойчивый yaw не вычисляются.

## Инструменты и сборка

- CMakeLists.txt + CMakePresets.json: общий C++-код Windows/Linux/Android, установка runtime-пакетов.
- VERSION + tools/version.py: числовая база, tag/prerelease, версия приложения и Android versionCode.
- tools/package_desktop.py: CMake install в новый staging-каталог, архив и SHA-256.
- tools/create-signing-key.py: однократное создание локального ключа без вывода паролей.
- tools/upload-signing-secrets.py: передача ключа/паролей в GitHub Secrets через stdin.
- tools/check_master.py: проверка настоящего PR head, а не синтетического merge-коммита Actions.
- tools/check_project.py: необходимые документы, локальные ссылки, запрещённые файлы/распространённые токены.
- out/configure-github.py: временный локальный скрипт включения защиты master после первого успешного CI; не входит в Git, по умолчанию dry run.
- tests: C++-математика/виртуальные SDL-контроллеры; Python-версии и реальная Git-проверка в изолированном fixture.
- workflows/build.yml: переиспользуемые три платформенные сборки; ci.yml: проверки PR; release.yml: выпуск по тегу.

`tools/package_android.py` проверяет версию по output-metadata.json собранного APK и независимо сверяет versionCode с VERSION/явным override, затем копирует пакет/SHA-256 в out/releases. `tools/build-android.cmd` вызывает его после успешной сборки.

UI строит controls до poll и выводит только текущий InputFrame. RightDragOwner хранит владельца жеста; allowMouseDrag пропускает его motion через UI, не пропуская захваченное колесо.
