cmake_minimum_required(VERSION 3.24)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" VULKANTEST_BASE_VERSION LIMIT_COUNT 1)
project(VulkanTest VERSION ${VULKANTEST_BASE_VERSION} LANGUAGES C CXX)
set(VULKANTEST_VERSION "" CACHE STRING "Optional full version override; empty uses VERSION")
if(VULKANTEST_VERSION STREQUAL "")
    set(VULKANTEST_VERSION "${VULKANTEST_BASE_VERSION}")
endif()
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/version.py"
    --version "${VULKANTEST_VERSION}" --json
    RESULT_VARIABLE _version_result OUTPUT_VARIABLE _version_json ERROR_VARIABLE _version_error
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _version_result EQUAL 0)
    message(FATAL_ERROR "Invalid VULKANTEST_VERSION: ${_version_error}")
endif()
string(JSON VULKANTEST_VERSION GET "${_version_json}" version)
configure_file(src/version.h.in generated/vulkantest_version.h @ONLY)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(VULKANTEST_VALIDATION "Enable Vulkan validation on desktop debug builds" ON)
option(VULKANTEST_TESTS "Build input math checks" ON)
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sdl/CMakeLists.txt")
    message(FATAL_ERROR "Run git submodule update --init --recursive first")
endif()
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/sdl EXCLUDE_FROM_ALL)
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glm EXCLUDE_FROM_ALL)
if(ANDROID)
    find_library(VULKAN_LIBRARY vulkan REQUIRED)
    add_library(Vulkan::Vulkan INTERFACE IMPORTED)
    set_property(TARGET Vulkan::Vulkan PROPERTY INTERFACE_LINK_LIBRARIES "${VULKAN_LIBRARY}")
else()
    # A running IDE can retain the environment from before SDK installation.
    if(WIN32 AND NOT DEFINED ENV{VULKAN_SDK})
        file(GLOB _vulkan_sdks LIST_DIRECTORIES true "C:/VulkanSDK/*")
        list(SORT _vulkan_sdks COMPARE NATURAL ORDER DESCENDING)
        foreach(_sdk IN LISTS _vulkan_sdks)
            if(EXISTS "${_sdk}/Include/vulkan/vulkan.h")
                set(ENV{VULKAN_SDK} "${_sdk}")
                break()
            endif()
        endforeach()
    endif()
    find_package(Vulkan REQUIRED)
endif()
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp ${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp
)
set_target_properties(imgui PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3 Vulkan::Vulkan)
# One library per folder of src/. tools/check_project.py checks which folder may include which.
function(add_module name)
    cmake_parse_arguments(PARSE_ARGV 1 _module "" "" "SOURCES;LIBRARIES")
    add_library(${name} STATIC ${_module_SOURCES})
    set_target_properties(${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(${name} PUBLIC src)
    target_link_libraries(${name} PUBLIC glm::glm-header-only ${_module_LIBRARIES})
    target_compile_definitions(${name} PUBLIC GLM_FORCE_CTOR_INIT)
    if(NOT MSVC)
        # Fused multiply-add would build a different maze from the same seed on ARM.
        target_compile_options(${name} PRIVATE -ffp-contract=off)
    endif()
endfunction()
add_module(vulkantest_level SOURCES
    src/level/altar.cpp
    src/level/altar_artwork.cpp
    src/level/altar_runes.cpp
    src/level/board_object.cpp
    src/level/body_shape.cpp
    src/level/builtin_levels.cpp
    src/level/area_fill.cpp
    src/level/area_outline.cpp
    src/level/cell_fill.cpp
    src/level/contour.cpp
    src/level/floor_seat.cpp
    src/level/geometry2d.cpp
    src/level/object_behavior.cpp
    src/level/outline.cpp
    src/level/pit.cpp
    src/level/planter.cpp
    src/level/shaft_fill.cpp)
add_module(vulkantest_check SOURCES
    src/check/level_check.cpp
    LIBRARIES vulkantest_level)
add_module(vulkantest_generator SOURCES
    src/generator/blob.cpp
    src/generator/gravel_patches.cpp
    src/generator/maze_layout.cpp
    src/generator/maze_rooms.cpp
    src/generator/outline_tracer.cpp
    src/generator/random_level.cpp
    LIBRARIES vulkantest_check)
add_module(vulkantest_board SOURCES
    src/board/area_mesh.cpp
    src/board/fillet.cpp
    src/board/floor_grid.cpp
    src/board/floor_mesh.cpp
    src/board/material_map.cpp
    src/board/mesh.cpp
    src/board/mesh_builder.cpp
    src/board/seat_mesh.cpp
    src/board/terrain_relief.cpp
    src/board/triangle_grid.cpp
    src/board/wall_footprint.cpp
    src/board/wall_mesh.cpp
    LIBRARIES vulkantest_level)
add_module(vulkantest_play SOURCES
    src/play/ball_contacts.cpp
    src/play/ball_site.cpp
    src/play/grass_trail.cpp
    src/play/simulation.cpp
    LIBRARIES vulkantest_board)
add_module(vulkantest_view SOURCES
    src/view/altar_pulses.cpp
    src/view/altar_sites.cpp
    src/view/board_drawing.cpp
    src/view/camera.cpp
    src/view/garden_grid.cpp
    src/view/lava_flash.cpp
    src/view/lava_light.cpp
    src/view/shadow_projection.cpp
    src/view/sky_motion.cpp
    src/view/visibility.cpp
    LIBRARIES vulkantest_play)
add_module(vulkantest_input SOURCES
    src/input/input_system.cpp
    src/input/motion.cpp
    src/input/motion_state.cpp
    src/input/select_input.cpp
    src/input/source_info.cpp
    src/input/strategies/device_motion_input.cpp
    src/input/strategies/gamepad_input.cpp
    src/input/strategies/gamepad_motion_input.cpp
    src/input/strategies/gamepad_stick_input.cpp
    src/input/strategies/keyboard_input.cpp
    src/input/strategies/mouse_input.cpp)
target_link_libraries(vulkantest_input PRIVATE SDL3::SDL3)
# Use a host compiler even when targeting Android. Embed the generated SPIR-V in the executable/library.
file(GLOB _ndk_shader_bins LIST_DIRECTORIES true "${CMAKE_ANDROID_NDK}/shader-tools/*")
find_program(VULKANTEST_GLSLC glslc
    HINTS ${_ndk_shader_bins} "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
    NO_CMAKE_FIND_ROOT_PATH)
find_program(VULKANTEST_GLSLANG NAMES glslangValidator glslang
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin" NO_CMAKE_FIND_ROOT_PATH)
if(VULKANTEST_GLSLC)
    set(_shader_compiler "${VULKANTEST_GLSLC}" --target-env=vulkan1.0)
elseif(VULKANTEST_GLSLANG)
    set(_shader_compiler "${VULKANTEST_GLSLANG}" -V --target-env vulkan1.0)
else()
    message(FATAL_ERROR "Install glslc or glslangValidator to build the Vulkan board shaders")
endif()
set(_shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(_shader_header "${_shader_dir}/board_shaders.h")
set(_shader_sources
    boardVertex=board.vert
    boardFragment=board.frag
    beaconFragment=beacon.frag
    lavaGlowFragment=lava_glow.frag
    ballLightFragment=ball_light.frag
    shadowVertex=shadow.vert
    visibilityVertex=visibility.vert
    visibilityFragment=visibility.frag
    fullscreenVertex=fullscreen.vert
    skyFragment=sky.frag
    contactVertex=contact.vert
    contactFragment=contact.frag
    contactBlurFragment=contact_blur.frag
    heatHazeFragment=heat_haze.frag
    bloomDownFragment=bloom_down.frag
    bloomUpFragment=bloom_up.frag
    fogAgeFragment=fog_age.frag)
file(GLOB _shader_includes CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders/*.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/src/shared/*.h")
set(_shader_commands)
set(_shader_inputs)
set(_shader_outputs)
set(_shader_embeds)
foreach(_shader IN LISTS _shader_sources)
    string(REPLACE "=" ";" _shader_parts "${_shader}")
    list(GET _shader_parts 0 _shader_name)
    list(GET _shader_parts 1 _shader_file)
    set(_shader_source "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders/${_shader_file}")
    set(_shader_binary "${_shader_dir}/${_shader_file}.spv")
    list(APPEND _shader_commands COMMAND ${_shader_compiler} "${_shader_source}" -o "${_shader_binary}")
    list(APPEND _shader_inputs "${_shader_source}")
    list(APPEND _shader_outputs "${_shader_binary}")
    list(APPEND _shader_embeds "${_shader_name}=${_shader_binary}")
endforeach()
add_custom_command(OUTPUT "${_shader_header}"
    BYPRODUCTS ${_shader_outputs}
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_shader_dir}"
    ${_shader_commands}
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_shaders.py"
        "${_shader_header}" ${_shader_embeds}
    DEPENDS ${_shader_inputs} ${_shader_includes} tools/embed_shaders.py
    VERBATIM)
set(_turf_header "${CMAKE_CURRENT_BINARY_DIR}/generated/turf_data.h")
set(_altar_outline "${CMAKE_CURRENT_BINARY_DIR}/generated/altar_outline.h")
add_custom_command(OUTPUT "${_turf_header}" "${_altar_outline}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/bake_turf.py" "${_turf_header}" "${_altar_outline}"
    DEPENDS tools/bake_turf.py tools/bake_common.py tools/bake_garden.py tools/bake_stone.py tools/bake_altars.py tools/bake_ball.py
            src/shared/altar_shape.h src/shared/texture_layers.h
    VERBATIM)
add_custom_target(vulkantest_textures DEPENDS "${_turf_header}" "${_altar_outline}")
add_dependencies(vulkantest_level vulkantest_textures)
target_include_directories(vulkantest_level PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_module(vulkantest_render SOURCES
    src/render/bloom.cpp
    src/render/board_renderer.cpp
    src/render/contact_map.cpp
    src/render/frame_capture.cpp
    src/render/interface_renderer.cpp
    src/render/level_buffer.cpp
    src/render/renderer.cpp
    src/render/scene_data.cpp
    src/render/scene_pass.cpp
    src/render/shadow_map.cpp
    src/render/shape_buffer.cpp
    src/render/sky_texture.cpp
    src/render/swapchain.cpp
    src/render/turf_texture.cpp
    src/render/visibility_mask.cpp
    src/render/vk/color_target.cpp
    src/render/vk/descriptors.cpp
    src/render/vk/gpu_timer.cpp
    src/render/vk/graphics_device.cpp
    src/render/vk/pipeline.cpp
    src/render/vk/pipeline_cache.cpp
    src/render/vk/render_pass.cpp
    src/render/vk/resources.cpp
    "${_shader_header}"
    LIBRARIES vulkantest_view imgui)
add_dependencies(vulkantest_render vulkantest_textures)
target_include_directories(vulkantest_render PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(VULKANTEST_VALIDATION AND NOT ANDROID)
    target_compile_definitions(vulkantest_render PRIVATE $<$<CONFIG:Debug>:VULKANTEST_VALIDATION>)
endif()
add_module(vulkantest_ui SOURCES
    src/ui/diagnostics.cpp
    src/ui/display_location.cpp
    src/ui/frame_timings.cpp
    src/ui/game_menu.cpp
    src/ui/loading_indicator.cpp
    src/ui/menu_widgets.cpp
    src/ui/physics_panel.cpp
    src/ui/run_hud.cpp
    src/ui/settings_panel.cpp
    LIBRARIES vulkantest_view vulkantest_input imgui)
target_include_directories(vulkantest_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(APP_SOURCES
    src/app/application.cpp
    src/app/application_modes.cpp
    src/app/ball_haptics.cpp
    src/app/board_loader.cpp
    src/app/budget_profile.cpp
    src/app/check_scenes.cpp
    src/app/game_session.cpp
    src/app/launch_options.cpp
    src/app/main.cpp
    src/app/renderer_checks.cpp
    src/app/renderer_host.cpp
    src/app/touch_routing.cpp)
if(ANDROID)
    add_library(VulkanTest SHARED ${APP_SOURCES})
    set_target_properties(VulkanTest PROPERTIES OUTPUT_NAME main)
else()
    add_executable(VulkanTest ${APP_SOURCES})
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT VulkanTest)
    # Copy version metadata only when the executable has successfully linked.
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/vulkantest-build.json"
         CONTENT "{\"version\": \"@VULKANTEST_VERSION@\"}\n" @ONLY)
    add_custom_command(TARGET VulkanTest POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_BINARY_DIR}/generated/vulkantest-build.json"
            "$<TARGET_FILE_DIR:VulkanTest>/vulkantest-build.json"
        VERBATIM)
    add_custom_command(TARGET VulkanTest POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:VulkanTest>)
endif()
target_link_libraries(VulkanTest PRIVATE vulkantest_generator vulkantest_render vulkantest_ui)
if(VULKANTEST_TESTS AND NOT ANDROID)
    enable_testing()
    # One program per module, built from tests/<module>. It can run a single topic: BoardChecks wall-profile
    function(add_checks module)
        cmake_parse_arguments(PARSE_ARGV 1 _checks "" "" "SOURCES;LIBRARIES")
        string(TOLOWER ${module} _folder)
        set(_program ${module}Checks)
        file(GLOB _topics CONFIGURE_DEPENDS tests/${_folder}/*.cpp)
        add_executable(${_program} ${_topics} ${_checks_SOURCES})
        target_include_directories(${_program} PRIVATE src tests)
        target_link_libraries(${_program} PRIVATE ${_checks_LIBRARIES})
        add_test(NAME ${_program} COMMAND ${_program})
        add_dependencies(checks ${_program})
    endfunction()
    add_custom_target(checks)
    add_checks(Level LIBRARIES vulkantest_check)
    add_checks(Check LIBRARIES vulkantest_check)
    add_checks(Generator LIBRARIES vulkantest_generator)
    add_checks(Board LIBRARIES vulkantest_generator vulkantest_view)
    add_checks(Play LIBRARIES vulkantest_generator vulkantest_play)
    add_checks(View LIBRARIES vulkantest_generator vulkantest_view)
    add_checks(Input SOURCES src/app/ball_haptics.cpp LIBRARIES vulkantest_input vulkantest_play SDL3::SDL3)
    add_checks(Ui LIBRARIES vulkantest_ui)
    add_checks(Render LIBRARIES vulkantest_render)
    add_checks(App
        SOURCES src/app/board_loader.cpp src/app/budget_profile.cpp src/app/game_session.cpp src/app/launch_options.cpp
        LIBRARIES vulkantest_generator vulkantest_view SDL3::SDL3)
endif()
foreach(_target
    VulkanTest vulkantest_level vulkantest_check vulkantest_generator vulkantest_board vulkantest_play
    vulkantest_view vulkantest_input vulkantest_render vulkantest_ui
    LevelChecks CheckChecks GeneratorChecks BoardChecks PlayChecks ViewChecks InputChecks UiChecks RenderChecks AppChecks)
    if(TARGET ${_target})
        if(MSVC)
            target_compile_options(${_target} PRIVATE /W4 /utf-8)
        else()
            target_compile_options(${_target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        # Set by CI. An environment variable reaches the CMake that Gradle runs, too.
        if("$ENV{VULKANTEST_STRICT}" STREQUAL "ON")
            set_target_properties(${_target} PROPERTIES COMPILE_WARNING_AS_ERROR ON)
        endif()
    endif()
endforeach()

# Runtime packages contain only the executable, runtime dependencies, assets and licenses.
if(NOT ANDROID)
    set_target_properties(VulkanTest PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
    install(TARGETS VulkanTest SDL3-shared RUNTIME DESTINATION . LIBRARY DESTINATION lib)
    install(FILES "$<TARGET_FILE_DIR:VulkanTest>/vulkantest-build.json" DESTINATION .)
    # assets/runtime is also the Android asset root; shaders and notes are not runtime files.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/runtime")
        install(DIRECTORY assets/runtime/ DESTINATION assets)
    endif()
    install(FILES third_party/sdl/LICENSE.txt DESTINATION licenses RENAME SDL.txt)
    install(FILES third_party/imgui/LICENSE.txt DESTINATION licenses RENAME imgui.txt)
    install(FILES third_party/glm/copying.txt DESTINATION licenses RENAME glm.txt)
    if(WIN32)
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
        include(InstallRequiredSystemLibraries)
    else()
        install(PROGRAMS tools/launch-steamdeck.sh DESTINATION . RENAME launch.sh)
    endif()
endif()
