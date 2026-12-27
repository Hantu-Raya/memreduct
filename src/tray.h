// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// The tray icon: the number, its colour, the tooltip, balloons and the menu.

#include "memory.h"

#define TRAY_MENU_VALUES 13 // 8 round values and 5 around the current one

// Add the icon, or replace it after the taskbar restarted, the DPI changed or its look was changed.
VOID _app_tray_create (
	_In_ HWND hwnd
);

VOID _app_tray_destroy ();

// Call once per tick. Sends something to the taskbar only when it has to.
VOID _app_tray_update (
	_In_ const APP_MEMORY *memory
);

// Draw the icon and tooltip again at the next update (colours, font or language changed).
VOID _app_tray_invalidate ();

// The taskbar reports that the pointer is on the icon.
VOID _app_tray_hover ();

// Show a balloon. FALSE when there is no icon to show it from.
BOOLEAN _app_tray_notify (
	_In_ LPCWSTR text
);

VOID _app_tray_showmenu (
	_In_ HWND hwnd
);

// The font chosen for the icon.
VOID _app_tray_getfont (
	_Out_ PLOGFONT logfont,
	_In_ LONG dpi_value
);

// The values offered in "Clean when above" and "Clean every": 10, 20 ... 80 and the five around the
// current value, in order and without repeats. Returns how many.
ULONG _app_tray_getmenuvalues (
	_Out_writes_ (TRAY_MENU_VALUES) PULONG values,
	_In_ ULONG current,
	_In_ ULONG max_value
);
