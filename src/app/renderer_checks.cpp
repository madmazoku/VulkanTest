#include "app/renderer_checks.h"
#include "view/lava_flash.h"
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{
struct ActiveScene
{
    const CheckScene& scene;
    unsigned index; // Of the frame within the scene.
};

// Past the end the last scene stays active.
ActiveScene sceneAt(unsigned frame)
{
    const auto scenes = checkScenes();
    for (const auto& scene : scenes)
    {
        if (frame < scene.frames)
            return {scene, frame};
        frame -= scene.frames;
    }
    return {scenes.back(), scenes.back().frames - 1};
}

unsigned totalFrames()
{
    const auto scenes = checkScenes();
    return std::accumulate(scenes.begin(), scenes.end(), 0u,
                           [](unsigned total, const CheckScene& scene) { return total + scene.frames; });
}

FogStep fogStep(unsigned frame)
{
    const auto active = sceneAt(frame);
    return active.scene.fog ? active.scene.fog(active.index) : FogStep{};
}

std::string captureName(unsigned frame)
{
    constexpr unsigned sampling = 10;
    if (frame % sampling != 0 && !sceneAt(frame).scene.captureAll)
        return {};
    char name[32];
    std::snprintf(name, sizeof(name), "frame-%04u.bmp", frame);
    return name;
}
} // namespace

RendererChecks::RendererChecks(std::string captureDirectory) : captureDirectory_(std::move(captureDirectory))
{
    writeCaptureManifest(false);
}

void RendererChecks::writeCaptureManifest(bool complete) const
{
    if (captureDirectory_.empty())
        return;
    const auto path =
        std::filesystem::path(std::u8string(captureDirectory_.begin(), captureDirectory_.end())) /
        "frames.txt";
    std::ofstream manifest(path, std::ios::trunc);
    manifest << (complete ? "complete" : "incomplete") << '\n';
    for (unsigned frame = 0; frame < totalFrames(); ++frame)
        if (const auto name = captureName(frame); !name.empty())
            manifest << name << '\n';
    manifest.close();
    if (!manifest)
        throw std::runtime_error("Could not write renderer capture manifest");
}

std::uint32_t RendererChecks::minimumImages() const
{
    return sceneAt(frame_).scene.minimumImages;
}

void RendererChecks::simulate(GameSession& session) const
{
    const auto active = sceneAt(frame_);
    if (active.scene.simulate)
    {
        const auto events = active.scene.simulate(session, active.index);
        const auto& world = session.simulation().frame();
        if (events.has<BallLost>() || events.has<BallRespawned>())
            SDL_Log("Lava check frame=%u flash=%.2f respawns=%u", frame_, lavaFlash(world), world.respawns);
    }
    session.hold();
}

void RendererChecks::pose(WorldFrame& visible, BoardView& view, const GameSession& session) const
{
    // Make lava and stars reproducible across GPU captures at different frame rates.
    view.ambientSeconds = float(frame_) / 60.f;
    const auto active = sceneAt(frame_);
    active.scene.pose({active.index, session, visible, view});
}

void RendererChecks::advanceFog(FogClock& fog) const
{
    const auto step = fogStep(frame_);
    if (step.restart)
        fog.restart();
    fog.advance(step.seconds, step.instant ? std::numeric_limits<float>::infinity() : 1.f);
}

bool RendererChecks::dropsSight() const
{
    return fogStep(frame_).dropSight;
}

std::string RendererChecks::capturePath() const
{
    if (captureDirectory_.empty())
        return {};
    const auto name = captureName(frame_);
    return name.empty() ? std::string{} : captureDirectory_ + "/" + name;
}

bool RendererChecks::retryAfterRebuild()
{
    constexpr unsigned maxRetries = 8;
    return ++retries_ <= maxRetries;
}

void RendererChecks::countLoadingFrame()
{
    if (loadStartNs_)
        ++loadingFrames_;
}

RendererChange RendererChecks::interruptStart()
{
    switch (interruptedStarts_)
    {
    case 0: // The worker goes on without a window.
        ++interruptedStarts_;
        return RendererChange::Suspend;
    case 1: // The worker is cancelled.
        ++interruptedStarts_;
        return RendererChange::Shutdown;
    default:
        return RendererChange::None;
    }
}

RendererChange RendererChecks::finishFrame(GameSession& session, BoardLoader& loader, SDL_Window* window)
{
    if (loadStartNs_)
    {
        // The loader falls back to other seeds, which would change every following scene.
        if (session.level().layout.floorPatternSeed != checkMazeSeed)
            throw std::runtime_error("The renderer checks could not build their maze");
        SDL_Log("Seed %u ready in %.1f ms, %u loading frames", static_cast<unsigned>(checkMazeSeed),
                double(SDL_GetTicksNS() - loadStartNs_) / 1.e6, loadingFrames_);
        loadStartNs_ = 0;
        loadingFrames_ = 0;
    }
    retries_ = 0;
    ++frame_;
    if (finished())
    {
        writeCaptureManifest(true);
        return RendererChange::None;
    }
    const auto active = sceneAt(frame_);
    if (active.index != 0 || !active.scene.enter)
        return RendererChange::None;
    const auto entered = SDL_GetTicksNS();
    const auto change = active.scene.enter({session, loader, window});
    if (loader.loading())
    {
        loadStartNs_ = entered;
        loadingFrames_ = 0;
    }
    return change;
}

bool RendererChecks::finished() const
{
    return frame_ >= totalFrames();
}

std::string RendererChecks::frameName() const
{
    return std::to_string(frame_) + " (" + sceneAt(frame_).scene.name + ")";
}
} // namespace vt
