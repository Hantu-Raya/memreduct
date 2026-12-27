// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// Cleaning: start a clean from anywhere, and the result is reported when it is done.

#include "policy.h"

// posted to the main window when the worker thread has finished; pass lparam to _app_clean_finish
#define RM_CLEANDONE (WM_APP + 0x100)

// Start cleaning. Asks first when the source is CleanManual and the user wants to be asked. Does
// nothing while another clean runs. Restarts the app elevated if it is not.
// With a window the work is done on a worker thread, because it can take a minute; without one
// (command line) it is finished on return.
VOID _app_clean_start (
	_In_opt_ HWND hwnd,
	_In_ APP_CLEAN_SOURCE source,
	_In_ ULONG mask // 0: the areas chosen in the settings
);

VOID _app_clean_finish (
	_In_ LPARAM lparam
);

BOOLEAN _app_clean_isbusy ();

// Unix time of the last clean, 0 if never.
LONG64 _app_clean_getlasttime ();
