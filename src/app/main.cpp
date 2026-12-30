#include "app/application.h"
#include "app/launch_options.h"
#include "render/renderer.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <exception>
#include <memory>
#include <string>
using namespace vt;

namespace
{
enum ExitCode
{
    Success = 0,
    Failure = 1,
    ValidationErrors = 2,
    ValidationUnavailable = 3,
    ChecksIncomplete = 4
};

void setSdlHints()
{
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "Portrait");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
}

std::string pipelineCachePath()
{
    const std::unique_ptr<char, decltype(&SDL_free)> folder(SDL_GetPrefPath(nullptr, "VulkanTest"), SDL_free);
    return folder ? std::string(folder.get()) + "pipelines.bin" : std::string{};
}

ExitCode play(SDL_Window* window, const LaunchOptions& options)
{
    Renderer renderer;
    // The checks compile everything anew, whatever the last launch has left.
    if (options.mode != LaunchMode::RendererChecks)
        renderer.setPipelineCachePath(pipelineCachePath());
    bool completed;
    {
        Application application(window, options, renderer);
        completed = application.run();
    }
    const bool validated = renderer.validated();
    renderer.shutdown();
    const bool checking = options.mode == LaunchMode::RendererChecks;
    if (checking && !validated)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Renderer checks need a Debug build and the Vulkan validation layer");
        return ValidationUnavailable;
    }
    if (!completed)
        return ChecksIncomplete;
    if (checking)
        SDL_Log("Renderer lifecycle checks completed: validation=%u", renderer.validationErrors());
    return renderer.validationErrors() ? ValidationErrors : Success;
}
} // namespace

int main(int argc, char** argv)
{
    const LaunchOptions options = parseLaunchOptions(argc, argv);
    if (!options.invalidArgument.empty())
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Unknown, incomplete or conflicting option: %s",
                     options.invalidArgument.c_str());
        return Failure;
    }
    setSdlHints();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR))
    {
        SDL_Log("SDL init: %s", SDL_GetError());
        return Failure;
    }
    const char* title =
        options.mode == LaunchMode::SkyPreview ? "VulkanTest - Sky" : "VulkanTest - First Board";
    // The size of the earlier measurements in docs/frame-budget.md.
    const bool profile = options.mode == LaunchMode::BudgetProfile;
    SDL_Window* window =
        SDL_CreateWindow(title, profile ? 1600 : 1100, profile ? 1000 : 820,
                         SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window)
    {
        SDL_Log("Window: %s", SDL_GetError());
        SDL_Quit();
        return Failure;
    }
    int result = Failure;
    try
    {
        result = play(window, options);
    }
    catch (const std::exception& e)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
        if (!options.smoke)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VulkanTest", e.what(), window);
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
