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
# One input library is used by the app and the contract checks.
set(INPUT_SOURCES
    src/input.cpp
    src/motion.cpp
    src/input/motion_state.cpp
    src/input/select_input.cpp
    src/input/strategies/gamepad_input.cpp
    src/input/strategies/gamepad_motion_input.cpp
    src/input/strategies/gamepad_stick_input.cpp
    src/input/strategies/keyboard_input.cpp
    src/input/strategies/mouse_input.cpp
    src/input/strategies/device_motion_input.cpp
)
add_library(vulkantest_input STATIC ${INPUT_SOURCES})
set_target_properties(vulkantest_input PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(vulkantest_input PUBLIC src)
target_link_libraries(vulkantest_input PUBLIC glm::glm-header-only PRIVATE SDL3::SDL3)
target_compile_definitions(vulkantest_input PUBLIC GLM_FORCE_CTOR_INIT)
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
    DEPENDS ${_shader_inputs} src/shader_interface.h assets/shaders/board_scene.glsl assets/shaders/night_sky.glsl
        assets/shaders/color_space.glsl assets/shaders/optical_material.glsl assets/shaders/football.glsl
        assets/shaders/indirect_light.glsl assets/shaders/diffuse_source.glsl
        assets/shaders/garden.glsl assets/shaders/lava_light.glsl assets/shaders/masonry.glsl
        assets/shaders/altar.glsl tools/embed_shaders.py
    VERBATIM)
set(_turf_header "${CMAKE_CURRENT_BINARY_DIR}/generated/turf_data.h")
add_custom_command(OUTPUT "${_turf_header}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/bake_turf.py" "${_turf_header}"
    DEPENDS tools/bake_turf.py
    VERBATIM)
add_library(vulkantest_world STATIC src/wall_footprint.cpp src/maze_layout.cpp src/visibility.cpp src/board_simulation.cpp src/board_mesh.cpp src/ball_contacts.cpp src/floor_pattern.cpp src/grass_trail.cpp)
set_target_properties(vulkantest_world PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(vulkantest_world PUBLIC src)
target_link_libraries(vulkantest_world PUBLIC glm::glm-header-only)
target_compile_definitions(vulkantest_world PUBLIC GLM_FORCE_CTOR_INIT)
if(NOT MSVC)
    # Fused multiply-add would build a different maze from the same seed on ARM.
    target_compile_options(vulkantest_world PRIVATE -ffp-contract=off)
endif()
set(APP_SOURCES src/frame_timings.cpp src/ball_haptics.cpp src/main.cpp src/renderer.cpp src/frame_capture.cpp src/scene_pass.cpp src/color_target.cpp src/contact_map.cpp src/board_renderer.cpp src/visibility_mask.cpp src/board_visual_geometry.cpp src/board_camera.cpp src/display_location.cpp src/game_menu.cpp "${_shader_header}"
    src/turf_texture.cpp "${_turf_header}")
if(ANDROID)
    add_library(VulkanTest SHARED ${APP_SOURCES})
    set_target_properties(VulkanTest PROPERTIES OUTPUT_NAME main)
else()
    add_executable(VulkanTest ${APP_SOURCES})
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT VulkanTest)
    add_custom_command(TARGET VulkanTest POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:VulkanTest>)
endif()
target_link_libraries(VulkanTest PRIVATE imgui vulkantest_input vulkantest_world)
target_include_directories(VulkanTest PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(VULKANTEST_VALIDATION AND NOT ANDROID)
    target_compile_definitions(VulkanTest PRIVATE $<$<CONFIG:Debug>:VULKANTEST_VALIDATION>)
endif()
if(VULKANTEST_TESTS AND NOT ANDROID)
    enable_testing()
    add_executable(InputChecks tests/input_checks.cpp src/motion.cpp)
    target_include_directories(InputChecks PRIVATE src)
    target_link_libraries(InputChecks PRIVATE glm::glm-header-only)
    target_compile_definitions(InputChecks PRIVATE GLM_FORCE_CTOR_INIT)
    add_test(NAME InputChecks COMMAND InputChecks)
    add_executable(InputContractChecks src/ball_haptics.cpp tests/input_contract_checks.cpp tests/input_strategy_checks.cpp)
    target_include_directories(InputContractChecks PRIVATE src)
    target_link_libraries(InputContractChecks PRIVATE vulkantest_input vulkantest_world SDL3::SDL3)
    add_test(NAME InputContractChecks COMMAND InputContractChecks)
    add_executable(UiInputChecks tests/ui_input_checks.cpp)
    target_include_directories(UiInputChecks PRIVATE src)
    target_link_libraries(UiInputChecks PRIVATE imgui vulkantest_input)
    add_test(NAME UiInputChecks COMMAND UiInputChecks)
    add_executable(FrameTimingChecks tests/frame_timing_checks.cpp src/frame_timings.cpp)
    target_include_directories(FrameTimingChecks PRIVATE src)
    add_test(NAME FrameTimingChecks COMMAND FrameTimingChecks)
    add_executable(SwapchainChecks tests/swapchain_checks.cpp)
    target_include_directories(SwapchainChecks PRIVATE src)
    target_link_libraries(SwapchainChecks PRIVATE Vulkan::Vulkan)
    add_test(NAME SwapchainChecks COMMAND SwapchainChecks)
    add_executable(CameraChecks tests/camera_checks.cpp src/board_camera.cpp)
    target_link_libraries(CameraChecks PRIVATE vulkantest_world)
    add_test(NAME CameraChecks COMMAND CameraChecks)
    add_executable(VisibilityChecks tests/visibility_checks.cpp)
    target_link_libraries(VisibilityChecks PRIVATE vulkantest_world)
    add_test(NAME VisibilityChecks COMMAND VisibilityChecks)
    add_executable(BoardChecks tests/board_checks.cpp src/board_visual_geometry.cpp)
    target_link_libraries(BoardChecks PRIVATE vulkantest_world)
    add_test(NAME BoardChecks COMMAND BoardChecks)
endif()
foreach(_target VulkanTest vulkantest_input vulkantest_world InputChecks InputContractChecks UiInputChecks FrameTimingChecks SwapchainChecks BoardChecks CameraChecks VisibilityChecks)
    if(TARGET ${_target})
        if(MSVC)
            target_compile_options(${_target} PRIVATE /W4 /utf-8)
        else()
            target_compile_options(${_target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endif()
endforeach()

# Runtime packages contain only the executable, runtime dependencies, assets and licenses.
if(NOT ANDROID)
    set_target_properties(VulkanTest PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
    install(TARGETS VulkanTest SDL3-shared RUNTIME DESTINATION . LIBRARY DESTINATION lib)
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
