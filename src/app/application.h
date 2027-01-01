#pragma once

#include "app/ball_haptics.h"
#include "app/board_loader.h"
#include "app/board_zoom.h"
#include "app/frame_limiter.h"
#include "app/game_session.h"
#include "app/launch_options.h"
#include "app/renderer_host.h"
#include "input/input_system.h"
#include "ui/frame_timings.h"
#include "ui/game_menu.h"
#include "ui/ui_input.h"
#include <SDL3/SDL.h>
#include <memory>
#include <optional>

namespace vt
{
enum class RendererChange;
// The main loop. Connects window events, input, the menu, the current session and the renderer.
// The renderer must outlive the application. The caller shuts it down.
class Application
{
  public:
    Application(SDL_Window* window, const LaunchOptions& options, Renderer& renderer);
    // Returns false when a scripted renderer check is interrupted.
    bool run();

  private:
    struct ModeTraits
    {
        bool startsMaze = false, posed = false, haptics = false, escapeExits = false, fatalLoadError = false;
    };
    class Mode
    {
      public:
        virtual ~Mode() = default;
        virtual ModeTraits traits() const
        {
            return {};
        }
        virtual LevelDefinition initialLevel() const
        {
            return {};
        }
        virtual void draw(Application& app, Uint64 now, float seconds) = 0;
        virtual void posePlay(WorldFrame&, const GameSession&) const {}
        virtual std::uint32_t minimumImages() const
        {
            return 2;
        }
        virtual void startupFrame(Application&) {}
        virtual void loadingFrame() {}
        virtual bool completed() const
        {
            return true;
        }
    };
    class GameMode;
    class MarkerMode;
    class SkyMode;
    class CheckMode;
    class ProfileMode;
    static std::unique_ptr<Mode> makeMode(const LaunchOptions& options, Renderer& renderer);

    // Window events.
    void handleEvents();
    void handleEvent(const SDL_Event& event);
    void forwardEvent(const SDL_Event& event);
    bool takesTouch() const;
    void handleTouch(const SDL_TouchFingerEvent& touch);
    void handleKey(const SDL_KeyboardEvent& key);
    enum class PlayPhase
    {
        Playing,
        Paused,
        Loading,
        Suspended
    };
    PlayPhase phase() const;
    // Stop simulation between frames and forget an unfinished time step or jump.
    void holdPlay();
    // Also clear incoming device commands, gestures and timing on an interruption.
    void interruptPlay();
    void enterBackground();

    // One pass of the loop. Each pass shows at most one kind of frame.
    void runFrame();
    void idle();
    bool prepareRenderer();
    void drawStartupFrame();
    void drawLoadingFrame(Uint64 now);
    bool adoptLoadedBoard();
    void playFrame(Uint64 now, float seconds);
    void showPlayFrame(const InputFrame& input, Uint64 now, double played, bool measurePlay);

    // Parts of a play frame, in call order.
    MenuCommands beginControls();
    void applyInputCommands(const MenuCommands& commands);
    InputFrame pollInput(const MenuCommands& commands, bool hasFocus, float seconds);
    void applyBoardCommands(const MenuCommands& commands);
    void advanceBall(const InputFrame& input, bool acceptLift, Uint64 now, float seconds);
    void updateDisplay(const InputFrame& input, Uint64 now);
    void endControls(const InputFrame& input, const WorldFrame& visible, CameraMode camera);
    void changeRenderer(RendererChange change); // As a renderer check asks.
    FrameResult drawBoard(const WorldFrame& visible, const VisibilityFrame& sight);

    bool focused() const;
    void fitZoom();

    SDL_Window* window_;
    const LaunchOptions options_;
    std::unique_ptr<Mode> mode_;

    InputSystem input_;
    BallHaptics haptics_;
    RightDragOwner rightDrag_ = RightDragOwner::None;
    bool touchPresent_;
    bool suppressLift_ = false; // Ignore a jump queued in this pass, such as before a focus loss.

    GameMenu menu_;
    FrameTimings frameTimings_;
    FrameLimiter limiter_;
    Renderer& renderer_;
    RendererHost rendererHost_;

    GameSession session_;
    const PhysicsSettings defaultPhysics_;
    BoardLoader loader_;
    bool loadingFirstBoard_ = false;

    BoardView view_; // The last view shown. The loading screen keeps it.
    BoardZoom zoom_;
    DisplayLocation display_ = DisplayLocation::Unknown;
    Uint64 nextDisplayCheck_ = 0;

    bool running_ = true;
    bool background_ = false;
    Uint64 lastFrameNs_ = 0;
    unsigned frames_ = 0;
};
} // namespace vt
