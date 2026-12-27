// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

// Start here. The program has three roles: updating an installed copy, cleaning once from the
// command line, or running in the tray. docs/ARCHITECTURE.md describes the modules.

#include "routine.h"

#include "clean.h"
#include "rapp.h"
#include "areas.h"
#include "resource.h"
#include "update.h"
#include "window.h"

static VOID _app_enableprivileges ()
{
	ULONG privileges[] = {
		SE_PROF_SINGLE_PROCESS_PRIVILEGE, // memory lists
		SE_INCREASE_QUOTA_PRIVILEGE, // file cache and working sets
	};

	if (_r_sys_iselevated ())
		_r_sys_setprocessprivilege (NtCurrentProcess (), privileges, RTL_NUMBER_OF (privileges), TRUE);
}

static BOOLEAN is_commandline_done = FALSE;

static BOOLEAN NTAPI _app_parseargs (
	_In_ R_CMDLINE_INFO_CLASS type
)
{
	PR_STRING value = NULL;
	ULONG mask = REDUCT_MASK_DEFAULT;

	switch (type)
	{
		case CmdlineClean:
		{
			_r_sys_getopt (_r_sys_getcommandline (), L"clean", &value);

			if (value)
			{
				if (_r_str_isequal2 (&value->sr, L"full", TRUE))
					mask = REDUCT_MASK_ALL;

				_r_obj_dereference (value);
			}

			_app_enableprivileges ();
			_app_clean_start (NULL, CleanCommandLine, mask);

			is_commandline_done = TRUE;

			return TRUE;
		}

		case CmdlineHelp:
		{
			_r_show_message (
				NULL,
				MB_OK | MB_ICONINFORMATION,
				NULL,
				L"Available options for memreduct.exe:\r\n\r\n"
				L"-clean - clear default memory regions\r\n"
				L"-clean:full - clear all memory regions"
			);

			is_commandline_done = TRUE;

			return TRUE;
		}
	}

	return FALSE;
}

INT APIENTRY wWinMain (
	_In_ HINSTANCE hinst,
	_In_opt_ HINSTANCE prev_hinst,
	_In_ LPWSTR cmdline,
	_In_ INT show_cmd
)
{
	HWND hwnd;

	if (_app_update_run ())
		return ERROR_SUCCESS;

	// FALSE also when there is nothing left to do; scripts look at the exit code
	if (!_r_app_initialize (&_app_parseargs))
		return is_commandline_done ? ERROR_SUCCESS : ERROR_APP_INIT_FAILURE;

	_app_enableprivileges ();

	hwnd = _r_app_createwindow (hinst, MAKEINTRESOURCEW (IDD_MAIN), MAKEINTRESOURCEW (IDI_MAIN), &_app_window_proc);

	if (!hwnd)
		return ERROR_APP_INIT_FAILURE;

	return _r_wnd_message_callback (hwnd, MAKEINTRESOURCEW (IDA_MAIN));
}
