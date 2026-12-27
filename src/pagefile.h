// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// What happens to the contents of the pagefile when the PC is off. Windows does the work; these are
// its settings, so they apply to every pagefile and need administrator rights to change.
//
// Wiping: Windows writes zeros over the unused part of every pagefile at each shutdown, 64 KB at a
// time. Pages in use at that moment (about 300 MB when it was measured) stay readable. How long that takes depends on the drive and the size; no setting makes it faster.
//
// Encrypting: Windows makes a random key at each start and keeps it in memory only. Without the key
// the contents cannot be read, so there is nothing to wipe. Takes effect at the next restart.

BOOLEAN _app_pagefile_iswiped ();

BOOLEAN _app_pagefile_isencrypted ();

LSTATUS _app_pagefile_setwiped (
	_In_ BOOLEAN is_enabled
);

// Encryption does not cover what is in the pagefile already. Switching it on therefore wipes the
// pagefile at the next two shutdowns; one is not enough, because it leaves the pages in use.
LSTATUS _app_pagefile_setencrypted (
	_In_ BOOLEAN is_enabled
);

// To be called when the app starts: ends the wiping that _app_pagefile_setencrypted began, once it
// has been done.
VOID _app_pagefile_endswitch ();
