// Global hotkeys on Windows through a low-level keyboard hook (WH_KEYBOARD_LL)
// on a dedicated thread. Unlike RegisterHotKey it reports releases (needed
// for push-to-talk), and the hook passes every key on, so the focused app
// (a game, a chat app) still receives it.
//
// Mouse side buttons arrive as raw input on a message-only window of the same
// thread. A low-level mouse hook would sit in the way of every mouse movement;
// raw input is a copy and delays nothing. It is on only while a hotkey uses a
// side button.

#include "global_hotkeys.hpp"
#include "hotkey_keys.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace vox::app {
namespace {

class WindowsHotkeys final : public GlobalHotkeys {
public:
    WindowsHotkeys() = default;
    WindowsHotkeys(const WindowsHotkeys&) = delete;
    WindowsHotkeys& operator=(const WindowsHotkeys&) = delete;
    WindowsHotkeys(WindowsHotkeys&&) = delete;
    WindowsHotkeys& operator=(WindowsHotkeys&&) = delete;
    ~WindowsHotkeys() override { stop(); }

    [[nodiscard]] Status setBindings(const std::vector<HotkeyBinding>& bindings) override {
        std::vector<KeyMatcher::Binding> natives;
        std::string refused;
        for (const HotkeyBinding& b : bindings) {
            const auto vk = windowsVirtualKey(b.combination);
            if (!vk) {
                refused +=
                    (refused.empty() ? "" : ", ") + hotkeyDisplayText(b.combination).toStdString();
                continue;
            }
            const Qt::KeyboardModifiers m = b.combination.keyboardModifiers();
            natives.push_back({b.id, *vk, m.testFlag(Qt::ControlModifier),
                               m.testFlag(Qt::ShiftModifier), m.testFlag(Qt::AltModifier),
                               m.testFlag(Qt::MetaModifier)});
        }
        const bool any = !natives.empty();
        const bool mouse = std::ranges::any_of(natives, [](const KeyMatcher::Binding& b) {
            return b.key == VK_XBUTTON1 || b.key == VK_XBUTTON2;
        });
        std::vector<int> released;
        {
            const std::scoped_lock lock(mutex_);
            released = matcher_.setBindings(natives);
        }
        // A held key whose hotkey went away is released now, or push-to-talk
        // would keep talking.
        for (const int id : released) {
            deliver(id, false);
        }
        if (any) {
            if (auto started = ensureStarted(); !started) {
                return started;
            }
        }
        if (window_ != nullptr && mouse != mouseOn_) {
            // Answered on the hook's thread, which owns the window.
            if (SendMessageW(window_, kListenToMouse, mouse ? 1 : 0, 0) == 0 && mouse) {
                return makeError(ErrorCode::HotkeyRegistrationFailed,
                                 "Windows did not let Voxwright listen for the mouse side "
                                 "buttons. Restart Voxwright, or choose a key instead.");
            }
            mouseOn_ = mouse;
        }
        if (!refused.empty()) {
            return makeError(ErrorCode::HotkeyRegistrationFailed,
                             "These keys cannot be global hotkeys: " + refused +
                                 ". Choose a letter, number, or function key, with Ctrl, Alt, "
                                 "Shift, or Win if you like.");
        }
        return {};
    }

    [[nodiscard]] bool supported() const override { return true; }

private:
    Status ensureStarted() {
        if (thread_.joinable()) {
            return {};
        }
        std::promise<DWORD> ready;
        std::future<DWORD> result = ready.get_future();
        thread_ = std::thread([this, promise = std::move(ready)]() mutable { run(promise); });
        const DWORD error = result.get();
        if (error != 0) {
            thread_.join();
            return makeError(ErrorCode::HotkeyRegistrationFailed,
                             "Windows refused the keyboard hook that global hotkeys need "
                             "(error " +
                                 std::to_string(error) +
                                 "). Restart Voxwright; if security software blocks keyboard "
                                 "hooks, allow Voxwright in it.");
        }
        return {};
    }

    void run(std::promise<DWORD>& ready) {
        MSG msg{};
        // Create this thread's message queue before anyone posts to it.
        PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
        threadId_.store(GetCurrentThreadId());
        active_.store(this);
        HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &WindowsHotkeys::hookProc,
                                       GetModuleHandleW(nullptr), 0);
        if (hook == nullptr) {
            const DWORD error = GetLastError();
            active_.store(nullptr);
            ready.set_value(error != 0 ? error : DWORD{1});
            return;
        }
        window_ = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
        if (window_ != nullptr) {
            SetWindowLongPtrW(window_, GWLP_WNDPROC,
                              reinterpret_cast<LONG_PTR>(&WindowsHotkeys::windowProc));
        }
        ready.set_value(0);
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            DispatchMessageW(&msg);
        }
        if (window_ != nullptr) {
            DestroyWindow(window_);
        }
        UnhookWindowsHookEx(hook);
        active_.store(nullptr);
    }

    void stop() {
        if (thread_.joinable()) {
            PostThreadMessageW(threadId_.load(), WM_QUIT, 0, 0);
            thread_.join();
        }
    }

    static bool listenToMouse(HWND window, bool on) {
        RAWINPUTDEVICE device{};
        device.usUsagePage = 0x01; // generic desktop
        device.usUsage = 0x02;     // mouse
        device.dwFlags = on ? RIDEV_INPUTSINK : RIDEV_REMOVE;
        device.hwndTarget = on ? window : nullptr;
        return RegisterRawInputDevices(&device, 1, sizeof(device)) != FALSE;
    }

    static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == kListenToMouse) {
            return listenToMouse(window, wParam != 0) ? 1 : 0;
        }
        if (message == WM_INPUT) {
            RAWINPUT input{};
            UINT size = sizeof(input);
            WindowsHotkeys* self = active_.load();
            if (self != nullptr &&
                GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &input, &size,
                                sizeof(RAWINPUTHEADER)) != static_cast<UINT>(-1) &&
                input.header.dwType == RIM_TYPEMOUSE) {
                const USHORT buttons = input.data.mouse.usButtonFlags;
                for (const auto& [vk, down, up] :
                     {std::tuple{VK_XBUTTON1, RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP},
                      std::tuple{VK_XBUTTON2, RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP}}) {
                    if ((buttons & (down | up)) != 0) {
                        self->onKey(static_cast<std::uint32_t>(vk), (buttons & down) != 0,
                                    (buttons & up) != 0);
                    }
                }
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    static LRESULT CALLBACK hookProc(int code, WPARAM wParam, LPARAM lParam) {
        if (code == HC_ACTION) {
            if (WindowsHotkeys* self = active_.load()) {
                const auto* key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
                const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
                const bool up = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;
                self->onKey(static_cast<std::uint32_t>(key->vkCode), down, up);
            }
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    static bool held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

    void onKey(std::uint32_t vk, bool down, bool up) {
        std::array<KeyMatcher::Event, 8> events{};
        std::size_t count = 0;
        {
            const KeyMatcher::Modifiers modifiers{held(VK_CONTROL), held(VK_SHIFT), held(VK_MENU),
                                                  held(VK_LWIN) || held(VK_RWIN)};
            const std::scoped_lock lock(mutex_);
            count = matcher_.onKey(vk, down, up, modifiers, events);
        }
        for (std::size_t i = 0; i < count; ++i) {
            deliver(events[i].id, events[i].pressed);
        }
    }

    static constexpr UINT kListenToMouse = WM_APP + 1; ///< wParam: 1 on, 0 off.
    static inline std::atomic<WindowsHotkeys*> active_{nullptr};
    HWND window_ = nullptr; ///< Set by the thread before ensureStarted() returns.
    bool mouseOn_ = false;
    std::mutex mutex_;
    KeyMatcher matcher_;
    std::thread thread_;
    std::atomic<DWORD> threadId_{0};
};

} // namespace

std::unique_ptr<GlobalHotkeys> createPlatformHotkeys() {
    return std::make_unique<WindowsHotkeys>();
}

} // namespace vox::app
