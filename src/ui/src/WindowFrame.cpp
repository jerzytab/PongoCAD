#include "WindowFrame.hpp"

#include <QGuiApplication>
#include <QWidget>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 // the sizes at the scale of the screen
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#endif

namespace pongocad::ui {

bool hasOwnFrame() {
    return QGuiApplication::platformName() == QLatin1String{"windows"};
}

#ifdef Q_OS_WIN

namespace {

/// What of a maximized window is outside the screen, and where it is resized otherwise.
int borderOf(HWND window) {
    const UINT dpi = GetDpiForWindow(window);
    return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

LRESULT withoutCaption(const MSG& message) {
    auto& area = reinterpret_cast<NCCALCSIZE_PARAMS*>(message.lParam)->rgrc[0];
    const LONG top = area.top;
    const LRESULT result = DefWindowProcW(message.hwnd, message.message, message.wParam, message.lParam);
    if (result != 0) {
        return result;
    }
    area.top = top;
    if (IsZoomed(message.hwnd)) {
        area.top += borderOf(message.hwnd);
        APPBARDATA bar{};
        bar.cbSize = sizeof(bar);
        if ((SHAppBarMessage(ABM_GETSTATE, &bar) & ABS_AUTOHIDE) != 0) {
            --area.bottom; // a window over the whole screen would not let the taskbar come out
        }
    }
    return 0;
}

LRESULT placeAt(const QWidget& window, const MSG& message, const std::function<bool(const QPoint&)>& isCaption) {
    const LRESULT usual = DefWindowProcW(message.hwnd, message.message, message.wParam, message.lParam);
    if (usual != HTCLIENT) {
        return usual;
    }
    POINT at{GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam)};
    ScreenToClient(message.hwnd, &at);
    RECT area{};
    GetClientRect(message.hwnd, &area);
    const int border = borderOf(message.hwnd);
    if (!IsZoomed(message.hwnd) && at.y < border / 2) {
        return at.x < border ? HTTOPLEFT : at.x >= area.right - border ? HTTOPRIGHT : HTTOP;
    }
    const auto point = (QPointF{static_cast<qreal>(at.x), static_cast<qreal>(at.y)} / window.devicePixelRatioF()).toPoint();
    return isCaption(point) ? HTCAPTION : HTCLIENT;
}

} // namespace

void refreshFrame(QWidget& window) {
    SetWindowPos(
        reinterpret_cast<HWND>(window.winId()), nullptr, 0, 0, 0, 0,
        SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE
    );
}

std::optional<qintptr> frameAnswer(const QWidget& window, void* message, const std::function<bool(const QPoint&)>& isCaption) {
    const auto& given = *static_cast<const MSG*>(message);
    if (given.message == WM_NCCALCSIZE && given.wParam != 0) {
        return withoutCaption(given);
    }
    if (given.message == WM_NCHITTEST) {
        return placeAt(window, given, isCaption);
    }
    return std::nullopt;
}

#else

void refreshFrame(QWidget& /*window*/) {}

std::optional<qintptr> frameAnswer(const QWidget&, void*, const std::function<bool(const QPoint&)>&) {
    return std::nullopt;
}

#endif

} // namespace pongocad::ui
