#pragma once

#include <wcw/Controls.h>

#include <windows.h>

#include <new>
#include <vector>

namespace wcw::internal {

// Private messages of the library's window classes. One enum keeps every value unique:
// append new messages at the end, never assign explicit values.
enum PrivateMessage : UINT {
    ThemeChangedMessage = WM_APP + 0x570,
    TextBoxSetTextMessage,
    TextBoxGetTextMessage,
    TextBoxSetErrorMessage,
    NumericSetValueMessage,
    NumericGetValueMessage,
    NumericStepMessage,
    BooleanSetMessage,
    BooleanGetMessage,
    SliderSetValueMessage,
    SliderGetValueMessage,
    ProgressSetValueMessage,
    ProgressGetValueMessage,
    ProgressSetIndeterminateMessage,
    ComboSetItemsMessage,
    ComboSetSelectionMessage,
    ComboGetSelectionMessage,
    ScrollSetExtentMessage,
    ScrollSetOffsetMessage,
    ScrollGetOffsetMessage,
    ScrollGetContentMessage,
    ComboGetAccessibleValueMessage,
    ButtonGetPressedMessage,
    ComboGetOpenMessage,
    ProgressGetIndeterminateMessage,
    ButtonSetMenuItemsMessage,
    ButtonGetMenuStateMessage,
    MenuBarSetItemsMessage,
    MenuBarHitTestMessage,
    MenuBarNextItemMessage,
    SetAccessibleNameMessage,
    SegmentSetSelectionMessage,
    SegmentGetSelectionMessage,
    SegmentSetEnabledMessage,
    MenuActivateAccessibleMessage,
};

struct MenuColors {
    ResolvedStyle style;
    Color selectedText;
};

MenuColors ResolveMenuColors(const StyleOverride& appearance);

HINSTANCE Instance();
bool RegisterControlClass(const wchar_t* name, WNDPROC procedure,
                          UINT style = CS_HREDRAW | CS_VREDRAW);

void RegisterWindow(HWND window);
void UnregisterWindow(HWND window);
bool IsLibraryWindow(HWND window, const wchar_t* className = nullptr);
StyleOverride WindowStyleOverride(HWND window);
bool WindowRegionContainsScreenPoint(HWND window, POINT screen);
void ApplyPopupCornerRegion(HWND window, int width, int height, int radius);

inline StyleOverride OverlayStyle(StyleOverride result, const StyleOverride& local) {
#define WCW_OVERLAY(member) if (local.member) result.member = local.member
    WCW_OVERLAY(background); WCW_OVERLAY(foreground); WCW_OVERLAY(mutedForeground);
    WCW_OVERLAY(border); WCW_OVERLAY(hover); WCW_OVERLAY(pressed); WCW_OVERLAY(selected);
    WCW_OVERLAY(disabledSurface); WCW_OVERLAY(disabledText); WCW_OVERLAY(focus);
    WCW_OVERLAY(accent); WCW_OVERLAY(danger); WCW_OVERLAY(font); WCW_OVERLAY(borderWidthDip);
    WCW_OVERLAY(focusWidthDip); WCW_OVERLAY(paddingXDip); WCW_OVERLAY(paddingYDip);
    WCW_OVERLAY(spacingDip); WCW_OVERLAY(controlHeightDip); WCW_OVERLAY(cornerRadiusDip);
    WCW_OVERLAY(trackThicknessDip); WCW_OVERLAY(thumbSizeDip); WCW_OVERLAY(indicatorSizeDip);
    WCW_OVERLAY(surface);
#undef WCW_OVERLAY
    return result;
}

// True on the thread that called Initialize, or before Initialize. Runtime state is unsynchronized,
// so every path that touches it must check this first; failures set ERROR_INVALID_THREAD_ID.
bool OnUiThread();

template <LRESULT (*Procedure)(HWND, UINT, WPARAM, LPARAM)>
LRESULT CALLBACK SafeWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    // One choke point for every library class: a window on another thread fails WM_NCCREATE
    // and never reaches control code, including its WM_NCDESTROY cleanup.
    if (!OnUiThread())
        return message == WM_NCCREATE ? FALSE : DefWindowProcW(window, message, wParam, lParam);
    try {
        return Procedure(window, message, wParam, lParam);
    } catch (const std::bad_alloc&) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    } catch (...) {
        SetLastError(ERROR_GEN_FAILURE);
    }
    return message == WM_NCCREATE ? FALSE : DefWindowProcW(window, message, wParam, lParam);
}

// Handles messages shared by every fully buffer-painted library control.
bool HandleControlMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                          LRESULT& result);
bool RegisterButtonClasses();
bool RegisterDisplayClasses();
bool RegisterTextBoxClass();
bool RegisterBooleanControlClasses();
bool RegisterSliderClass();
bool RegisterProgressBarClass();
bool RegisterComboBoxClasses();
bool RegisterScrollViewClasses();
bool RegisterTooltipClass();
bool RegisterMenuClass();
bool RegisterMenuBarClass();
bool RegisterSegmentedControlClass();
struct PopupMenuResult {
    bool shown{};
    int nextTopIndex{-1};
};
bool ShowPopupMenu(HWND commandTarget, HWND source, RECT anchor,
                   std::vector<MenuItem> items, const StyleOverride& appearance);
PopupMenuResult ShowMenuBarPopup(HWND commandTarget, HWND source, RECT anchor,
                                 std::vector<MenuItem> items,
                                 const StyleOverride& appearance, HWND menuBar, int topIndex);
void CancelPopupMenu(HWND source);
bool IsPopupMenuWindow(HWND source, HWND window);

HWND CreateNumericBoxWindow(const NumericBoxOptions& options);
bool IsTextBoxWindow(HWND window, bool numericOnly = false);

} // namespace wcw::internal
