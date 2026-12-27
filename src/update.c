// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "update.h"
#include "rapp.h"
#include "resource.h"
#include "shell.h"

// longest addition to a path in this file, with room for the exe name
#define UPDATE_NAME_LENGTH 32

typedef struct _APP_UPDATE_TARGET
{
	LPCWSTR directory;
	WCHAR path[MAX_PATH];
	HANDLE hprocess; // the running copy, or NULL
	HWND hwnd;
} APP_UPDATE_TARGET, *PAPP_UPDATE_TARGET;

// Finds " /X" with a space before it. Returns what follows it.
static LPCWSTR _app_update_findswitch (
	_In_ LPCWSTR cmdline,
	_In_ LPCWSTR name
)
{
	LPCWSTR found = wcsstr (cmdline, name);

	return found ? found + _r_str_getlength (name) : NULL;
}

APP_UPDATE_PARSE _app_update_parse (
	_Out_ PAPP_UPDATE_REQUEST request,
	_In_ LPCWSTR cmdline
)
{
	LPCWSTR directory = NULL;
	LPCWSTR next, ptr;
	ULONG_PTR length = 0;

	RtlZeroMemory (request, sizeof (APP_UPDATE_REQUEST));

	// the folder is the last argument and has no quotes, even when it contains spaces
	for (next = _app_update_findswitch (cmdline, L" /D="); next; next = _app_update_findswitch (next, L" /D="))
		directory = next;

	ptr = _app_update_findswitch (cmdline, L" /u");

	if (!directory || !ptr || (*ptr != L' ' && *ptr != UNICODE_NULL))
		return UpdateNotAsked;

	// not last: the switches after it would become part of the folder name
	if (ptr > directory)
		return UpdateInvalid;

	ptr = _app_update_findswitch (cmdline, L" /H=");

	if (ptr && ptr < directory)
	{
		while (length < UPDATE_HASH_LENGTH && iswxdigit (ptr[length]))
		{
			request->hash[length] = ptr[length];
			length++;
		}

		// a damaged hash must not turn into "no hash, no check"
		if (length != UPDATE_HASH_LENGTH || ptr[length] != L' ')
			return UpdateInvalid;
	}

	length = _r_str_getlength (directory);

	while (length && (directory[length - 1] == L' ' || directory[length - 1] == L'\\' || directory[length - 1] == L'"'))
		length--;

	// absolute, and short enough to add a file name
	if (length < 2 || length + UPDATE_NAME_LENGTH > RTL_NUMBER_OF (request->directory))
		return UpdateInvalid;

	if (directory[1] != L':' && !(directory[0] == L'\\' && directory[1] == L'\\'))
		return UpdateInvalid;

	RtlCopyMemory (request->directory, directory, length * sizeof (WCHAR));

	return UpdateRequested;
}

static BOOLEAN _app_update_isexists (
	_In_ LPCWSTR path
)
{
	return (GetFileAttributesW (path) != INVALID_FILE_ATTRIBUTES);
}

static VOID _app_update_delete (
	_In_ LPCWSTR path
)
{
	// Never schedule this for the next restart: by then another update may have put the only
	// complete copy under this name. The next normal start deletes what is left.
	SetFileAttributesW (path, FILE_ATTRIBUTE_NORMAL);
	DeleteFileW (path);
}

APP_UPDATE_RESULT _app_update_replace (
	_In_ LPCWSTR source,
	_In_ LPCWSTR target
)
{
	WCHAR old_path[MAX_PATH + 8], new_path[MAX_PATH + 8];

	_r_str_printf (old_path, RTL_NUMBER_OF (old_path), L"%s.old", target);
	_r_str_printf (new_path, RTL_NUMBER_OF (new_path), L"%s.new", target);

	// an update that was interrupted may have left the only complete copy here
	if (!_app_update_isexists (target) && _app_update_isexists (old_path) && !MoveFileExW (old_path, target, MOVEFILE_WRITE_THROUGH))
		return UpdateSavedAsOld;

	// copy under another name, so a half-written file is never the installed one
	if (!CopyFileW (source, new_path, FALSE))
	{
		_app_update_delete (new_path);

		return UpdateUnchanged;
	}

	if (_app_update_isexists (target))
	{
		SetFileAttributesW (old_path, FILE_ATTRIBUTE_NORMAL);

		if (!MoveFileExW (target, old_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			_app_update_delete (new_path);

			return UpdateUnchanged;
		}
	}

	if (!MoveFileExW (new_path, target, MOVEFILE_WRITE_THROUGH))
	{
		_app_update_delete (new_path);

		if (_app_update_isexists (old_path) && !MoveFileExW (old_path, target, MOVEFILE_WRITE_THROUGH))
			return UpdateSavedAsOld;

		return UpdateUnchanged;
	}

	_app_update_delete (old_path);

	return UpdateInstalled;
}

static BOOL CALLBACK _app_update_findwindow (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	PAPP_UPDATE_TARGET target = (PAPP_UPDATE_TARGET)lparam;
	WCHAR path[MAX_PATH];
	ULONG length = RTL_NUMBER_OF (path);
	ULONG pid = 0;
	HANDLE hprocess;
	LPWSTR name;

	// routine tags the main window of every Mem Reduct build with the app name
	if (!GetPropW (hwnd, APP_NAME) && !GetPropW (hwnd, APP_STORAGE_NAME))
		return TRUE;

	GetWindowThreadProcessId (hwnd, &pid);

	hprocess = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);

	if (!hprocess)
		return TRUE;

	// only the copy that runs from the install folder is replaced, whatever its file name is
	if (QueryFullProcessImageNameW (hprocess, 0, path, &length) && (name = wcsrchr (path, L'\\')) != NULL)
	{
		_r_str_copy (target->path, RTL_NUMBER_OF (target->path), path);

		*name = UNICODE_NULL;

		if (_wcsicmp (path, target->directory) == 0)
		{
			target->hprocess = hprocess;
			target->hwnd = hwnd;

			return FALSE;
		}

		target->path[0] = UNICODE_NULL;
	}

	CloseHandle (hprocess);

	return TRUE;
}

// The file is in a folder the user can write to. Opened without write or delete sharing, it cannot
// be swapped between this check and the copy. Returns NULL when the hash is wrong.
static HANDLE _app_update_openverified (
	_In_ LPCWSTR path,
	_In_ LPCWSTR hash
)
{
	PR_STRING file_hash;
	HANDLE hfile;
	BOOLEAN is_verified = FALSE;

	hfile = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
		return NULL;

	if (NT_SUCCESS (_r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, NULL, hfile, &file_hash)))
	{
		is_verified = (_wcsicmp (file_hash->buffer, hash) == 0);

		_r_obj_dereference (file_hash);
	}

	if (is_verified)
		return hfile;

	CloseHandle (hfile);

	return NULL;
}

static VOID _app_update_closerunning (
	_In_ PAPP_UPDATE_TARGET target
)
{
	// it may be showing the update dialog, so use its own Exit command
	PostMessageW (target->hwnd, WM_COMMAND, MAKEWPARAM (IDM_TRAY_EXIT, 0), 0);

	if (WaitForSingleObject (target->hprocess, 15000) != WAIT_OBJECT_0)
	{
		TerminateProcess (target->hprocess, ERROR_SUCCESS);
		WaitForSingleObject (target->hprocess, 5000);
	}

	CloseHandle (target->hprocess);
}

static VOID _app_update_showerror (
	_In_ LPCWSTR text
)
{
	MessageBoxW (NULL, text, APP_NAME, MB_OK | MB_ICONERROR);
}

BOOLEAN _app_update_run ()
{
	APP_UPDATE_REQUEST request;
	APP_UPDATE_TARGET target = {0};
	WCHAR self_path[MAX_PATH] = {0};
	WCHAR message[MAX_PATH + 160];
	HANDLE hself = NULL;
	ULONG attributes, length;

	length = GetModuleFileNameW (NULL, self_path, RTL_NUMBER_OF (self_path));

	if (length >= RTL_NUMBER_OF (self_path))
		length = 0;

	switch (_app_update_parse (&request, GetCommandLineW ()))
	{
		case UpdateNotAsked:
		{
			// left by the update that installed this copy, which was still running then
			if (length && length + UPDATE_NAME_LENGTH < RTL_NUMBER_OF (message))
			{
				_r_str_printf (message, RTL_NUMBER_OF (message), L"%s.old", self_path);
				_app_update_delete (message);

				_r_str_printf (message, RTL_NUMBER_OF (message), L"%s.new", self_path);
				_app_update_delete (message);
			}

			return FALSE;
		}

		case UpdateInvalid:
		{
			_app_update_showerror (L"The update was not installed, because its command line is not valid.");

			return TRUE;
		}
	}

	attributes = GetFileAttributesW (request.directory);

	if (!length || attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
	{
		_app_update_showerror (L"The update was not installed, because the install folder was not found.");

		return TRUE;
	}

	if (request.hash[0])
	{
		hself = _app_update_openverified (self_path, request.hash);

		if (!hself)
		{
			_app_update_showerror (L"The update file changed after it was checked, so it was not installed. The installed version was left unchanged.");

			return TRUE;
		}
	}

	target.directory = request.directory;

	EnumWindows (&_app_update_findwindow, (LPARAM)&target);

	if (!target.path[0])
		_r_str_printf (target.path, RTL_NUMBER_OF (target.path), L"%s\\%s.exe", request.directory, APP_NAME_SHORT);

	// started from the install folder by hand
	if (_wcsicmp (self_path, target.path) == 0)
		return TRUE;

	if (target.hprocess)
		_app_update_closerunning (&target);

	switch (_app_update_replace (self_path, target.path))
	{
		case UpdateUnchanged:
		{
			_app_update_showerror (L"Could not install the update. The installed version was left unchanged.");

			break;
		}

		case UpdateSavedAsOld:
		{
			_r_str_printf (message, RTL_NUMBER_OF (message), L"Could not install the update, and the previous version could not be put back. It is saved as:\r\n%s.old", target.path);
			_app_update_showerror (message);

			return TRUE;
		}
	}

	if (hself)
		CloseHandle (hself);

	// the downloaded copy, which is this running program
	MoveFileExW (self_path, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);

	if (_app_update_isexists (target.path) && !_app_shell_launch (target.path, request.directory))
		_app_update_showerror (L"The program could not be started.");

	return TRUE;
}
