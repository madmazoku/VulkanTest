#pragma once

#include "app/ball_haptics.h"
#include "app/board_loader.h"
#include "app/frame_limiter.h"
#include "app/game_session.h"
#include "app/launch_options.h"
#include "app/renderer_checks.h"
#include "app/renderer_host.h"
#include "input/input_system.h"
#include "input/pinch_zoom.h"
#include "ui/frame_timings.h"
#include "ui/game_menu.h"
#include "ui/ui_input.h"
#include <SDL3/SDL.h>
#include <optional>

namespace vt
{
// The main loop. Connects window events, input, the menu, the current session and the renderer.
// The renderer must outlive the application. The caller shuts it down.
class Application
{
  public:
    Application(SDL_Window* window, const LaunchOptions& options, Renderer& renderer);
    // Returns false when a scripted renderer check is interrupted.
    bool run();

  private:
    // Window events.
    void handleEvents();
    void handleEvent(const SDL_Event& event);
    void forwardEvent(const SDL_Event& event);
    bool takesTouch() const;
    void handleTouch(const SDL_TouchFingerEvent& touch);
    void handleKey(const SDL_KeyboardEvent& key);
    // The player loses control for a while: forgets queued input, ends vibration and the pinch
    // and leaves the gap out of the frame timings. The game goes on by itself in the next play frame.
    void interruptPlay();
    void enterBackground();

    // One pass of the loop. Each pass shows at most one kind of frame.
    void runFrame();
    void idle();
    bool prepareRenderer();
    void drawSkyFrame(Uint64 now);
    void drawLoadingFrame(Uint64 now);
    bool adoptLoadedBoard();
    void playFrame(Uint64 now, float seconds);
    void showPlayFrame(const InputFrame& input, Uint64 now, double played, bool measurePlay);
    void checkFrame(float seconds); // Instead of a play frame in --renderer-checks.

    // Parts of a play frame, in call order.
    MenuCommands beginControls();
    void applyInputCommands(const MenuCommands& commands);
    InputFrame pollInput(const MenuCommands& commands, bool hasFocus, float seconds);
    void applyBoardCommands(const MenuCommands& commands);
    void advanceBall(const InputFrame& input, bool acceptLift, Uint64 now, float seconds);
    void updateDisplay(const InputFrame& input, Uint64 now);
    void endControls(const InputFrame& input, const WorldFrame& visible, CameraMode camera);
    FrameResult drawBoard(const WorldFrame& visible, const VisibilityFrame& sight);

    bool focused() const;
    void resetZoom();

    SDL_Window* window_;
    const LaunchOptions options_;
    std::optional<RendererChecks> checks_; // Empty outside --renderer-checks.

    InputSystem input_;
    BallHaptics haptics_;
    RightDragOwner rightDrag_ = RightDragOwner::None;
    PinchZoom pinch_;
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
    float zoom_ = 1;
    bool zoomPending_ = true; // Fit the board as soon as the viewport has a size.
    DisplayLocation display_ = DisplayLocation::Unknown;
    Uint64 nextDisplayCheck_ = 0;

    bool running_ = true;
    bool background_ = false;
    Uint64 lastFrameNs_ = 0;
    unsigned frames_ = 0;
};
} // namespace vt
