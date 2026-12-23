#ifndef SAS_SCROLL_H
#define SAS_SCROLL_H
#include <windows.h>
#include <limits.h>

#ifndef SPI_GETWHEELSCROLLCHARS
#define SPI_GETWHEELSCROLLCHARS 0x006C
#endif
#ifndef WHEEL_DELTA
#define WHEEL_DELTA 120
#endif

static int sas_shift_wheel(HWND window, WPARAM wheel, int *remainder, UINT units_per_character) {
    if ((LOWORD(wheel) & (MK_SHIFT | MK_CONTROL)) != MK_SHIFT) {
        *remainder = 0;
        return 0;
    }

    /* Some wheels send several smaller deltas for each notch. */
    *remainder += (short)HIWORD(wheel);
    int notches = *remainder / WHEEL_DELTA;
    *remainder %= WHEEL_DELTA;
    if (!notches) return 1;

    UINT chars = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLCHARS, 0, &chars, 0);
    int page = chars == UINT_MAX;
    UINT command = notches > 0 ? (page ? SB_PAGELEFT : SB_LINELEFT) : (page ? SB_PAGERIGHT : SB_LINERIGHT);
    ULONGLONG steps = (ULONGLONG)(notches > 0 ? notches : -notches) *
        (page ? 1 : (ULONGLONG)chars * units_per_character);
    for (; steps; --steps) {
        int position = GetScrollPos(window, SB_HORZ);
        SendMessageW(window, WM_HSCROLL, command, 0);
        if (GetScrollPos(window, SB_HORZ) == position) break;
    }
    return 1;
}
#endif
