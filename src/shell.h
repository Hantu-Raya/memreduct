// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// Start a program as the signed-in user instead of as this elevated process, so that it uses that
// user's settings. It asks the desktop to do it; if that fails the program is started directly.
BOOLEAN _app_shell_launch (
	_In_ LPCWSTR path,
	_In_ LPCWSTR directory
);
