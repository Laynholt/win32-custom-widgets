#pragma once

#include <wcw/Theme.h>

#include <optional>

namespace wcw {

struct StyleOverride {
    std::optional<Color> background, foreground, mutedForeground, border, hover, pressed, selected,
        disabledSurface, disabledText, focus, accent, danger;
    std::optional<FontSpec> font;
    std::optional<float> borderWidthDip, focusWidthDip, paddingXDip, paddingYDip, spacingDip,
        controlHeightDip, cornerRadiusDip, trackThicknessDip, thumbSizeDip, indicatorSizeDip;
    // Color behind rounded corners; set it to the parent's fill when the control sits on a
    // card or panel. Defaults to the theme window color.
    std::optional<Color> surface;
};

struct ResolvedStyle {
    Color background, text, mutedText, border, hover, pressed, selected, disabledSurface,
        disabledText, focus, accent, danger;
    FontSpec font;
    float borderWidthDip, focusWidthDip, paddingXDip, paddingYDip, spacingDip, controlHeightDip,
        cornerRadiusDip, trackThicknessDip, thumbSizeDip, indicatorSizeDip;
    Color surface;
};

ResolvedStyle ResolveStyle(const Theme& theme, const StyleOverride& local = {});

} // namespace wcw
