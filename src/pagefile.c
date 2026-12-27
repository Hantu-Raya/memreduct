// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "pagefile.h"
#include "rapp.h"

#define PAGEFILE_WIPE_KEY L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management"
#define PAGEFILE_WIPE L"ClearPageFileAtShutdown"

#define PAGEFILE_ENCRYPT_KEY L"SYSTEM\\CurrentControlSet\\Control\\FileSystem"
#define PAGEFILE_ENCRYPT L"NtfsEncryptPagingFile"

#define PAGEFILE_SHUTDOWN_KEY L"SYSTEM\\CurrentControlSet\\Control\\Windows"
#define PAGEFILE_SHUTDOWN L"ShutdownTime"

// The last clean shutdown before encryption was switched on; 0 when no switch is going on.
#define PAGEFILE_SWITCH L"PagefileEncryptedAfter"

static BOOLEAN _app_pagefile_get (
	_In_ LPCWSTR key,
	_In_ LPCWSTR name
)
{
	ULONG value = 0;
	ULONG size = sizeof (value);

	return (RegGetValueW (HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_DWORD, NULL, &value, &size) == ERROR_SUCCESS && value);
}

static LSTATUS _app_pagefile_set (
	_In_ LPCWSTR key,
	_In_ LPCWSTR name,
	_In_ BOOLEAN is_enabled
)
{
	ULONG value = is_enabled;

	return RegSetKeyValueW (HKEY_LOCAL_MACHINE, key, name, REG_DWORD, &value, sizeof (value));
}

static LONG64 _app_pagefile_getshutdown ()
{
	LONG64 time = 0;
	ULONG size = sizeof (time);

	if (RegGetValueW (HKEY_LOCAL_MACHINE, PAGEFILE_SHUTDOWN_KEY, PAGEFILE_SHUTDOWN, RRF_RT_REG_BINARY, NULL, &time, &size) != ERROR_SUCCESS || time <= 0)
		return 1; // not known, but not "no switch" either

	return time;
}

// With fast startup this is not the last time the PC was switched on, but the last real restart.
static LONG64 _app_pagefile_getboot ()
{
	LONG64 times[6] = {0}; // SYSTEM_TIMEOFDAY_INFORMATION, which starts with BootTime

	if (!NT_SUCCESS (NtQuerySystemInformation (SystemTimeOfDayInformation, times, sizeof (times), NULL)))
		return 0;

	return times[0];
}

static BOOLEAN _app_pagefile_isswitching ()
{
	return (_r_config_getlong64 (PAGEFILE_SWITCH, 0) != 0);
}

BOOLEAN _app_pagefile_iswiped ()
{
	return (_app_pagefile_get (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE) && !_app_pagefile_isswitching ());
}

BOOLEAN _app_pagefile_isencrypted ()
{
	return _app_pagefile_get (PAGEFILE_ENCRYPT_KEY, PAGEFILE_ENCRYPT);
}

LSTATUS _app_pagefile_setwiped (
	_In_ BOOLEAN is_enabled
)
{
	LSTATUS status;

	status = _app_pagefile_set (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE, is_enabled);

	// the user's own choice from now on
	if (status == ERROR_SUCCESS)
		_r_config_setlong64 (PAGEFILE_SWITCH, 0);

	return status;
}

LSTATUS _app_pagefile_setencrypted (
	_In_ BOOLEAN is_enabled
)
{
	BOOLEAN was_wiped = _app_pagefile_get (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE);
	LSTATUS status;

	if (!is_enabled)
	{
		status = _app_pagefile_set (PAGEFILE_ENCRYPT_KEY, PAGEFILE_ENCRYPT, FALSE);

		if (status == ERROR_SUCCESS && _app_pagefile_isswitching ())
			status = _app_pagefile_setwiped (FALSE);

		return status;
	}

	status = _app_pagefile_set (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE, TRUE);

	if (status != ERROR_SUCCESS)
		return status;

	status = _app_pagefile_set (PAGEFILE_ENCRYPT_KEY, PAGEFILE_ENCRYPT, TRUE);

	if (status == ERROR_SUCCESS)
		_r_config_setlong64 (PAGEFILE_SWITCH, _app_pagefile_getshutdown ());
	else
		_app_pagefile_set (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE, was_wiped);

	return status;
}

VOID _app_pagefile_endswitch ()
{
	LONG64 before = _r_config_getlong64 (PAGEFILE_SWITCH, 0);
	LONG64 shutdown;

	if (!before)
		return;

	// Encrypting was switched off by someone else: keep wiping, and show it as the user's choice.
	if (!_app_pagefile_isencrypted ())
	{
		_r_config_setlong64 (PAGEFILE_SWITCH, 0);
		return;
	}

	// Two things must have happened: a clean shutdown, which wiped the pagefile, and after it a real
	// restart, which made the key. A crash is no shutdown, and fast startup is no restart.
	shutdown = _app_pagefile_getshutdown ();

	if (shutdown == before)
		return;

	if (_app_pagefile_getboot () >= shutdown)
		_app_pagefile_setwiped (FALSE);
	else
		_r_config_setlong64 (PAGEFILE_SWITCH, shutdown); // fast startup: wait for the next one
}
