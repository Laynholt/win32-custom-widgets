#include <wcw/Controls.h>
#include <wcw/Geometry.h>
#include <wcw/Runtime.h>

#include "Internal.h"
#include "Accessibility.h"
#include "Paint.h"

#include <algorithm>
#include <memory>
#include <windowsx.h>

namespace wcw {
namespace {

constexpr wchar_t SegmentedClass[] = L"WcwSegmented";
constexpr float PillInsetDip = 3.0f;

struct SegmentedState {
    std::vector<SegmentItem> items;
    int selectedIndex{};
    int hotIndex{-1};
    int pressedIndex{-1};
    bool trackingMouse{};
};

bool IsSegmentedWindow(HWND window) {
    return internal::IsLibraryWindow(window, SegmentedClass);
}

int Count(const SegmentedState& state) {
    return static_cast<int>(state.items.size());
}

// Segment i covers [i*W/n, (i+1)*W/n): no gaps, and the widths sum to exactly W.
RECT SegmentBounds(const RECT& client, int count, int index) {
    const long long width = client.right - client.left;
    return {client.left + static_cast<LONG>(width * index / count), client.top,
            client.left + static_cast<LONG>(width * (index + 1) / count), client.bottom};
}

int HitTest(HWND window, const SegmentedState& state, POINT point) {
    RECT client{};
    GetClientRect(window, &client);
    if (!PtInRect(&client, point)) return -1;
    for (int index = 0; index < Count(state); ++index) {
        const auto bounds = SegmentBounds(client, Count(state), index);
        if (point.x >= bounds.left && point.x < bounds.right) return index;
    }
    return -1;
}

void SyncAccessibility(HWND window, const SegmentedState& state) {
    RECT client{};
    GetClientRect(window, &client);
    std::vector<internal::AccessibleMenuItem> items;
    items.reserve(state.items.size());
    for (int index = 0; index < Count(state); ++index) {
        const auto& item = state.items[static_cast<std::size_t>(index)];
        items.push_back({.text = item.text,
                         .screenBounds = SegmentBounds(client, Count(state), index),
                         .row = index,
                         .enabled = item.enabled,
                         .checked = index == state.selectedIndex});
    }
    const int focused = GetFocus() == window ? state.selectedIndex + 1 : 0;
    internal::UpdateSegmentedAccessibility(window, std::move(items), focused);
}

// Updates state and MSAA first: the parent may destroy the control while handling the notification.
bool Select(HWND window, SegmentedState& state, int index) {
    const int oldIndex = state.selectedIndex;
    if (index == oldIndex || index < 0 || index >= Count(state)) return false;
    state.selectedIndex = index;
    InvalidateRect(window, nullptr, FALSE);
    SyncAccessibility(window, state);
    internal::NotifyAccessibility(window, EVENT_OBJECT_SELECTION, index + 1);
    internal::NotifyAccessibility(window, EVENT_OBJECT_STATECHANGE, oldIndex + 1);
    internal::NotifyAccessibility(window, EVENT_OBJECT_STATECHANGE, index + 1);
    SelectionChangedNotification notification{
        {window, static_cast<UINT_PTR>(GetDlgCtrlID(window)), WCN_SELECTION_CHANGED},
        oldIndex,
        index,
        state.items[static_cast<std::size_t>(oldIndex)].id,
        state.items[static_cast<std::size_t>(index)].id};
    SendMessageW(GetParent(window), WM_NOTIFY, notification.header.idFrom,
                 reinterpret_cast<LPARAM>(&notification));
    return true;
}

// Nearest enabled item from `start` in `direction`, or -1.
int FindEnabled(const SegmentedState& state, int start, int direction) {
    for (int index = start; index >= 0 && index < Count(state); index += direction)
        if (state.items[static_cast<std::size_t>(index)].enabled) return index;
    return -1;
}

void SetHot(HWND window, SegmentedState& state, int index) {
    if (state.hotIndex == index) return;
    state.hotIndex = index;
    InvalidateRect(window, nullptr, FALSE);
}

void CancelPress(HWND window, SegmentedState& state) {
    if (state.pressedIndex < 0) return;
    state.pressedIndex = -1;
    InvalidateRect(window, nullptr, FALSE);
}

void PaintSegmented(HWND window, HDC target, const SegmentedState& state) {
    RECT bounds{};
    GetClientRect(window, &bounds);
    paint::Buffer buffer(target, bounds);
    if (!buffer) return;
    const auto dpi = paint::Dpi(window);
    const auto style = ResolveStyle(GetTheme(), internal::WindowStyleOverride(window));
    const bool enabled = IsWindowEnabled(window) != FALSE;
    paint::Clear(buffer.dc(), bounds, style.surface);
    Gdiplus::Graphics graphics(buffer.dc());

    const Gdiplus::RectF shape{0, 0, static_cast<float>(bounds.right),
                               static_cast<float>(bounds.bottom)};
    const float radius = paint::ToPixels(style.cornerRadiusDip, dpi);
    const float borderWidth = paint::ToPixels(style.borderWidthDip, dpi);
    paint::Fill(graphics, shape, radius, enabled ? style.background : style.disabledSurface,
                borderWidth * 0.5f);
    paint::Border(graphics, shape, radius, style.border, borderWidth);

    const float inset = paint::ToPixels(PillInsetDip, dpi);
    const float pillRadius = (std::max)(0.0f, radius - inset);
    const auto font = paint::Font(style.font, dpi);
    for (int index = 0; index < Count(state); ++index) {
        const auto& item = state.items[static_cast<std::size_t>(index)];
        const auto segment = SegmentBounds(bounds, Count(state), index);
        const Gdiplus::RectF pill{segment.left + inset, segment.top + inset,
                                  (std::max)(0.0f, segment.right - segment.left - inset * 2),
                                  (std::max)(0.0f, segment.bottom - segment.top - inset * 2)};
        const bool selected = index == state.selectedIndex;
        const bool active = enabled && item.enabled;
        const bool pressed = active && index == state.pressedIndex && index == state.hotIndex;
        const bool hot = active && index == state.hotIndex && state.pressedIndex < 0;
        if (selected)
            paint::Fill(graphics, pill, pillRadius, enabled ? style.selected : style.border);
        else if (pressed || hot)
            paint::Fill(graphics, pill, pillRadius, pressed ? style.pressed : style.hover);
        if (selected && enabled && GetFocus() == window)
            paint::Border(graphics, pill, pillRadius, style.focus,
                          paint::ToPixels(style.focusWidthDip, dpi));

        const Color color = !active ? style.disabledText
                          : selected || hot || pressed ? style.text
                                                       : style.mutedText;
        RECT text{static_cast<LONG>(pill.X), segment.top,
                  static_cast<LONG>(pill.X + pill.Width), segment.bottom};
        paint::Text(buffer.dc(), item.text, text, font, color,
                    DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
}

LRESULT SegmentedProcImpl(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto state = reinterpret_cast<SegmentedState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto options = static_cast<const SegmentedControlOptions*>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        auto created = std::make_unique<SegmentedState>();
        created->items = options->items;
        created->selectedIndex = std::clamp(options->selectedIndex, 0, Count(*created) - 1);
        internal::RegisterWindow(window);
        state = created.release();
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }

    LRESULT shared{};
    if (internal::HandleControlMessage(window, message, wParam, lParam, shared)) return shared;
    switch (message) {
    case WM_NCDESTROY:
        if (GetCapture() == window) ReleaseCapture();
        delete state;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        return DefWindowProcW(window, message, wParam, lParam);
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SIZE:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (state) SyncAccessibility(window, *state);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_ENABLE:
        if (state && !wParam) {
            CancelPress(window, *state);
            if (GetCapture() == window) ReleaseCapture();
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        if (state) CancelPress(window, *state);
        if (message == WM_CANCELMODE && GetCapture() == window) ReleaseCapture();
        return 0;
    case WM_MOUSEMOVE:
        if (state) {
            if (!state->trackingMouse) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                state->trackingMouse = TrackMouseEvent(&track) != FALSE;
            }
            SetHot(window, *state, HitTest(window, *state, {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}));
        }
        return 0;
    case WM_MOUSELEAVE:
        if (state) {
            state->trackingMouse = false;
            SetHot(window, *state, -1);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (state && IsWindowEnabled(window)) {
            SetFocus(window);
            const int index = HitTest(window, *state, {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            if (index >= 0 && state->items[static_cast<std::size_t>(index)].enabled) {
                SetCapture(window);
                state->pressedIndex = index;
                state->hotIndex = index;
                InvalidateRect(window, nullptr, FALSE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (state && state->pressedIndex >= 0) {
            const int pressed = state->pressedIndex;
            const int index = HitTest(window, *state, {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            CancelPress(window, *state);
            if (GetCapture() == window) ReleaseCapture();
            if (index == pressed) Select(window, *state, index);
        }
        return 0;
    case WM_KEYDOWN: {
        if (!state || !IsWindowEnabled(window)) return 0;
        int target = -1;
        switch (wParam) {
        case VK_LEFT:
        case VK_UP: target = FindEnabled(*state, state->selectedIndex - 1, -1); break;
        case VK_RIGHT:
        case VK_DOWN: target = FindEnabled(*state, state->selectedIndex + 1, 1); break;
        case VK_HOME: target = FindEnabled(*state, 0, 1); break;
        case VK_END: target = FindEnabled(*state, Count(*state) - 1, -1); break;
        default: break;
        }
        if (target >= 0) Select(window, *state, target);
        return 0;
    }
    case internal::MenuActivateAccessibleMessage:
        if (state && IsWindowEnabled(window) && static_cast<int>(wParam) < Count(*state) &&
            state->items[wParam].enabled)
            Select(window, *state, static_cast<int>(wParam));
        return 0;
    case internal::SegmentSetSelectionMessage: {
        if (!state) return FALSE;
        const int index = static_cast<int>(static_cast<INT_PTR>(wParam));
        if (index < 0 || index >= Count(*state)) return FALSE;
        Select(window, *state, index);
        return TRUE;
    }
    case internal::SegmentGetSelectionMessage:
        return state ? state->selectedIndex : -1;
    case internal::SegmentSetEnabledMessage: {
        if (!state) return FALSE;
        const int index = static_cast<int>(static_cast<INT_PTR>(wParam));
        if (index < 0 || index >= Count(*state)) return FALSE;
        auto& item = state->items[static_cast<std::size_t>(index)];
        if (item.enabled != (lParam != 0)) {
            item.enabled = lParam != 0;
            if (!item.enabled && state->pressedIndex == index) {
                CancelPress(window, *state);
                if (GetCapture() == window) ReleaseCapture();
            }
            InvalidateRect(window, nullptr, FALSE);
            SyncAccessibility(window, *state);
            internal::NotifyAccessibility(window, EVENT_OBJECT_STATECHANGE, index + 1);
        }
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        const auto target = BeginPaint(window, &ps);
        if (state) PaintSegmented(window, target, *state);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (state) PaintSegmented(window, reinterpret_cast<HDC>(wParam), *state);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

} // namespace

HWND CreateSegmentedControl(const SegmentedControlOptions& options) {
    if (!options.parent || !IsWindow(options.parent)) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return nullptr;
    }
    if (options.items.empty()) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return nullptr;
    }
    const auto dpi = paint::Dpi(options.parent);
    const auto window = CreateWindowExW(
        0, SegmentedClass, options.text.c_str(), WS_CHILD | WS_TABSTOP | options.style,
        DipToPx(options.bounds.x, dpi), DipToPx(options.bounds.y, dpi),
        DipToPx(options.bounds.width, dpi), DipToPx(options.bounds.height, dpi), options.parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(options.id)), internal::Instance(),
        const_cast<SegmentedControlOptions*>(&options));
    if (!window) return nullptr;
    SetStyleOverride(window, options.appearance);
    internal::RegisterSegmentedAccessibility(window, options, {});
    SyncAccessibility(window, *reinterpret_cast<SegmentedState*>(
                                  GetWindowLongPtrW(window, GWLP_USERDATA)));
    return window;
}

bool SetSegmentSelection(HWND segmentedControl, int index) {
    if (!IsSegmentedWindow(segmentedControl)) return false;
    // The parent may destroy the control inside its notification handler.
    if (SendMessageW(segmentedControl, internal::SegmentSetSelectionMessage,
                     static_cast<WPARAM>(static_cast<INT_PTR>(index)), 0) != FALSE)
        return true;
    SetLastError(ERROR_INVALID_PARAMETER);
    return false;
}

int GetSegmentSelection(HWND segmentedControl) {
    return IsSegmentedWindow(segmentedControl)
        ? static_cast<int>(SendMessageW(segmentedControl, internal::SegmentGetSelectionMessage, 0, 0))
        : -1;
}

bool SetSegmentEnabled(HWND segmentedControl, int index, bool enabled) {
    if (!IsSegmentedWindow(segmentedControl)) return false;
    if (SendMessageW(segmentedControl, internal::SegmentSetEnabledMessage,
                     static_cast<WPARAM>(static_cast<INT_PTR>(index)), enabled) != FALSE)
        return true;
    SetLastError(ERROR_INVALID_PARAMETER);
    return false;
}

namespace internal {
bool RegisterSegmentedControlClass() {
    return RegisterControlClass(SegmentedClass, SafeWindowProc<SegmentedProcImpl>);
}
} // namespace internal
} // namespace wcw
