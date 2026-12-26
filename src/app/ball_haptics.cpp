#include "app/ball_haptics.h"
#include <algorithm>
#include <cmath>

namespace vt
{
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

void BallHaptics::stop()
{
    if (playing_)
        pulse(0, 0, 0);
    playing_ = false;
    target_.reset();
    nextPulse_ = 0;
    impactUntil_ = 0;
    impactStrength_ = 0;
}

void BallHaptics::update(const InputFrame& input, const WorldFrame& world, const LevelDefinition& level,
                         float impactImpulse, Uint64 nowMs)
{
    const bool pad =
        input.deviceId && (input.source == InputSource::GamepadMotion || input.source == InputSource::Stick);
    bool supportedSource = pad;
#ifdef __ANDROID__
    supportedSource |= input.source == InputSource::DeviceMotion;
#endif
    if (!input.available || !supportedSource || world.falling || world.goal == GoalState::Complete)
    {
        stop();
        return;
    }

    // Motion and stick strategies on one controller share the same physical output.
    const InputSelection selected{pad ? InputSource::Stick : InputSource::DeviceMotion, input.deviceId};
    if (target_ != selected)
    {
        stop();
        target_ = selected;
    }
    // A default ball hitting a border at 10 units/s still fits in the linear motor range.
    constexpr float fullImpactImpulse = 6.f;
    constexpr Uint32 rollingPauseMs = 45;
    const float strengthAtImpact = std::clamp(impactImpulse / fullImpactImpulse, 0.f, 1.f);
    if (nowMs < impactUntil_ && strengthAtImpact <= impactStrength_)
        return;
    if (strengthAtImpact > 0)
    {
        const Uint32 impactDurationMs = 28 + static_cast<Uint32>(std::lround(80.f * strengthAtImpact));
        playing_ = pulse(strengthAtImpact, .75f * strengthAtImpact, impactDurationMs);
        impactStrength_ = strengthAtImpact;
        impactUntil_ = playing_ ? nowMs + impactDurationMs : 0;
        nextPulse_ = playing_ ? impactUntil_ + rollingPauseMs : nowMs + 1500;
        return;
    }
    if (impactUntil_ != 0)
    {
        // A short silent gap keeps an impact distinct on single-motor phones as well.
        if (playing_)
        {
            pulse(0, 0, 0);
            playing_ = false;
        }
        if (nowMs < nextPulse_)
            return;
        impactUntil_ = 0;
    }
    if (!world.floorContact)
    {
        stop();
        return;
    }
    const auto& contact = *world.floorContact;
    const float speed = contact.tangentialSpeed;
    const float resistance = level.surfaces[static_cast<std::size_t>(contact.material)].rollingResistance;
    const float grain = std::clamp(resistance / .15f, 0.f, 1.f);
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
    nextPulse_ = nowMs + (playing_ ? interval : 1500u);
}
} // namespace vt
