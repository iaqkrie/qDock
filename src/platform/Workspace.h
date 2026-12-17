#pragma once

// The floating 28 DIP capsule sits at y=6. Keep the reservation constant
// so Explorer doesn't reflow the desktop grid during a transition.
constexpr int barHeight=40;
constexpr UINT trayClipMessage=WM_APP+2;

inline int barPixels() {
    return MulDiv(barHeight,GetDpiForSystem(),96);
}
