# Референс кода

Обновлять вместе с изменениями ответственности, состава модулей и публичных интерфейсов.

| Модуль | Класс / интерфейс | Что делает и зачем |
|---|---|---|
| [main.cpp](../src/main.cpp) | main | Связывает SDL, InputSystem, GameMenu и BoardSimulation. Накапливает время для шагов 120 Гц и интерполирует позу шарика и наклон поля для отрисовки. Обрабатывает масштаб от стратегий и pinch, команды меню для генерации раскладки и смену камеры при изменениях ввода или дисплея. Обрабатывает Android pause/resume. |
| [состояние мира](../src/board_world.h) | LevelDefinition, BoardPhysicsSettings, BoardHole, BoardCheckpoint, BoardMaterialRegion, WorldFrame, BallState | Описание поля, постоянные областей материала, параметры качения и снимок симуляции. Положение и ориентация шарика передаются вместе с линейной и угловой скоростями, наклоном, прогрессом финиша и состоянием чекпоинтов и точкой начала падения. |
| [меш поля](../src/board_mesh.h) | BoardMesh, BoardMeshTriangle | Хранит вершины и индексированные треугольники пола, скосов, открытых горловин и бортиков. Сетка по XY ускоряет поиск. candidates возвращает уникальные индексы треугольников, пересекающих объём движения сферы по ограничивающим параллелепипедам. materialAt выбирает материал в точке по координатам поверхности. |
| [симуляция поля](../src/board_simulation.h) | BoardSimulation, makePrototypeLevel, makeRandomLevel | Хранит общий неизменяемый BoardMesh, пересобирает его при смене геометрии или участков материала, владеет состоянием мира и валидирует инварианты `LevelDefinition` при `reset` (включая границы цели и отсутствие перекрытий чекпоинтов с целью и друг другом), зажимая старт внутрь поля. При повторе с новыми параметрами проверяет, что шарик помещается на исходном старте. Применяет гравитацию, сопротивление качению, отталкивание от старта, наклон кромки ямы, стенки и захват цели; после победы сохраняет отклик наклона доски при зафиксированном мяче. Интегрирует позу мяча при качении без проскальзывания. Прототип опускает шарик на кромке ямы, удерживает падающий мяч в цилиндре проёма и возвращает на последний чекпоинт или старт через 1,2 секунды. Засчитывает чекпоинт после непрерывной выдержки. Случайный старт и цель размещаются с зазором от ям и чекпоинтов. |
| [камера](../src/board_camera.h) | BoardView, BoardCamera, makeBoardCamera, resolveCamera | В режиме Behind glass задаёт плоскость экрана над геометрией уровня, строит внеосевую проекцию через её углы из условного положения глаза и переводит направление света комнаты и вектор верха в систему устройства. В нейтрали кадрирует шарик. Tilt board поворачивает доску по игровому наклону, камера смотрит вдоль мировой оси Z. Во время падения обе камеры остаются над местом входа в яму. |
| [дисплей](../src/display_location.cpp) | windowDisplayLocation | Определяет вывод на встроенную панель через Android Activity или активный Linux DRM-коннектор. Неоднозначный вывод даёт Unknown. |
| [жест](../src/pinch_zoom.h) | PinchZoom | Хранит контакты сенсорного экрана и преобразует изменение расстояния между двумя пальцами в коэффициент масштаба. |
| [отрисовка поля](../src/board_renderer.h) | BoardRenderer | Некопируемый владелец ресурсов сцены: `init`/`destroy` держат общую геометрию, uniform-буфер и направленную shadow map на время жизни `VkDevice`; `createPipelines`/`destroyPipelines` пересоздают `opaquePipeline_` (с back-face culling) и `overlayPipeline_` (без culling для объёмных маяков) под `VkRenderPass` swapchain. `prepare` один раз за кадр рассчитывает позу сцены, обновляет UBO и строит карту теней до основного прохода; `draw` рисует перспективную сцену с наклоном доски или переведённым в устройство светом комнаты, процедурным шахматным полом, PCF-тенями и затенением ниже плоскости пола. Основной проход и карта теней используют треугольники BoardMesh. При смене меша рендер загружает те же треугольники с отдельными нормалями граней. Круглые области материала вычисляются по тем же координатам поверхности, что и в materialAt. Полупрозрачный проход рисует кольца, стрелки, дуги прогресса и столпы света по данным LevelDefinition и WorldFrame. |
| [меню игры](../src/game_menu.h) | GameMenu, MenuCommands | Рисует интерактивные контролы до `poll`, затем неинтерактивную сводку `InputFrame`/`Sensor details` и масштабируемые по DPI подсказки управления и состояния цели. Отдаёт команды смены источника, калибровки, настройки наклона и перезапуска главному циклу. Редактирует параметры физики до применения и показывает живые замеры вне меню. |
| [renderer](../src/renderer.h) | initRenderer, beginRendererFrame, renderFrame, shutdownRenderer | Владеет Vulkan instance/device/swapchain и backend ImGui. Проверяет VkResult при создании ресурсов, откатывает частичную инициализацию; shutdownRenderer noexcept и идемпотентен. SUBOPTIMAL кадр презентуется до пересоздания. Validation/debug_utils опциональны, счётчик ошибок атомарный за всю сессию. initRenderer возвращает false при временной потере поверхности. beginRendererFrame откладывает нулевой extent и пересоздаёт Vulkan-backend ImGui и пайплайны `BoardRenderer` при новом swapchain без перевыделения геометрии и shadow map. Создаёт depth buffer с полной синхронизацией subpass dependency, вызывает `BoardRenderer::prepare` перед основным проходом и рисует сцену перед слоем ImGui. |
| [swapchain plan](../src/swapchain_plan.h) | SwapchainPlan, planSwapchain, swapchainResult | Чистая политика requested size / actual extent, лимитов image count и классификации retry/surface loss; не владеет GPU-ресурсами. |
| [input](../src/input.h) | InputSystem | Владеет ровно одной стратегией, делегирует события/getFrame, меняет по явному selectSource либо при отключении устройства (Auto). Недоступный ручной выбор сохраняет текущую стратегию. Добавляет только экранные логические команды. |
| [UI routing](../src/ui_input.h) | uiInputContext, RightDragOwner | После controls учитывает hover текущих items и popup, пропуская фон панели; владелец right-drag сохраняется до отпускания. |
| [контракт данных](../src/input/input_frame.h) | InputFrame, InputUpdate, ButtonState, Action, MotionDiagnostics | Единые tiltX/Y [-1,+1], zoomDelta, pressed/down/released, физический угол для камеры, принадлежность IMU корпусу и номер активного геймпада. Сырые значения IMU и свежесть вынесены отдельно от команд игры. |
| [контракт стратегии](../src/input/input_strategy.h) | IInputStrategy | source, onEvent, getFrame, connected, activate, calibrate, diagnostics. activate вызывается после уничтожения прежней стратегии, чтобы восстановить состояние общего SDL handle. InputSystem не знает конкретную модель устройства. |
| [выбор](../src/input/select_input.cpp) | makeSdlInputStrategy, availableSdlInputSources | Android с доступным акселерометром → телефон; иначе motion-pad → обычный pad → мышь → клавиатура. Принимает optional InputSelection с типом и номером устройства. nullopt означает Auto; ручной выбор возвращает nullptr при отсутствии устройства. Перебирает устройства только при выборе; список Settings сканируется при открытии popup. |
| [телефон](../src/input/strategies/phone_input.h) | PhoneInput | Владеет Android SDL Sensor handles, получает IMU-события, оценивает относительный наклон. Класс компилируется только на Android. |
| [геймпад](../src/input/strategies/gamepad_input.h) | GamepadInput | Общая база двух pad-стратегий: владение одним SDL_Gamepad handle, проверка подключения и привязки физических кнопок. Сам по себе не создаётся. |
| [motion-pad](../src/input/strategies/gamepad_motion_input.h) | GamepadMotionInput | Конструируется без включения IMU; activate включает акселерометр/гироскоп, деструктор выключает их. Принимает события, выдаёт наклон и команды контроллера. Подходит DualSense и SDL-совместимому Steam Deck IMU. |
| [pad со стиком](../src/input/strategies/gamepad_stick_input.h) | GamepadStickInput | Преобразует левый стик в виртуальный наклон с мёртвой зоной; датчики не требуются. |
| [мышь](../src/input/strategies/mouse_input.h) | MouseInput | Правое перетаскивание задаёт сохраняемый наклон, колесо — zoom; нейтраль обнуляет наклон. |
| [клавиатура](../src/input/strategies/keyboard_input.h) | KeyboardInput | WASD/стрелки постепенно доводят каждую ось от нуля до полного наклона за 0,5 с. Возврат к нулю при отпускании или торможении противоположной клавишей ускорен до 0,3 с. Одновременные противоположные клавиши задают нейтраль. Калибровка, потеря фокуса и захват клавиатуры UI сбрасывают наклон сразу. |
| [нажатия](../src/input/action_tracker.h) | ActionTracker | Маленький stateful helper: превращает удержание/короткие импульсы в pressed/down/released. |
| [IMU](../src/input/motion_state.h) | MotionState, applyMotionTilt | Хранит образцы/счётчики/возраст, отвергает устаревшие показания, нормирует углы в команды наклона. |
| [оценка наклона](../src/motion.h) | MotionEstimator, Angles, Vec3, stickAxis | Комбинирует гравитацию и гироскоп, задаёт нейтраль. Vec3 — alias glm::vec3; математические примитивы предоставляет GLM. stickAxis — правило мёртвой зоны ввода. |
| [Activity](../android/app/src/main/java/org/vulkantest/app/MainActivity.java) | MainActivity | Минимальное расширение SDLActivity: загружает SDL3/main, передаёт smoke-параметр и тип дисплея окна по запросу игровой камеры. |

## Поток данных

```text
SDL events -> одна IInputStrategy -> InputFrame -> GameMenu + BoardSimulation (120 Гц) -> WorldFrame -> BoardRenderer
                          ^
               выбор на старте или при потере устройства
```

Потеря фокуса и отсутствие свежего IMU-образца не означают физическое отключение устройства.
Неактивные стратегии не создаются и не опрашиваются. Steam Deck не получает отдельный класс,
пока для него используется тот же SDL API. Абсолютная позиция и устойчивый yaw не вычисляются.

## Инструменты и сборка

- CMakeLists.txt + CMakePresets.json: общий C++-код Windows/Linux/Android, сборка шейдеров и установка runtime-пакетов (`assets/runtime` → `assets`).
- tools/embed_shaders.py: проверка выравнивания и заголовка SPIR-V и генерация C++-массивов шейдеров (`board.vert`, `board.frag`, `shadow.vert`).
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
