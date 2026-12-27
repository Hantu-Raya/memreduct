// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// Protecting the pagefile: nobody can read it when the PC is off. Windows does the work; these are its
// settings, so they apply to every pagefile and need administrator rights to change.
//
// The app protects it by encryption: Windows makes a random key at each start and keeps it in memory
// only. That starts at the next restart and does not cover what is in the pagefile already, so Windows
// also has to wipe it at the next two shutdowns. One is not enough, because Windows does not wipe the
// pages in use at that moment (about 300 MB when it was measured).
//
// Wiping at every shutdown is the older way. It is slow, 64 KB at a time, and no setting makes it
// faster. The app does not offer it any more, but leaves it on where it is on.

// By either way.
BOOLEAN _app_pagefile_isprotected ();

// FALSE switches off both ways.
LSTATUS _app_pagefile_protect (
	_In_ BOOLEAN is_enabled
);

// To be called when the app starts: ends the wiping that _app_pagefile_protect began, once it has been
// done.
VOID _app_pagefile_endswitch ();
