#include "Test.h"

#include <wcw/Controls.h>
#include <wcw/Geometry.h>
#include <wcw/Runtime.h>

#include <oleacc.h>

#include <string>

namespace {

int notifications{};
wcw::SelectionChangedNotification last{};
bool destroyOnChange{};

LRESULT CALLBACK ParentProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NOTIFY) {
        const auto* header = reinterpret_cast<const NMHDR*>(lParam);
        if (header && header->code == wcw::WCN_SELECTION_CHANGED) {
            last = *reinterpret_cast<const wcw::SelectionChangedNotification*>(lParam);
            ++notifications;
            if (destroyOnChange) DestroyWindow(header->hwndFrom);
            return 0;
        }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

struct ThreadCheck { HWND control; bool changed{}; DWORD error{}; };
DWORD WINAPI WrongThread(void* value) {
    auto& check = *static_cast<ThreadCheck*>(value);
    check.changed = wcw::SetSegmentSelection(check.control, 0);
    check.error = GetLastError();
    return 0;
}

RECT Segment(HWND control, int index, int count) {
    RECT client{};
    GetClientRect(control, &client);
    return {client.right * index / count, 0, client.right * (index + 1) / count, client.bottom};
}

LPARAM Center(const RECT& rect) {
    return MAKELPARAM((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);
}

void Click(HWND control, int index, int count, int releaseIndex = -1) {
    SendMessageW(control, WM_LBUTTONDOWN, MK_LBUTTON, Center(Segment(control, index, count)));
    SendMessageW(control, WM_LBUTTONUP, 0,
                 Center(Segment(control, releaseIndex < 0 ? index : releaseIndex, count)));
}

void Key(HWND control, WPARAM key) {
    SendMessageW(control, WM_KEYDOWN, key, 0);
    SendMessageW(control, WM_KEYUP, key, 0);
}

COLORREF Rgb(wcw::Color color) { return RGB(color.r, color.g, color.b); }

// Samples avoid text: selected pill near its top edge, plate background between border and pill.
void CheckPaint(HWND control, int count, wcw::Color selected, wcw::Color background,
                wcw::Color surface) {
    RECT rect{};
    CHECK(GetClientRect(control, &rect));
    const auto screen = GetDC(control);
    const auto dc = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen, rect.right, rect.bottom);
    const auto old = SelectObject(dc, bitmap);
    SendMessageW(control, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
    const auto dpi = GetDpiForWindow(control);
    const auto chosen = Segment(control, wcw::GetSegmentSelection(control), count);
    const auto other = Segment(control, wcw::GetSegmentSelection(control) == 0 ? 1 : 0, count);
    CHECK(GetPixel(dc, (chosen.left + chosen.right) / 2, wcw::DipToPx(6, dpi)) == Rgb(selected));
    CHECK(GetPixel(dc, (other.left + other.right) / 2, wcw::DipToPx(2, dpi)) == Rgb(background));
    CHECK(GetPixel(dc, 0, 0) == Rgb(surface));
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(control, screen);
}

} // namespace

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto instance = GetModuleHandleW(nullptr);
    CHECK(wcw::Initialize(instance));
    const WNDCLASSW cls{.lpfnWndProc = ParentProc, .hInstance = instance,
                       .lpszClassName = L"WcwSegmentedTestParent"};
    CHECK(RegisterClassW(&cls));
    const auto parent = CreateWindowExW(WS_EX_CONTROLPARENT, cls.lpszClassName, L"",
        WS_OVERLAPPEDWINDOW, 0, 0, 700, 400, nullptr, nullptr, instance, nullptr);

    wcw::SegmentedControlOptions options;
    options.id = 72;
    options.bounds = {10, 10, 400, 34};
    options.style = WS_VISIBLE;
    options.accessibleName = L"Mode";
    options.items = {{L"A", 11}, {L"B", 22, false}, {L"C", 33}, {L"D", 44}};
    CHECK(!wcw::CreateSegmentedControl(options));
    CHECK(GetLastError() == ERROR_INVALID_WINDOW_HANDLE);
    options.parent = parent;
    auto empty = options;
    empty.items.clear();
    CHECK(!wcw::CreateSegmentedControl(empty));
    CHECK(GetLastError() == ERROR_INVALID_PARAMETER);
    options.selectedIndex = 99;
    const auto clamped = wcw::CreateSegmentedControl(options);
    CHECK(wcw::GetSegmentSelection(clamped) == 3);
    DestroyWindow(clamped);
    options.selectedIndex = -5;
    const auto control = wcw::CreateSegmentedControl(options);
    CHECK(control);
    if (!control) return 1;
    CHECK(wcw::GetSegmentSelection(control) == 0);
    ShowWindow(parent, SW_SHOWNOACTIVATE);

    // Mouse: release over the pressed item selects it; selected, disabled and dragged-off clicks don't.
    Click(control, 2, 4);
    CHECK(notifications == 1);
    CHECK(last.header.hwndFrom == control && last.header.idFrom == 72);
    CHECK(last.oldIndex == 0 && last.newIndex == 2 && last.oldId == 11 && last.newId == 33);
    CHECK(wcw::GetSegmentSelection(control) == 2);
    Click(control, 2, 4);
    Click(control, 1, 4);
    Click(control, 0, 4, 3);
    CHECK(notifications == 1);
    CHECK(wcw::GetSegmentSelection(control) == 2);

    // Keyboard skips disabled items and stops at the ends.
    CHECK(SendMessageW(control, WM_GETDLGCODE, 0, 0) == DLGC_WANTARROWS);
    Key(control, VK_LEFT);
    CHECK(wcw::GetSegmentSelection(control) == 0);
    Key(control, VK_LEFT);
    Key(control, VK_UP);
    CHECK(notifications == 2);
    Key(control, VK_RIGHT);
    CHECK(wcw::GetSegmentSelection(control) == 2);
    Key(control, VK_DOWN);
    CHECK(wcw::GetSegmentSelection(control) == 3);
    Key(control, VK_RIGHT);
    CHECK(notifications == 4);
    Key(control, VK_HOME);
    CHECK(wcw::GetSegmentSelection(control) == 0);
    Key(control, VK_END);
    CHECK(wcw::GetSegmentSelection(control) == 3);
    Key(control, VK_SPACE);
    Key(control, VK_RETURN);
    CHECK(notifications == 6);

    // Programmatic selection notifies on change and may pick a disabled item.
    CHECK(wcw::SetSegmentSelection(control, 3));
    CHECK(notifications == 6);
    CHECK(wcw::SetSegmentSelection(control, 1));
    CHECK(notifications == 7 && last.oldIndex == 3 && last.newIndex == 1 && last.newId == 22);
    CHECK(!wcw::SetSegmentSelection(control, 4));
    CHECK(GetLastError() == ERROR_INVALID_PARAMETER);
    CHECK(!wcw::SetSegmentSelection(control, -1));
    CHECK(!wcw::SetSegmentSelection(parent, 0));
    CHECK(GetLastError() == ERROR_INVALID_WINDOW_HANDLE);
    CHECK(wcw::GetSegmentSelection(parent) == -1);
    ThreadCheck threadCheck{control};
    const auto thread = CreateThread(nullptr, 0, WrongThread, &threadCheck, 0, nullptr);
    CHECK(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0);
    CloseHandle(thread);
    CHECK(!threadCheck.changed && threadCheck.error == ERROR_INVALID_WINDOW_HANDLE);
    CHECK(wcw::GetSegmentSelection(control) == 1);

    // Item availability.
    CHECK(wcw::SetSegmentEnabled(control, 2, false));
    Click(control, 2, 4);
    CHECK(wcw::GetSegmentSelection(control) == 1 && notifications == 7);
    CHECK(wcw::SetSegmentEnabled(control, 2, true));
    Click(control, 2, 4);
    CHECK(wcw::GetSegmentSelection(control) == 2 && notifications == 8);
    CHECK(!wcw::SetSegmentEnabled(control, 9, true));
    CHECK(GetLastError() == ERROR_INVALID_PARAMETER);
    EnableWindow(control, FALSE);
    Click(control, 0, 4);
    Key(control, VK_HOME);
    CHECK(wcw::GetSegmentSelection(control) == 2);
    EnableWindow(control, TRUE);

    // MSAA: grouping with one radio-button child per item.
    IAccessible* accessible{};
    CHECK(SUCCEEDED(AccessibleObjectFromWindow(control, OBJID_CLIENT, IID_IAccessible,
                                             reinterpret_cast<void**>(&accessible))));
    if (accessible) {
        VARIANT child{};
        child.vt = VT_I4;
        VARIANT value{};
        CHECK(SUCCEEDED(accessible->get_accRole(child, &value)));
        CHECK(value.vt == VT_I4 && value.lVal == ROLE_SYSTEM_GROUPING);
        BSTR name{};
        CHECK(SUCCEEDED(accessible->get_accName(child, &name)));
        CHECK(name && std::wstring(name) == L"Mode");
        SysFreeString(name);
        long count{};
        CHECK(SUCCEEDED(accessible->get_accChildCount(&count)) && count == 4);
        child.lVal = 2;
        CHECK(SUCCEEDED(accessible->get_accRole(child, &value)));
        CHECK(value.vt == VT_I4 && value.lVal == ROLE_SYSTEM_RADIOBUTTON);
        CHECK(SUCCEEDED(accessible->get_accName(child, &name)));
        CHECK(name && std::wstring(name) == L"B");
        SysFreeString(name);
        CHECK(SUCCEEDED(accessible->get_accState(child, &value)));
        CHECK((value.lVal & STATE_SYSTEM_UNAVAILABLE) && !(value.lVal & STATE_SYSTEM_CHECKED));
        child.lVal = 3;
        CHECK(SUCCEEDED(accessible->get_accState(child, &value)));
        CHECK((value.lVal & STATE_SYSTEM_CHECKED) && !(value.lVal & STATE_SYSTEM_UNAVAILABLE));
        long left{}, top{}, width{}, height{};
        CHECK(SUCCEEDED(accessible->accLocation(&left, &top, &width, &height, child)));
        RECT expected = Segment(control, 2, 4);
        MapWindowPoints(control, nullptr, reinterpret_cast<POINT*>(&expected), 2);
        CHECK(left == expected.left && top == expected.top &&
              width == expected.right - expected.left && height == expected.bottom - expected.top);
        child.lVal = 4;
        CHECK(SUCCEEDED(accessible->accDoDefaultAction(child)));
        CHECK(wcw::GetSegmentSelection(control) == 3 && notifications == 9);
        child.lVal = 2;
        CHECK(accessible->accDoDefaultAction(child) == E_ACCESSDENIED);
        accessible->Release();
    }

    // Pixels follow the theme and local overrides.
    SetFocus(parent);
    const auto dark = wcw::DarkTheme().palette;
    CheckPaint(control, 4, dark.selected, dark.input, dark.window);
    wcw::SetTheme(wcw::LightTheme());
    const auto light = wcw::LightTheme().palette;
    CheckPaint(control, 4, light.selected, light.input, light.window);
    const auto pink = wcw::Color::FromRgb(220, 40, 90);
    const auto teal = wcw::Color::FromRgb(20, 140, 130);
    const auto sand = wcw::Color::FromRgb(230, 210, 170);
    CHECK(wcw::SetStyleOverride(control, {.background = teal, .selected = pink, .surface = sand}));
    CheckPaint(control, 4, pink, teal, sand);

    destroyOnChange = true;
    CHECK(wcw::SetSegmentSelection(control, 0));
    CHECK(!IsWindow(control));
    CHECK(wcw::GetSegmentSelection(control) == -1);
    DestroyWindow(parent);
    wcw::Shutdown();
    return testFailures;
}
