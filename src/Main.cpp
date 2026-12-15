#include "PuzzleView.h"
#include "Version.h"
#include <algorithm>
#include <mutex>
#include <thread>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpszClassName = WINDOW_CLASS;
    wc.lpfnWndProc = MapWindow;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc)) return 1;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int width = std::min(1420L, work.right - work.left);
    int height = std::min(930L, work.bottom - work.top);
    HWND window = CreateWindowW(WINDOW_CLASS, WINDOW_TITLE, WS_OVERLAPPEDWINDOW,
        (work.left + work.right - width) / 2, (work.top + work.bottom - height) / 2,
        width, height, nullptr, nullptr, instance, nullptr);
    if (!window) {
        MessageBoxW(nullptr, L"지도를 열 수 없습니다.", WINDOW_TITLE, MB_ICONERROR);
        return 1;
    }
    ShowWindow(window, show);

    std::mutex mutex;
    MapState latest;
    std::jthread monitor([&](std::stop_token stop) {
        using namespace std::chrono_literals;
        GameReader reader;
        while (!stop.stop_requested()) {
            MapState state = reader.Poll();
            bool live = state.status == Connection::Live;
            {
                std::lock_guard lock(mutex);
                if (state != latest) {
                    latest = std::move(state);
                    PostMessageW(window, WM_MAP_STATE, 0, 0);
                }
            }
            for (int i = 0; i < (live ? 1 : 10) && !stop.stop_requested(); ++i)
                std::this_thread::sleep_for(100ms);
        }
    });

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (message.message == WM_MAP_STATE && message.hwnd == window) {
            MapState state;
            {
                std::lock_guard lock(mutex);
                state = latest;
            }
            UpdateMap(std::move(state));
        } else {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return 0;
}
