#include "app/ball_haptics.h"
#include <algorithm>
#include <cmath>

namespace vt
{
class HapticOutput
{
  public:
    virtual ~HapticOutput() = default;
    virtual bool pulse(float low, float high, Uint32 durationMs) = 0;
};

namespace
{
constexpr Uint32 rollingPauseMs = 45; // Keeps an impact distinct from the rolling after it.
constexpr Uint32 retryPauseMs = 1500; // After a device refused to play.

class GamepadRumble final : public HapticOutput
{
  public:
    explicit GamepadRumble(SDL_JoystickID id) : id_(id) {}
    bool pulse(float low, float high, Uint32 durationMs) override
    {
        // Borrow the already-open SDL handle, including the Deck's built-in pad.
        auto* pad = SDL_GetGamepadFromID(id_);
        if (!pad || !SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad),
                                            SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false))
            return false;
        return SDL_RumbleGamepad(pad, static_cast<Uint16>(std::lround(65535.f * low)),
                                 static_cast<Uint16>(std::lround(65535.f * high)), durationMs);
    }

  private:
    SDL_JoystickID id_;
};

#ifdef __ANDROID__
class PhoneRumble final : public HapticOutput
{
  public:
    ~PhoneRumble() override
    {
        close();
        if (initialized_)
            SDL_QuitSubSystem(SDL_INIT_HAPTIC);
    }

    bool pulse(float low, float high, Uint32 durationMs) override
    {
        const float strength = std::max(low, high);
        if (!phone_ && (strength <= 0 || !open()))
            return false;
        const bool played =
            strength > 0 ? SDL_PlayHapticRumble(phone_, strength, durationMs) : SDL_StopHapticRumble(phone_);
        if (!played)
            close(); // The service can be replaced while the game is suspended.
        return played;
    }

  private:
    bool open()
    {
        if (!initialized_)
            initialized_ = SDL_InitSubSystem(SDL_INIT_HAPTIC);
        if (!initialized_)
            return false;
        int count = 0;
        auto ids = SDL_GetHaptics(&count);
        for (int i = 0; i < count; ++i)
        {
            const char* name = SDL_GetHapticNameForID(ids[i]);
            if (name && SDL_strcmp(name, "VIBRATOR_SERVICE") == 0)
            {
                phone_ = SDL_OpenHaptic(ids[i]);
                if (phone_ && !SDL_InitHapticRumble(phone_))
                    close();
                break;
            }
        }
        SDL_free(ids);
        return phone_ != nullptr;
    }

    void close()
    {
        if (phone_)
            SDL_CloseHaptic(phone_);
        phone_ = nullptr;
    }

    SDL_Haptic* phone_ = nullptr;
    bool initialized_ = false;
};
#endif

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

std::unique_ptr<HapticOutput> makeOutput(InputSelection selection)
{
#ifdef __ANDROID__
    if (selection.source == InputSource::DeviceMotion)
        return std::make_unique<PhoneRumble>();
#endif
    return std::make_unique<GamepadRumble>(selection.deviceId);
}

// From 0 to 1.
float impactStrength(float impulse)
{
    constexpr float fullImpactImpulse = 6.f;
    return std::clamp(impulse / fullImpactImpulse, 0.f, 1.f);
}
} // namespace

BallHaptics::BallHaptics() = default;

BallHaptics::~BallHaptics()
{
    stop();
}

bool BallHaptics::pulse(float low, float high, Uint32 durationMs, Uint64 nowMs)
{
    if (output_->pulse(low, high, durationMs))
        return true;
    retryAfter_ = nowMs + retryPauseMs;
    return false;
}

void BallHaptics::silence()
{
    if (playing_ && output_)
        output_->pulse(0, 0, 0);
    playing_ = false;
}

void BallHaptics::stop()
{
    silence();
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
        output_ = makeOutput(*output);
        retryAfter_ = 0;
    }
    if (nowMs < retryAfter_)
        return;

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
    playing_ = pulse(strength, .75f * strength, durationMs, nowMs);
    impactStrength_ = strength;
    impactUntil_ = playing_ ? nowMs + durationMs : 0;
    nextPulse_ = impactUntil_ ? impactUntil_ + rollingPauseMs : 0;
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
    const float grain = contact ? materialIn(materials, contact->material).grain : 0.f;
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
    playing_ = pulse(.25f * strength, strength, duration, nowMs);
    nextPulse_ = nowMs + interval;
}
} // namespace vt
