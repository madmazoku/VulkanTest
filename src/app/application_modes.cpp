#include "app/application.h"
#include "app/budget_profile.h"
#include "app/renderer_checks.h"
#include "generator/random_level.h"
#include "render/renderer.h"
#include <stdexcept>

namespace vt
{
namespace
{
constexpr unsigned skySmokeFrames = 480;
constexpr float skySmokeFrameRate = 60;
float toSeconds(Uint64 ns)
{
    return float(double(ns) / SDL_NS_PER_SECOND);
}
} // namespace

class Application::GameMode final : public Application::Mode
{
  public:
    ModeTraits traits() const override
    {
        return {.startsMaze = true, .haptics = true};
    }
    void draw(Application& app, Uint64 now, float seconds) override
    {
        app.playFrame(now, seconds);
    }
};

class Application::MarkerMode final : public Application::Mode
{
  public:
    ModeTraits traits() const override
    {
        return {.posed = true};
    }
    LevelDefinition initialLevel() const override
    {
        return makePrototypeLevel();
    }
    void draw(Application& app, Uint64 now, float seconds) override
    {
        app.playFrame(now, seconds);
    }
    void posePlay(WorldFrame& world, const GameSession& session) const override
    {
        poseMarkerPreview(world, session);
    }
};

class Application::SkyMode final : public Application::Mode
{
  public:
    ModeTraits traits() const override
    {
        return {.escapeExits = true};
    }
    void draw(Application& app, Uint64 now, float) override
    {
        app.view_.skyOnly = true;
        app.view_.heatHaze = false;
        app.view_.ambientSeconds =
            app.options_.smoke ? float(app.frames_) / skySmokeFrameRate : toSeconds(now);
        app.renderer_.drawFrame({app.session_.drawing(),
                                 app.session_.simulation().frame(),
                                 app.view_,
                                 {},
                                 app.session_.attempt()});
        if (app.options_.smoke && ++app.frames_ >= skySmokeFrames)
            app.running_ = false;
    }
};

class Application::CheckMode final : public Application::Mode
{
  public:
    explicit CheckMode(const LaunchOptions& options, Renderer& renderer) : checks_(prepare(options, renderer))
    {
    }
    static RendererChecks prepare(const LaunchOptions& options, Renderer& renderer)
    {
        // A shutdown before the first start must be harmless.
        renderer.shutdown();
        if (!options.captureDirectory.empty())
        {
            if (!SDL_CreateDirectory(options.captureDirectory.c_str()))
                throw std::runtime_error(SDL_GetError());
            renderer.enableFrameCapture();
        }
        return RendererChecks(options.captureDirectory);
    }
    ModeTraits traits() const override
    {
        return {.posed = true, .fatalLoadError = true};
    }
    LevelDefinition initialLevel() const override
    {
        return makePrototypeLevel();
    }
    std::uint32_t minimumImages() const override
    {
        return checks_.minimumImages();
    }
    void startupFrame(Application& app) override
    {
        app.changeRenderer(checks_.interruptStart());
    }
    void loadingFrame() override
    {
        checks_.countLoadingFrame();
    }
    bool completed() const override
    {
        if (checks_.finished())
            return true;
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Renderer checks interrupted at frame %s",
                     checks_.frameName().c_str());
        return false;
    }
    void draw(Application& app, Uint64, float seconds) override
    {
        const InputFrame input = app.pollInput(app.beginControls(), app.focused(), seconds);
        if (!checks_.retrying())
            checks_.simulate(app.session_);
        WorldFrame visible = app.session_.interpolated();
        const auto& settings = app.menu_.settings();
        app.view_ = {.viewingTilt = visible.tiltRadians,
                     .skyBrightness = settings.skyBrightness(),
                     .ballAppearance = {.gold = settings.goldPercent / 100.f},
                     .wireframe = settings.wireframe};
        checks_.pose(visible, app.view_, app.session_);
        if (!checks_.retrying())
            checks_.advanceFog(app.session_.fog());
        app.endControls(input, visible, app.view_.mode);

        auto sight = app.session_.look(glm::vec2(visible.ball.position));
        if (checks_.dropsSight())
            sight.polygon = {};
        if (const auto path = checks_.capturePath(); !path.empty())
            app.renderer_.captureNextFrame(path);
        const auto result = app.drawBoard(visible, sight);
        if (result != FrameResult::Presented)
        {
            if (result == FrameResult::RetryAfterRebuild && checks_.retryAfterRebuild())
                return;
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Renderer checks could not draw frame %s",
                         checks_.frameName().c_str());
            app.running_ = false;
            return;
        }
        app.changeRenderer(checks_.finishFrame(app.session_, app.loader_, app.window_));
        if (checks_.finished())
            app.running_ = false;
    }

  private:
    RendererChecks checks_;
};

class Application::ProfileMode final : public Application::Mode
{
  public:
    ModeTraits traits() const override
    {
        return {.posed = true};
    }
    LevelDefinition initialLevel() const override
    {
        return makeRandomLevel(BudgetProfile::seed);
    }
    void draw(Application& app, Uint64, float seconds) override
    {
        const InputFrame input = app.pollInput(app.beginControls(), app.focused(), seconds);
        budget_.simulate(app.session_);
        WorldFrame visible = app.session_.interpolated();
        app.view_ = {.skyBrightness = app.menu_.settings().skyBrightness()};
        budget_.pose(visible, app.view_, app.session_);
        app.session_.fog().advance(1 / 60., app.menu_.settings().forgetRate);
        app.endControls(input, visible, app.view_.mode);

        app.renderer_.timeNextFrame(budget_.frame());
        if (app.drawBoard(visible, app.session_.look(glm::vec2(visible.ball.position))) !=
            FrameResult::Presented)
            return; // The same frame is drawn again.
        budget_.presented(SDL_GetTicksNS());
        budget_.add(app.renderer_.takeGpuTimes());
        if (!budget_.finished())
            return;
        for (const auto& line : budget_.report())
            SDL_Log("%s", line.c_str());
        app.running_ = false;
    }

  private:
    BudgetProfile budget_;
};

std::unique_ptr<Application::Mode> Application::makeMode(const LaunchOptions& options, Renderer& renderer)
{
    switch (options.mode)
    {
    case LaunchMode::Game:
        return std::make_unique<GameMode>();
    case LaunchMode::MarkerPreview:
        return std::make_unique<MarkerMode>();
    case LaunchMode::SkyPreview:
        return std::make_unique<SkyMode>();
    case LaunchMode::RendererChecks:
        return std::make_unique<CheckMode>(options, renderer);
    case LaunchMode::BudgetProfile:
        return std::make_unique<ProfileMode>();
    }
    throw std::invalid_argument("Unknown application mode");
}
} // namespace vt
