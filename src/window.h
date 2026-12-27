// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// The main window: the list of memory values, the menu, the one-second timer, and all commands.

INT_PTR CALLBACK _app_window_proc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

// Draw everything again with the current settings. Never starts a clean.
VOID _app_window_refresh ();

// Register the "clean memory" hotkey again after its settings changed.
VOID _app_window_sethotkey (
	_In_ HWND hwnd
);

// Choose whether a area is cleaned. Asks first for a area that can freeze the PC; returns
// FALSE when the user says no.
BOOLEAN _app_window_setarea (
	_In_ HWND hwnd,
	_In_ ULONG bit,
	_In_ BOOLEAN is_enabled
);
