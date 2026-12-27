#include "ui/display_location.h"
#include <SDL3/SDL.h>
#ifdef __ANDROID__
#include <jni.h>
#elif defined(__linux__)
#include <filesystem>
#include <fstream>
#include <string>
#endif

namespace vt
{
const char* displayLocationName(DisplayLocation location)
{
    switch (location)
    {
    case DisplayLocation::BuiltIn:
        return "Built-in";
    case DisplayLocation::External:
        return "External";
    default:
        return "Unknown";
    }
}

DisplayLocation windowDisplayLocation(SDL_Window* window)
{
    if (!SDL_GetDisplayForWindow(window))
        return DisplayLocation::Unknown;
#ifdef __ANDROID__
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if (!env)
        return DisplayLocation::Unknown;
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!activity)
        return DisplayLocation::Unknown;
    jclass cls = env->GetObjectClass(activity);
    jmethodID method = cls ? env->GetMethodID(cls, "boardDisplayLocation", "()I") : nullptr;
    jint result = method ? env->CallIntMethod(activity, method) : 0;
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        result = 0;
    }
    if (cls)
        env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return result == 1   ? DisplayLocation::BuiltIn
           : result == 2 ? DisplayLocation::External
                         : DisplayLocation::Unknown;
#elif defined(__linux__)
    // Gamescope can expose one virtual output in both handheld and docked mode.
    // Accept a single active physical scanout. Several active displays are ambiguous.
    const char* driver = SDL_GetCurrentVideoDriver();
    if (!driver ||
        (SDL_strcmp(driver, "wayland") && SDL_strcmp(driver, "x11") && SDL_strcmp(driver, "kmsdrm")))
        return DisplayLocation::Unknown;
    const char* xDisplay = SDL_getenv("DISPLAY");
    if (SDL_strcmp(driver, "x11") == 0 && xDisplay && xDisplay[0] != ':' &&
        SDL_strncmp(xDisplay, "unix:", 5) != 0)
        return DisplayLocation::Unknown;
    std::error_code ec;
    std::filesystem::directory_iterator entries("/sys/class/drm", ec);
    DisplayLocation found = DisplayLocation::Unknown;
    for (const auto end = std::filesystem::directory_iterator(); !ec && entries != end; entries.increment(ec))
    {
        const auto path = entries->path();
        const auto name = path.filename().string();
        const auto dash = name.find('-');
        if (!name.starts_with("card") || dash == std::string::npos)
            continue;
        std::string status, enabled;
        if (!(std::ifstream(path / "status") >> status))
            return DisplayLocation::Unknown;
        if (status == "disconnected")
            continue;
        if (!(std::ifstream(path / "enabled") >> enabled))
            return DisplayLocation::Unknown;
        if (enabled == "disabled")
            continue;
        if (status != "connected" || enabled != "enabled" || found != DisplayLocation::Unknown)
            return DisplayLocation::Unknown;
        const auto connector = name.substr(dash + 1);
        if (connector.starts_with("eDP-") || connector.starts_with("LVDS-") || connector.starts_with("DSI-"))
            found = DisplayLocation::BuiltIn;
        else if (connector.starts_with("DP-") || connector.starts_with("HDMI-") ||
                 connector.starts_with("DVI-") || connector.starts_with("VGA-"))
            found = DisplayLocation::External;
        else
            return DisplayLocation::Unknown;
    }
    return ec ? DisplayLocation::Unknown : found;
#else
    return DisplayLocation::Unknown;
#endif
}
} // namespace vt
