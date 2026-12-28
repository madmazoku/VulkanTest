#include "app/ball_haptics.h"
#include <algorithm>
#include <cmath>

namespace vt
{
namespace
{
constexpr Uint32 rollingPauseMs = 45; // Keeps an impact distinct from the rolling after it.
constexpr Uint32 retryPauseMs = 1500; // After a device refused to play.

// The device that vibrates for this input, if any.
std::optional<InputSelection> outputFor(const InputFrame& input)
{
    if (!input.available)
        return {};
    // Motion and stick strategies on one controller share the same physical output.
    if (input.deviceId && (input.source == InputSource::GamepadMotion || input.source == InputSource::Stick))
        return InputSelection{InputSource::Stick, input.deviceId};
#ifdef __ANDROID__
    if (input.source == InputSource::DeviceMotion)
        return InputSelection{InputSource::DeviceMotion, input.deviceId};
#endif
    return {};
}

// From 0 to 1.
float impactStrength(float impulse)
{
    // A default ball hitting a border at 10 m/s still fits in the linear motor range.
    constexpr float fullImpactImpulse = 6.f;
    return std::clamp(impulse / fullImpactImpulse, 0.f, 1.f);
}
} // namespace

BallHaptics::~BallHaptics()
{
    stop();
#ifdef __ANDROID__
    if (phone_)
        SDL_CloseHaptic(phone_);
    if (initializedHaptics_)
        SDL_QuitSubSystem(SDL_INIT_HAPTIC);
#endif
}

#ifdef __ANDROID__
SDL_Haptic* BallHaptics::phoneVibrator()
{
    if (triedPhone_)
        return phone_;
    triedPhone_ = true;
    initializedHaptics_ = SDL_InitSubSystem(SDL_INIT_HAPTIC);
    if (!initializedHaptics_)
        return nullptr;
    int count = 0;
    auto ids = SDL_GetHaptics(&count);
    for (int i = 0; i < count; ++i)
    {
        // SDL's Android backend exposes the chassis vibrator with this name.
        // Explicitly select it even if an external controller is connected.
        const char* name = SDL_GetHapticNameForID(ids[i]);
        if (name && SDL_strcmp(name, "VIBRATOR_SERVICE") == 0)
        {
            phone_ = SDL_OpenHaptic(ids[i]);
            if (phone_ && !SDL_InitHapticRumble(phone_))
            {
                SDL_CloseHaptic(phone_);
                phone_ = nullptr;
            }
            break;
        }
    }
    SDL_free(ids);
    return phone_;
}
#endif

bool BallHaptics::pulse(float low, float high, Uint32 durationMs)
{
#ifdef __ANDROID__
    if (target_->source == InputSource::DeviceMotion)
    {
        auto* device = phoneVibrator();
        const float strength = std::max(low, high);
        return device && (strength > 0 ? SDL_PlayHapticRumble(device, strength, durationMs)
                                       : SDL_StopHapticRumble(device));
    }
#endif
    // Borrow the already-open SDL handle by instance ID, including for the Deck's built-in pad.
    auto* pad = SDL_GetGamepadFromID(target_->deviceId);
    if (!pad ||
        !SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false))
        return false;
    return SDL_RumbleGamepad(pad, static_cast<Uint16>(std::lround(65535.f * low)),
                             static_cast<Uint16>(std::lround(65535.f * high)), durationMs);
}

void BallHaptics::silence()
{
    if (playing_)
        pulse(0, 0, 0);
    playing_ = false;
}

void BallHaptics::stop()
{
    silence();
    target_.reset();
    nextPulse_ = 0;
    impactUntil_ = 0;
    impactStrength_ = 0;
}

void BallHaptics::update(const InputFrame& input, const WorldFrame& world, const SurfaceMaterials& materials,
                         float impactImpulse, Uint64 nowMs)
{
    const auto output = outputFor(input);
    if (!output || world.fall || world.finished)
    {
        stop();
        return;
    }
    if (target_ != output)
    {
        stop();
        target_ = output;
    }
    const float impact = impactStrength(impactImpulse);
    if (nowMs < impactUntil_ && impact <= impactStrength_)
        return; // The stronger impact goes on.
    if (impact > 0)
        playImpact(impact, nowMs);
    else if (!pausesAfterImpact(nowMs))
        playRolling(world.floorContact, materials, nowMs);
}

void BallHaptics::playImpact(float strength, Uint64 nowMs)
{
    const Uint32 durationMs = 28 + static_cast<Uint32>(std::lround(80.f * strength));
    playing_ = pulse(strength, .75f * strength, durationMs);
    impactStrength_ = strength;
    impactUntil_ = playing_ ? nowMs + durationMs : 0;
    nextPulse_ = playing_ ? impactUntil_ + rollingPauseMs : nowMs + retryPauseMs;
}

// A short silent gap keeps an impact distinct on single-motor phones as well.
bool BallHaptics::pausesAfterImpact(Uint64 nowMs)
{
    if (impactUntil_ == 0)
        return false;
    silence();
    if (nowMs < nextPulse_)
        return true;
    impactUntil_ = 0;
    return false;
}

void BallHaptics::playRolling(const std::optional<FloorContact>& contact, const SurfaceMaterials& materials,
                              Uint64 nowMs)
{
    const float speed = contact ? contact->tangentialSpeed : 0.f;
    const float grain = contact ? materials[static_cast<std::size_t>(contact->material)].grain : 0.f;
    const float strength = .40f * grain * speed / (1.f + speed);
    if (strength < .01f)
    {
        stop();
        return;
    }
    if (nowMs < nextPulse_)
        return;
    const auto interval = static_cast<Uint32>(std::clamp(145.f / (.7f + speed), 52.f, 120.f));
    // Short finite pulses give even amplitude-limited phone motors some texture.
    const auto duration = static_cast<Uint32>(interval * (.18f + .47f * grain));
    playing_ = pulse(.25f * strength, strength, duration);
    nextPulse_ = nowMs + (playing_ ? interval : retryPauseMs);
}
} // namespace vt
