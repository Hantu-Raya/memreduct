// pagefile.c on a make-believe PC: its registry, its clock and its restarts.

#include "test.h"

#include "rapp.h"

static struct
{
	ULONG wipe, encrypt;
	LONG64 shutdown, boot, clock, saved;
	BOOLEAN is_encrypting; // decided when Windows starts
	BOOLEAN is_readable; // the pagefile holds contents that were not encrypted
	ULONG failing; // one registry write in so many fails, 0: none
} pc;

static LSTATUS WINAPI pc_read (HKEY root, LPCWSTR key, LPCWSTR name, DWORD flags, PDWORD type, PVOID data, PDWORD size)
{
	if (*size == sizeof (LONG64))
	{
		*(PLONG64)data = pc.shutdown;
		return pc.shutdown ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND;
	}

	*(PULONG)data = wcsstr (name, L"Encrypt") ? pc.encrypt : pc.wipe;

	return ERROR_SUCCESS;
}

static LSTATUS WINAPI pc_write (HKEY root, LPCWSTR key, LPCWSTR name, DWORD type, LPCVOID data, DWORD size)
{
	if (pc.failing && !(test_random () % pc.failing))
		return ERROR_ACCESS_DENIED;

	*(wcsstr (name, L"Encrypt") ? &pc.encrypt : &pc.wipe) = *(const ULONG *)data;

	return ERROR_SUCCESS;
}

static NTSTATUS NTAPI pc_query (SYSTEM_INFORMATION_CLASS class, PVOID buffer, ULONG length, PULONG returned)
{
	*(PLONG64)buffer = pc.boot;

	return STATUS_SUCCESS;
}

#define RegGetValueW pc_read
#define RegSetKeyValueW pc_write
#define NtQuerySystemInformation pc_query
#define _r_config_getlong64(name, value) (pc.saved)
#define _r_config_setlong64(name, value) (pc.saved = (value))
#define _app_pagefile_isprotected isprotected_under_test
#define _app_pagefile_protect protect_under_test
#define _app_pagefile_endswitch endswitch_under_test
#include "../../src/pagefile.c"

static VOID pc_start ()
{
	pc.clock += test_range (1, 100);
	pc.boot = pc.clock;
	pc.is_encrypting = !!pc.encrypt;

	if (!pc.is_encrypting)
		pc.is_readable = TRUE;
}

static VOID pc_restart ()
{
	pc.clock += test_range (1, 100000);
	pc.shutdown = pc.clock;

	// Windows does not wipe the pages that are in use when it shuts down. Only while it encrypts are
	// those pages encrypted ones.
	if (pc.wipe && pc.is_encrypting)
		pc.is_readable = FALSE;

	pc_start ();
}

static VOID pc_new ()
{
	RtlZeroMemory (&pc, sizeof (pc));

	pc.clock = 1000000;
	pc.wipe = test_random () % 2;
	pc_start ();

	if (test_random () % 4)
		pc_restart ();
}

static VOID wiping_ends_only_when_nothing_is_readable ()
{
	ULONG event, wipe;
	LONG64 moved;

	pc_new ();
	pc.failing = (test_random () % 2) ? 5 : 0;

	for (ULONG i = 0; i < 40; i++)
	{
		event = (ULONG)test_range (0, 9);

		switch (event)
		{
			case 0:
			case 1:
				protect_under_test (TRUE);
				break;

			case 2:
				protect_under_test (FALSE);
				break;

			case 3: // version 3.5.3.4 or a security policy
				pc.wipe = test_random () % 2;
				break;

			case 4:
			case 5:
				pc_restart ();
				break;

			case 6: // crash or power loss
				pc_start ();
				break;

			case 7: // fast startup, where Windows itself is not restarted
				pc.clock += 50;
				pc.shutdown = pc.clock;
				pc.clock += 50;
				break;

			case 8: // the clock is corrected, and Windows moves the start time with it
				moved = (LONG64)test_range (0, 10000) - 5000;
				pc.clock += 5000 + moved;
				pc.boot += moved;
				break;

			case 9: // another program, such as fsutil
				pc.encrypt = test_random () % 2;
				break;
		}

		// the app starts
		wipe = pc.wipe;
		endswitch_under_test ();

		CHECK (!wipe || pc.wipe || (pc.is_encrypting && !pc.is_readable), L"wiping ended after event %u, encrypting %d, readable %d", event, pc.is_encrypting, pc.is_readable);
	}
}

static VOID two_restarts_complete_the_switch ()
{
	pc_new ();

	protect_under_test (TRUE);
	endswitch_under_test ();

	CHECK (pc.wipe && pc.encrypt && isprotected_under_test (), L"after the click: wipe %u, encrypt %u", pc.wipe, pc.encrypt);

	pc_restart ();
	endswitch_under_test ();

	CHECK (pc.wipe && pc.is_encrypting && isprotected_under_test (), L"after one restart: wipe %u, encrypting %d", pc.wipe, pc.is_encrypting);

	pc_restart ();
	endswitch_under_test ();

	CHECK (!pc.wipe && pc.encrypt && !pc.saved && !pc.is_readable && isprotected_under_test (), L"after two restarts: wipe %u, encrypt %u, readable %d", pc.wipe, pc.encrypt, pc.is_readable);
}

// the tick in the menu is off only when nothing is on, and one click switches everything off
static VOID nothing_stays_on_unseen ()
{
	LSTATUS status;

	pc_new ();
	pc.wipe = test_random () % 2;
	pc.encrypt = test_random () % 2;

	if (test_random () % 2)
		protect_under_test (TRUE);

	for (ULONG64 i = test_range (0, 3); i; i--)
	{
		pc_restart ();
		endswitch_under_test ();
	}

	CHECK (!isprotected_under_test () == (!pc.wipe && !pc.encrypt), L"wipe %u, encrypt %u, but shown as %d", pc.wipe, pc.encrypt, isprotected_under_test ());

	pc.failing = (test_random () % 2) ? 2 : 0;
	status = protect_under_test (FALSE);

	CHECK (status != ERROR_SUCCESS || (!pc.wipe && !pc.encrypt && !pc.saved), L"no error, but wipe %u, encrypt %u", pc.wipe, pc.encrypt);
}

static VOID wiping_of_others_stays ()
{
	LSTATUS status;

	pc_new ();
	pc.encrypt = test_random () % 2;
	pc.wipe = TRUE; // by version 3.5.3.4 or a security policy

	for (ULONG i = 0; i < 5; i++)
	{
		pc_restart ();
		endswitch_under_test ();
	}

	CHECK (pc.wipe && isprotected_under_test (), L"the app switched off wiping that it did not switch on%s", L"");

	// a click that fails starts nothing
	pc_new ();
	pc.failing = 2;
	status = protect_under_test (TRUE);

	CHECK (status == ERROR_SUCCESS || (!pc.encrypt && !pc.saved), L"failed, but encrypt %u", pc.encrypt);
	CHECK (status != ERROR_SUCCESS || (pc.encrypt && pc.wipe && pc.saved), L"no error, but encrypt %u, wipe %u", pc.encrypt, pc.wipe);
}

const TEST pagefile_tests[] = {
	{L"N24", L"the last wipe ends only when nothing readable is left in the pagefile", wiping_ends_only_when_nothing_is_readable, 100000},
	{L"N24", L"two restarts complete the switch to an encrypted pagefile", two_restarts_complete_the_switch, 1000},
	{L"N24", L"the pagefile option shows whatever is on, and switches it off", nothing_stays_on_unseen, 1000},
	{L"N24", L"wiping that the app did not switch on is left alone", wiping_of_others_stays, 1000},
	{0},
};
