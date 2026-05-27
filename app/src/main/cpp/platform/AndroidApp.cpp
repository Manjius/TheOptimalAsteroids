#include <android/log.h>
#include <android/input.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <chrono>
#include <cstddef>

#include "game/Game.hpp"
#include "render/BitScreenRenderer.hpp"

namespace {

constexpr const char* kLogTag = "CppMobileGame";

enum class ControlDirection {
    Left,
    Right,
    Up,
    Down,
    PrimaryFire,
    ScatterFire,
};

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

bool point_in_rect(float pointX, float pointY, const Rect& rect) {
    return pointX >= static_cast<float>(rect.x) &&
           pointX < static_cast<float>(rect.x + rect.width) &&
           pointY >= static_cast<float>(rect.y) &&
           pointY < static_cast<float>(rect.y + rect.height);
}

void log_error(const char* message) {
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s", message);
}

mobilegame::SquareViewport calculate_square_viewport(int surfaceWidth, int surfaceHeight) {
    // Layout promise:
    // - 10% empty top margin.
    // - At least 5% margin on the left and right.
    // - At least one more square of empty space remains below for future controls.
    const int topMargin = surfaceHeight / 10;
    const int sideMargin = surfaceWidth / 20;
    const int maxSquareWidth = surfaceWidth - sideMargin * 2;
    const int maxSquareHeight = (surfaceHeight - topMargin) / 2;
    const int size = std::max(0, std::min(maxSquareWidth, maxSquareHeight));

    return mobilegame::SquareViewport{
        .x = (surfaceWidth - size) / 2,
        .y = topMargin,
        .size = size,
    };
}

class AndroidGameApp {
public:
    explicit AndroidGameApp(android_app* app) : app_(app) {}

    AndroidGameApp(const AndroidGameApp&) = delete;
    AndroidGameApp& operator=(const AndroidGameApp&) = delete;

    ~AndroidGameApp() {
        shutdown_display();
    }

    void tick() {
        if (display_ == EGL_NO_DISPLAY || !is_active_) {
            return;
        }

        refresh_dimensions();

        const auto now = Clock::now();
        const auto rawDelta = std::chrono::duration<float>(now - lastFrameTime_).count();
        const auto delta = std::min(rawDelta, 1.0F / 15.0F);
        lastFrameTime_ = now;

        const mobilegame::FrameInfo frame{
            .deltaSeconds = delta,
        };

        game_.set_input(input_);
        game_.update(frame);

        glViewport(0, 0, width_, height_);
        glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
        glClear(GL_COLOR_BUFFER_BIT);

        const auto square = calculate_square_viewport(width_, height_);
        renderer_.render(game_.screen(), square, height_);
        draw_controls(square);

        if (eglSwapBuffers(display_, surface_) != EGL_TRUE) {
            log_error("eglSwapBuffers failed");
        }
    }

    int poll_timeout_millis() const {
        return display_ != EGL_NO_DISPLAY && is_active_ ? 0 : -1;
    }

    void on_app_command(int32_t command) {
        switch (command) {
            case APP_CMD_INIT_WINDOW:
                if (app_->window != nullptr) {
                    init_display();
                }
                break;
            case APP_CMD_WINDOW_RESIZED:
            case APP_CMD_CONFIG_CHANGED:
                refresh_dimensions();
                break;
            case APP_CMD_TERM_WINDOW:
                shutdown_display();
                break;
            case APP_CMD_GAINED_FOCUS:
                is_active_ = true;
                lastFrameTime_ = Clock::now();
                break;
            case APP_CMD_LOST_FOCUS:
                is_active_ = false;
                break;
            default:
                break;
        }
    }

    static void handle_app_command(android_app* app, int32_t command) {
        auto* gameApp = static_cast<AndroidGameApp*>(app->userData);
        gameApp->on_app_command(command);
    }

    static int32_t handle_input(android_app* app, AInputEvent* event) {
        auto* gameApp = static_cast<AndroidGameApp*>(app->userData);
        return gameApp->on_input_event(event);
    }

private:
    using Clock = std::chrono::steady_clock;

    int32_t on_input_event(AInputEvent* event) {
        if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
            return 0;
        }

        const int32_t action = AMotionEvent_getAction(event);
        const int32_t actionType = action & AMOTION_EVENT_ACTION_MASK;

        if (actionType == AMOTION_EVENT_ACTION_UP || actionType == AMOTION_EVENT_ACTION_CANCEL) {
            input_ = {};
            return 1;
        }

        const int32_t actionPointerIndex =
            (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
            AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

        mobilegame::GameInput nextInput;
        const auto pointerCount = AMotionEvent_getPointerCount(event);
        for (std::size_t pointerIndex = 0; pointerIndex < pointerCount; ++pointerIndex) {
            if (actionType == AMOTION_EVENT_ACTION_POINTER_UP &&
                static_cast<int32_t>(pointerIndex) == actionPointerIndex) {
                continue;
            }

            apply_touch_zone(
                AMotionEvent_getX(event, pointerIndex),
                AMotionEvent_getY(event, pointerIndex),
                nextInput);
        }

        input_ = nextInput;
        return 1;
    }

    void apply_touch_zone(float touchX, float touchY, mobilegame::GameInput& input) const {
        if (width_ <= 0 || height_ <= 0) {
            return;
        }

        const auto square = calculate_square_viewport(width_, height_);

        constexpr ControlDirection directions[] = {
            ControlDirection::Left,
            ControlDirection::Right,
            ControlDirection::Up,
            ControlDirection::Down,
            ControlDirection::PrimaryFire,
            ControlDirection::ScatterFire,
        };

        for (const auto direction : directions) {
            if (!point_in_rect(touchX, touchY, control_cell_rect(square, direction))) {
                continue;
            }

            switch (direction) {
                case ControlDirection::Left:
                    input.thrustLeft = true;
                    break;
                case ControlDirection::Right:
                    input.thrustRight = true;
                    break;
                case ControlDirection::Up:
                    input.thrustUp = true;
                    break;
                case ControlDirection::Down:
                    input.thrustDown = true;
                    break;
                case ControlDirection::PrimaryFire:
                    input.firePrimary = true;
                    break;
                case ControlDirection::ScatterFire:
                    input.fireScatter = true;
                    break;
            }
        }
    }

    bool is_pressed(ControlDirection direction) const {
        switch (direction) {
            case ControlDirection::Left:
                return input_.thrustLeft;
            case ControlDirection::Right:
                return input_.thrustRight;
            case ControlDirection::Up:
                return input_.thrustUp;
            case ControlDirection::Down:
                return input_.thrustDown;
            case ControlDirection::PrimaryFire:
                return input_.firePrimary;
            case ControlDirection::ScatterFire:
                return input_.fireScatter;
        }
        return false;
    }

    void draw_controls(const mobilegame::SquareViewport& square) const {
        const int controlsTop = square.y + square.size;
        const int controlsHeight = height_ - controlsTop;
        if (controlsHeight <= 0) {
            return;
        }

        glEnable(GL_SCISSOR_TEST);

        constexpr ControlDirection directions[] = {
            ControlDirection::Left,
            ControlDirection::Right,
            ControlDirection::Up,
            ControlDirection::Down,
            ControlDirection::PrimaryFire,
            ControlDirection::ScatterFire,
        };

        for (const auto direction : directions) {
            const Rect button = control_button_rect(square, direction);
            const bool pressed = is_pressed(direction);
            if (pressed) {
                draw_filled_rect(button, true);
                draw_control_icon(button, direction, false);
            } else {
                draw_rect_outline(button, true);
                draw_control_icon(button, direction, true);
            }
        }

        glDisable(GL_SCISSOR_TEST);
    }

    Rect control_cell_rect(
        const mobilegame::SquareViewport& square,
        ControlDirection direction) const {
        const int controlsTop = square.y + square.size;
        const int controlsHeight = height_ - controlsTop;
        if (controlsHeight <= 0) {
            return {};
        }

        int column = 0;
        int row = 0;
        switch (direction) {
            case ControlDirection::Up:
                column = 2;
                row = 1;
                break;
            case ControlDirection::Left:
                column = 1;
                row = 2;
                break;
            case ControlDirection::Down:
                column = 2;
                row = 2;
                break;
            case ControlDirection::Right:
                column = 3;
                row = 2;
                break;
            case ControlDirection::PrimaryFire:
                column = 3;
                row = 0;
                break;
            case ControlDirection::ScatterFire:
                column = 4;
                row = 0;
                break;
        }

        constexpr int kColumns = 5;
        constexpr int kRows = 3;
        const int cellWidth = width_ / kColumns;
        const int cellHeight = controlsHeight / kRows;
        const int x = column * cellWidth;
        const int y = controlsTop + row * cellHeight;

        return Rect{
            .x = x,
            .y = y,
            .width = column == kColumns - 1 ? width_ - x : cellWidth,
            .height = row == kRows - 1 ? height_ - y : cellHeight,
        };
    }

    Rect control_button_rect(
        const mobilegame::SquareViewport& square,
        ControlDirection direction) const {
        const Rect cell = control_cell_rect(square, direction);
        if (cell.width <= 0 || cell.height <= 0) {
            return {};
        }

        const int buttonSize = std::max(24, std::min(cell.width * 4 / 5, cell.height * 4 / 5));
        return Rect{
            .x = cell.x + (cell.width - buttonSize) / 2,
            .y = cell.y + (cell.height - buttonSize) / 2,
            .width = buttonSize,
            .height = buttonSize,
        };
    }

    void draw_rect_outline(const Rect& rect, bool white) const {
        const int thickness = std::max(2, rect.width / 18);

        draw_filled_rect(Rect{rect.x, rect.y, rect.width, thickness}, white);
        draw_filled_rect(Rect{rect.x, rect.y + rect.height - thickness, rect.width, thickness}, white);
        draw_filled_rect(Rect{rect.x, rect.y, thickness, rect.height}, white);
        draw_filled_rect(Rect{rect.x + rect.width - thickness, rect.y, thickness, rect.height}, white);
    }

    void draw_control_icon(const Rect& button, ControlDirection direction, bool white) const {
        static constexpr const char* kLeftIcon[] = {
            "...#...",
            "..##...",
            ".#####.",
            "#######",
            ".#####.",
            "..##...",
            "...#...",
        };
        static constexpr const char* kRightIcon[] = {
            "...#...",
            "...##..",
            ".#####.",
            "#######",
            ".#####.",
            "...##..",
            "...#...",
        };
        static constexpr const char* kUpIcon[] = {
            "...#...",
            "..###..",
            ".#####.",
            "#######",
            "...#...",
            "...#...",
            "...#...",
        };
        static constexpr const char* kDownIcon[] = {
            "...#...",
            "...#...",
            "...#...",
            "#######",
            ".#####.",
            "..###..",
            "...#...",
        };
        static constexpr const char* kPrimaryFireIcon[] = {
            "...#...",
            "..###..",
            "..###..",
            "...#...",
            "...#...",
            "..###..",
            ".#####.",
        };
        static constexpr const char* kScatterFireIcon[] = {
            "#.....#",
            ".#...#.",
            "..#.#..",
            "...#...",
            "..#.#..",
            ".#...#.",
            "#.....#",
        };

        const char* const* icon = kLeftIcon;
        switch (direction) {
            case ControlDirection::Left:
                icon = kLeftIcon;
                break;
            case ControlDirection::Right:
                icon = kRightIcon;
                break;
            case ControlDirection::Up:
                icon = kUpIcon;
                break;
            case ControlDirection::Down:
                icon = kDownIcon;
                break;
            case ControlDirection::PrimaryFire:
                icon = kPrimaryFireIcon;
                break;
            case ControlDirection::ScatterFire:
                icon = kScatterFireIcon;
                break;
        }

        constexpr int iconCells = 7;
        const int cellSize = std::max(2, button.width / 10);
        const int iconSize = cellSize * iconCells;
        const int startX = button.x + (button.width - iconSize) / 2;
        const int startY = button.y + (button.height - iconSize) / 2;

        for (int row = 0; row < iconCells; ++row) {
            for (int col = 0; col < iconCells; ++col) {
                if (icon[row][col] != '#') {
                    continue;
                }

                draw_filled_rect(
                    Rect{
                        .x = startX + col * cellSize,
                        .y = startY + row * cellSize,
                        .width = cellSize,
                        .height = cellSize,
                    },
                    white);
            }
        }
    }

    void draw_filled_rect(const Rect& rect, bool white) const {
        if (rect.width <= 0 || rect.height <= 0) {
            return;
        }

        const int x = std::clamp(rect.x, 0, width_);
        const int y = std::clamp(rect.y, 0, height_);
        const int right = std::clamp(rect.x + rect.width, 0, width_);
        const int bottom = std::clamp(rect.y + rect.height, 0, height_);
        const int clippedWidth = right - x;
        const int clippedHeight = bottom - y;
        if (clippedWidth <= 0 || clippedHeight <= 0) {
            return;
        }

        // OpenGL scissor coordinates use bottom-left as origin.
        glScissor(x, height_ - bottom, clippedWidth, clippedHeight);
        glClearColor(white ? 1.0F : 0.0F, white ? 1.0F : 0.0F, white ? 1.0F : 0.0F, 1.0F);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    bool init_display() {
        shutdown_display();

        constexpr EGLint configAttributes[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, 0,
            EGL_STENCIL_SIZE, 0,
            EGL_NONE,
        };

        constexpr EGLint contextAttributes[] = {
            EGL_CONTEXT_CLIENT_VERSION, 3,
            EGL_NONE,
        };

        EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display == EGL_NO_DISPLAY || eglInitialize(display, nullptr, nullptr) != EGL_TRUE) {
            log_error("eglInitialize failed");
            return false;
        }

        EGLConfig config = nullptr;
        EGLint configCount = 0;
        if (eglChooseConfig(display, configAttributes, &config, 1, &configCount) != EGL_TRUE ||
            configCount == 0) {
            log_error("eglChooseConfig failed");
            eglTerminate(display);
            return false;
        }

        EGLint nativeFormat = 0;
        eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &nativeFormat);
        ANativeWindow_setBuffersGeometry(app_->window, 0, 0, nativeFormat);

        EGLSurface surface = eglCreateWindowSurface(display, config, app_->window, nullptr);
        if (surface == EGL_NO_SURFACE) {
            log_error("eglCreateWindowSurface failed");
            eglTerminate(display);
            return false;
        }

        EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttributes);
        if (context == EGL_NO_CONTEXT) {
            log_error("eglCreateContext failed");
            eglDestroySurface(display, surface);
            eglTerminate(display);
            return false;
        }

        if (eglMakeCurrent(display, surface, surface, context) != EGL_TRUE) {
            log_error("eglMakeCurrent failed");
            eglDestroyContext(display, context);
            eglDestroySurface(display, surface);
            eglTerminate(display);
            return false;
        }

        eglSwapInterval(display, 1);

        display_ = display;
        surface_ = surface;
        context_ = context;
        refresh_dimensions();

        if (!renderer_.initialize()) {
            log_error("BitScreenRenderer initialization failed");
            shutdown_display();
            return false;
        }

        lastFrameTime_ = Clock::now();
        return true;
    }

    void refresh_dimensions() {
        if (display_ == EGL_NO_DISPLAY || surface_ == EGL_NO_SURFACE) {
            return;
        }

        eglQuerySurface(display_, surface_, EGL_WIDTH, &width_);
        eglQuerySurface(display_, surface_, EGL_HEIGHT, &height_);
    }

    void shutdown_display() {
        if (display_ == EGL_NO_DISPLAY) {
            return;
        }

        renderer_.shutdown();
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);

        if (context_ != EGL_NO_CONTEXT) {
            eglDestroyContext(display_, context_);
        }
        if (surface_ != EGL_NO_SURFACE) {
            eglDestroySurface(display_, surface_);
        }

        eglTerminate(display_);

        display_ = EGL_NO_DISPLAY;
        surface_ = EGL_NO_SURFACE;
        context_ = EGL_NO_CONTEXT;
        width_ = 0;
        height_ = 0;
    }

    android_app* app_ = nullptr;
    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLContext context_ = EGL_NO_CONTEXT;
    int width_ = 0;
    int height_ = 0;
    bool is_active_ = false;
    Clock::time_point lastFrameTime_ = Clock::now();
    // Current touch state. Android owns raw touches; Game receives only intent.
    mobilegame::GameInput input_;
    mobilegame::Game game_;
    mobilegame::BitScreenRenderer renderer_;
};

}  // namespace

void android_main(android_app* app) {
    app_dummy();
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON, 0);

    AndroidGameApp gameApp(app);
    app->userData = &gameApp;
    app->onAppCmd = AndroidGameApp::handle_app_command;
    app->onInputEvent = AndroidGameApp::handle_input;

    while (app->destroyRequested == 0) {
        int events = 0;
        android_poll_source* source = nullptr;

        while (ALooper_pollOnce(
                   gameApp.poll_timeout_millis(),
                   nullptr,
                   &events,
                   reinterpret_cast<void**>(&source)) >= 0) {
            if (source != nullptr) {
                source->process(app, source);
            }

            if (app->destroyRequested != 0) {
                return;
            }
        }

        gameApp.tick();
    }
}
