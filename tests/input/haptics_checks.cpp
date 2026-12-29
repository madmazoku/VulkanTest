#include "app/ball_haptics.h"
#include "input/gamepad_handle.h"
#include "play/ball_contacts.h"
#include "play/simulation.h"
#include "virtual_pad.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>

namespace vt::checks
{
void rollingRumbleChecks()
{
    VirtualPad stick;
    VirtualPad motion{motionSensors};
    const auto stickPad = openGamepad(stick.id);
    const auto motionPad = openGamepad(motion.id);
    check(motionPad && stickPad, "both rumble devices open");
    if (!motionPad || !stickPad)
        return;
    InputFrame active;
    active.available = true;
    active.source = InputSource::GamepadMotion;
    active.deviceId = motion.id;
    LevelDefinition level;
    WorldFrame world;
    world.floorContact = FloorContact{BoardMaterial::Lawn, 1.f};
    BallHaptics feedback;
    feedback.update(active, world, level.layout.materials, 0, 100);
    const auto smooth = motion.probe.high;
    check(smooth > 0 && stick.probe.high == 0, "rolling rumble reaches only the active pad");
    const int writes = motion.probe.pulses;
    active.source = InputSource::Stick;
    world.floorContact->material = BoardMaterial::Gravel;
    feedback.update(active, world, level.layout.materials, 0, 101);
    check(motion.probe.pulses == writes,
          "a frame or strategy change on the same pad does not restart a pulse");
    feedback.update(active, world, level.layout.materials, 0, 240);
    const auto rough = motion.probe.high;
    const auto roughLow = motion.probe.low;
    check(roughLow < rough, "rolling emphasizes the high-frequency motor");
    check(rough > smooth, "rough floor produces stronger rumble at the same speed");
    world.floorContact->tangentialSpeed = 2;
    feedback.update(active, world, level.layout.materials, 0, 380);
    check(motion.probe.high > rough, "faster rolling produces stronger rumble");
    active.deviceId = stick.id;
    feedback.update(active, world, level.layout.materials, 0, 381);
    check(motion.probe.high == 0 && stick.probe.high > 0, "switching pads silences the old one immediately");
    world.floorContact.reset();
    feedback.update(active, world, level.layout.materials, 0, 382);
    check(stick.probe.high == 0, "loss of floor contact cuts rumble");
    world.floorContact = FloorContact{BoardMaterial::Gravel, 1.f};
    feedback.update(active, world, level.layout.materials, 0, 383);
    world.floorContact->tangentialSpeed = 0;
    feedback.update(active, world, level.layout.materials, 0, 384);
    check(stick.probe.high == 0, "a resting ball is silent");
    world.floorContact->tangentialSpeed = 1;
    feedback.update(active, world, level.layout.materials, 0, 385);
    active.available = false;
    feedback.update(active, world, level.layout.materials, 0, 386);
    check(stick.probe.high == 0, "unavailable input stops feedback");
    active.available = true;
    feedback.update(active, world, level.layout.materials, 0, 387);
    feedback.stop();
    check(stick.probe.high == 0, "pausing cuts an active pulse");
    active.source = InputSource::Keyboard;
    feedback.update(active, world, level.layout.materials, 0, 388);
    check(stick.probe.high == 0 && motion.probe.high == 0, "keyboard leaves both pads silent");
    active.source = InputSource::Stick;
    feedback.update(active, world, level.layout.materials, 0, 389);
    check(stick.probe.high > 0, "rolling restarts after pause");
}

void impactRumbleChecks()
{
    VirtualPad stick;
    VirtualPad motion{motionSensors};
    const auto stickPad = openGamepad(stick.id);
    const auto motionPad = openGamepad(motion.id);
    check(motionPad && stickPad, "both rumble devices open");
    if (!motionPad || !stickPad)
        return;
    InputFrame active;
    active.available = true;
    active.source = InputSource::Stick;
    active.deviceId = stick.id;
    LevelDefinition level;
    WorldFrame world;
    world.floorContact = FloorContact{BoardMaterial::Gravel, 1.f};
    {
        BallHaptics feedback;
        feedback.update(active, world, level.layout.materials, 0, 389);
        const auto rough = stick.probe.high;
        const auto roughLow = stick.probe.low;
        feedback.update(active, world, level.layout.materials, .6f, 390);
        const auto lightHit = stick.probe.low;
        check(lightHit > 3 * roughLow && lightHit > stick.probe.high,
              "an ordinary impact stands out on rough ground and emphasizes the low-frequency motor");
        world.floorContact.reset();
        const int afterHit = stick.probe.pulses;
        feedback.update(active, world, level.layout.materials, 0, 391);
        feedback.update(active, world, level.layout.materials, .5f, 400);
        check(stick.probe.pulses == afterHit, "flight and a weaker contact preserve the impact pulse");
        feedback.update(active, world, level.layout.materials, 1.2f, 405);
        check(std::abs(int(stick.probe.low) - 2 * int(lightHit)) <= 1,
              "a stronger impact takes priority, proportional to impulse");
        feedback.update(active, world, level.layout.materials, 0, 448);
        check(stick.probe.high > 0, "airborne impact plays its full duration");
        feedback.update(active, world, level.layout.materials, 0, 449);
        check(stick.probe.high == 0, "flight is quiet after the impact ends");
        feedback.update(active, world, level.layout.materials, 8.f, 480);
        check(stick.probe.low == 65535, "very strong impacts saturate safely");
        feedback.stop();
        feedback.update(active, world, level.layout.materials, 0, 481);
        check(stick.probe.high == 0, "pause cuts a hit and resuming does not replay it");
        world.floorContact = FloorContact{BoardMaterial::Gravel, 1.f};
        feedback.update(active, world, level.layout.materials, 1.f, 500);
        feedback.update(active, world, level.layout.materials, 0, 541);
        check(stick.probe.low == 0 && stick.probe.high == 0,
              "a hit ends with a silent gap even on rough ground");
        feedback.update(active, world, level.layout.materials, 0, 585);
        check(stick.probe.low == 0 && stick.probe.high == 0, "rough rolling cannot fill the gap");
        feedback.update(active, world, level.layout.materials, 0, 586);
        check(stick.probe.high == rough, "rolling resumes after the silent gap");
    }
    check(stick.probe.high == 0, "destroying feedback cuts the final pulse");

    BallHaptics retry;
    stick.probe.rejectRumble = true;
    retry.update(active, world, level.layout.materials, 1.f, 1000);
    const int rejected = stick.probe.pulses;
    retry.update(active, world, level.layout.materials, 2.f, 1001);
    retry.stop();
    retry.update(active, world, level.layout.materials, 3.f, 2499);
    check(stick.probe.pulses == rejected, "Impacts and pauses honour the failure retry delay");
    stick.probe.rejectRumble = false;
    retry.update(active, world, level.layout.materials, 4.f, 2500);
    check(stick.probe.pulses > rejected, "A device can resume rumble after a transient failure");
}

void wallRumbleChecks()
{
    VirtualPad stick;
    const auto stickPad = openGamepad(stick.id);
    check(stickPad != nullptr, "the rumble device opens");
    if (!stickPad)
        return;
    InputFrame active;
    active.available = true;
    active.source = InputSource::Stick;
    active.deviceId = stick.id;
    LevelDefinition level;
    WorldFrame world;
    // Drive the real wall solver and record the resulting SDL motor commands.
    const BoardMesh mesh(level);
    struct MeasuredHit
    {
        Uint16 low, high;
        Uint64 duration;
    };
    auto measureWallHit = [&](float normalSpeed, float tangentSpeed)
    {
        BallState ball;
        ball.position = {level.layout.halfSize.x - ballRadius, 0, ballRadius};
        ball.velocity = {normalSpeed, tangentSpeed, 0};
        ball.angularVelocity = glm::cross(glm::vec3(0, 0, 1), ball.velocity) / ballRadius;
        const auto contacts = advanceBall(mesh, level.physics.ball, ball, {}, BoardSimulation::stepSeconds);
        world.floorContact = contacts.floor;
        BallHaptics feedback;
        feedback.update(active, world, level.layout.materials, contacts.impactImpulse, 0);
        MeasuredHit hit{stick.probe.low, stick.probe.high, 0};
        // Remove rolling feedback from subsequent frames to isolate the hit duration.
        world.floorContact.reset();
        if (contacts.impactImpulse == 0)
        {
            feedback.update(active, world, level.layout.materials, 0, 1);
            check(stick.probe.low == 0 && stick.probe.high == 0,
                  "rolling stops immediately upon losing support");
        }
        else
        {
            for (Uint64 ms = 1; ms <= 200 && stick.probe.low > 0; ++ms)
            {
                feedback.update(active, world, level.layout.materials, 0, ms);
                hit.duration = ms;
            }
        }
        std::printf("Wall: normal %.1f, tangent %.1f, impulse %.3f Ns, low %.1f%%, high %.1f%%, "
                    "impact %llu ms\n",
                    normalSpeed, tangentSpeed, contacts.impactImpulse, hit.low * 100.f / 65535,
                    hit.high * 100.f / 65535, static_cast<unsigned long long>(hit.duration));
        return hit;
    };
    const auto along = measureWallHit(0, 6);
    const auto graze = measureWallHit(.5f, 6);
    const auto soft = measureWallHit(1, 0);
    const auto medium = measureWallHit(3, 0);
    const auto fast = measureWallHit(6, 0);
    const auto hard = measureWallHit(9, 0);
    check(along.low > 0 && along.low < along.high && along.duration == 0,
          "travelling along the wall produces rolling texture only");
    check(graze.low > graze.high && graze.low < soft.low && graze.duration < soft.duration,
          "a fast grazing approach produces only a light tap");
    check(std::abs(3 * int(soft.low) - int(medium.low)) <= 3 &&
              std::abs(2 * int(medium.low) - int(fast.low)) <= 3 &&
              std::abs(3 * int(medium.low) - int(hard.low)) <= 3 && hard.low < 65535,
          "head-on impacts scale with momentum through 1, 3, 6 and 9 units/s without clipping");
    check(soft.duration < medium.duration && medium.duration < fast.duration && fast.duration < hard.duration,
          "faster rebounds also have a longer pulse");
}
} // namespace vt::checks
