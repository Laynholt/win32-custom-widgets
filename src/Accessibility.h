#pragma once

#include <wcw/Controls.h>

#include <windows.h>

#include <optional>
#include <vector>

namespace wcw::internal {

enum class AccessibleKind {
    Button,
    Checkbox,
    Toggle,
    TextBox,
    NumericBox,
    Slider,
    ProgressBar,
    ComboBox,
    ScrollView,
    Label,
    Image,
    Separator,
    Panel,
    Tooltip,
    Menu,
    MenuBar,
    SegmentedControl,
};

struct AccessibleMenuItem {
    std::wstring text;
    RECT screenBounds{}; // Client coordinates for SegmentedControl, which moves with its parent.
    int row{};
    bool enabled{};
    bool checked{};
    bool hasPopup{};
    bool offscreen{};
    bool expanded{};
};

inline constexpr UINT MenuActivateAccessibleMessage = WM_APP + 0x58B;

void RegisterAccessibility(HWND window, AccessibleKind kind, const ControlOptions& options,
                           bool readOnly = false, bool password = false,
                           std::optional<std::wstring> fallbackName = std::nullopt);
void RegisterMenuAccessibility(HWND window, std::vector<AccessibleMenuItem> items);
void RegisterMenuBarAccessibility(HWND window, std::vector<AccessibleMenuItem> items);
void UpdateMenuAccessibility(HWND window, std::vector<AccessibleMenuItem> items,
                             int focusedChild);
void UpdateMenuBarAccessibility(HWND window, std::vector<AccessibleMenuItem> items,
                                int focusedChild);
// The control's own name comes from options; items become radio-button children.
void RegisterSegmentedAccessibility(HWND window, const ControlOptions& options,
                                    std::vector<AccessibleMenuItem> items);
void UpdateSegmentedAccessibility(HWND window, std::vector<AccessibleMenuItem> items,
                                  int focusedChild);
bool HandleAccessibilityMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                LRESULT& result);
void DestroyAccessibility(HWND window);
void ShutdownAccessibility();
void NotifyAccessibility(HWND window, DWORD event, LONG child = CHILDID_SELF);
void NotifyAccessibilityFocus(HWND window, bool fromChild = false);

} // namespace wcw::internal
