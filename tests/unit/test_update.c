// update.c on real files in a temporary folder. Failures are injected into the file calls.

#include "test.h"

static ULONG fail_at; // the number of the file call that fails, 0: none
static ULONG stop_at; // the number of the file call before which the PC loses power, 0: never
static ULONG call_number;
static BOOLEAN is_delete_scheduled;

static BOOLEAN allowed ()
{
	call_number += 1;

	if (stop_at && call_number >= stop_at)
		return FALSE;

	return (call_number != fail_at);
}

static BOOL WINAPI try_move (LPCWSTR from, LPCWSTR to, DWORD flags)
{
	if (!to)
		is_delete_scheduled = TRUE; // must never happen to a name the next update may need

	return to && allowed () && MoveFileExW (from, to, flags);
}

// a copy that fails leaves half a file behind, as a full disk does
static BOOL WINAPI try_copy (LPCWSTR from, LPCWSTR to, BOOL is_new)
{
	HANDLE hfile;
	DWORD written;

	if (allowed ())
		return CopyFileW (from, to, is_new);

	hfile = CreateFileW (to, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	WriteFile (hfile, "ha", 2, &written, NULL);
	CloseHandle (hfile);

	return FALSE;
}

static BOOL WINAPI try_delete (LPCWSTR path)
{
	return allowed () && DeleteFileW (path);
}

#define MoveFileExW try_move
#define CopyFileW try_copy
#define DeleteFileW try_delete
#define _app_update_parse update_parse_under_test
#define _app_update_replace update_replace_under_test
#define _app_update_run update_run_under_test
#include "../../src/update.c"
#undef MoveFileExW
#undef CopyFileW
#undef DeleteFileW

static WCHAR folder[MAX_PATH];

static VOID path_to (
	LPWSTR buffer,
	LPCWSTR name
)
{
	if (!folder[0])
	{
		GetTempPathW (RTL_NUMBER_OF (folder), folder);
		_r_str_appendformat (folder, RTL_NUMBER_OF (folder), L"memreduct-tests-%u", GetCurrentProcessId ());
		CreateDirectoryW (folder, NULL);
	}

	_r_str_printf (buffer, MAX_PATH, L"%s\\%s", folder, name);
}

static VOID write_file (
	LPCWSTR path,
	LPCSTR text
)
{
	DWORD written;
	HANDLE hfile = CreateFileW (path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);

	WriteFile (hfile, text, (ULONG)strlen (text), &written, NULL);
	CloseHandle (hfile);
}

static BOOLEAN is_content (
	LPCWSTR path,
	LPCSTR text
)
{
	CHAR buffer[32] = {0};
	DWORD read = 0;
	HANDLE hfile = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
		return FALSE;

	ReadFile (hfile, buffer, sizeof (buffer) - 1, &read, NULL);
	CloseHandle (hfile);

	return strcmp (buffer, text) == 0;
}

static VOID any_failure_keeps_a_copy ()
{
	WCHAR source[MAX_PATH], target[MAX_PATH], old_path[MAX_PATH], new_path[MAX_PATH];
	APP_UPDATE_RESULT result;
	ULONG start = (ULONG)test_range (0, 3);
	BOOLEAN is_whole;

	path_to (source, L"download.exe");
	path_to (target, L"app.exe");
	path_to (old_path, L"app.exe.old");
	path_to (new_path, L"app.exe.new");

	DeleteFileW (target);
	DeleteFileW (old_path);
	DeleteFileW (new_path);

	write_file (source, "version 2");

	if (start != 1)
		write_file (target, "version 1");

	if (start) // left by an earlier update; with 1 it is the only copy
		write_file (old_path, (start == 1) ? "version 1" : "version 0");

	if (start == 3)
		write_file (new_path, "ha");

	call_number = 0;
	fail_at = (ULONG)test_range (0, 8);
	stop_at = (test_random () % 2) ? (ULONG)test_range (1, 8) : 0;

	result = _app_update_replace (source, target);

	is_whole = is_content (target, "version 1") || is_content (target, "version 2");

	// whatever happened: a complete copy under one of the two names, and never half a file as the app
	CHECK (is_whole || (GetFileAttributesW (target) == INVALID_FILE_ATTRIBUTES && is_content (old_path, "version 1")), L"start %u, call %u failed, power lost at %u", start, fail_at, stop_at);

	if (!stop_at)
	{
		CHECK (result != UpdateInstalled || is_content (target, "version 2"), L"start %u, call %u failed", start, fail_at);
		CHECK (result != UpdateUnchanged || is_content (target, "version 1"), L"start %u, call %u failed", start, fail_at);
		CHECK (result != UpdateSavedAsOld || is_content (old_path, "version 1"), L"start %u, call %u failed", start, fail_at);
		CHECK (fail_at || result == UpdateInstalled, L"start %u failed without a reason", start);
	}

	CHECK (!is_delete_scheduled, L"a copy would be deleted at the next restart, start %u", start);

	// the next update repairs everything
	fail_at = stop_at = 0;
	result = _app_update_replace (source, target);

	CHECK (result == UpdateInstalled && is_content (target, "version 2"), L"second update, start %u", start);
	CHECK (GetFileAttributesW (old_path) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW (new_path) == INVALID_FILE_ATTRIBUTES, L"files left, start %u", start);
}

static VOID random_folder (
	LPWSTR buffer,
	ULONG length
)
{
	static const WCHAR letters[] = L"abc XYZ\\/=.-DHuS";

	for (ULONG i = 0; i < length; i++)
		buffer[i] = letters[test_random () % (RTL_NUMBER_OF (letters) - 1)];

	buffer[length] = UNICODE_NULL;
}

// what routine sends, for any folder: the same folder comes back, or the update is refused
static VOID command_line_round_trip ()
{
	static WCHAR cmdline[1024], directory[600], hash[65];
	APP_UPDATE_REQUEST request;
	APP_UPDATE_PARSE result;
	ULONG length = (ULONG)((test_random () % 4) ? test_range (0, 60) : test_range (200, 500));
	BOOLEAN is_hash = (test_random () % 2);

	wcscpy_s (directory, RTL_NUMBER_OF (directory), L"C:");
	random_folder (directory + 2, length);

	for (length += 2; length > 2 && (directory[length - 1] == L' ' || directory[length - 1] == L'\\'); length--)
		directory[length - 1] = UNICODE_NULL;

	if (wcsstr (directory, L" /D=")) // cannot be part of a Windows folder name
		return;

	for (ULONG i = 0; i < 64; i++)
		hash[i] = L"0123456789abcdefABCDEF"[test_random () % 22];

	_r_str_printf (cmdline, RTL_NUMBER_OF (cmdline), L"\"C:\\cache\\new.exe\" /u /S %s%s /D=%s", is_hash ? L"/H=" : L"", is_hash ? hash : L"", directory);

	result = _app_update_parse (&request, cmdline);

	if (result == UpdateRequested)
	{
		CHECK (wcscmp (request.directory, directory) == 0, L"%s became %s", directory, request.directory);
		CHECK (wcscmp (request.hash, is_hash ? hash : L"") == 0, L"hash of %s", cmdline);
		CHECK (wcslen (request.directory) + wcslen (L"\\memreduct.exe.old") < MAX_PATH, L"%s is too long", directory);
	}
	else
	{
		CHECK (result == UpdateInvalid && length + UPDATE_NAME_LENGTH > MAX_PATH, L"%s refused", cmdline);
	}
}

// a hash that is there but damaged must never count as "no hash"
static VOID damaged_hash_is_refused ()
{
	WCHAR cmdline[256], hash[80] = {0};
	APP_UPDATE_REQUEST request;
	ULONG length = (ULONG)test_range (0, 70);

	for (ULONG i = 0; i < length; i++)
		hash[i] = L"0123456789abcdef"[test_random () % 16];

	if (length == 64)
		hash[test_random () % 64] = L'g';

	_r_str_printf (cmdline, RTL_NUMBER_OF (cmdline), L"new.exe /u /S /H=%s /D=C:\\App", hash);

	CHECK (_app_update_parse (&request, cmdline) == UpdateInvalid, L"%s", cmdline);
}

static VOID normal_start_is_no_update ()
{
	static const LPCWSTR cmdlines[] = {
		L"memreduct.exe",
		L"\"C:\\Program Files\\App /D=x\\memreduct.exe\" -clean",
		L"memreduct.exe -clean:full",
		L"memreduct.exe /D=C:\\App",
		L"memreduct.exe /u /S",
		L"memreduct.exe /update /D=C:\\App",
	};
	APP_UPDATE_REQUEST request;

	for (ULONG i = 0; i < RTL_NUMBER_OF (cmdlines); i++)
		CHECK (_app_update_parse (&request, cmdlines[i]) == UpdateNotAsked, L"%s", cmdlines[i]);

	// a folder that is not last would swallow the switches after it
	CHECK (_app_update_parse (&request, L"a.exe /D=C:\\App /u /S") == UpdateInvalid, L"%s", request.directory);
	CHECK (_app_update_parse (&request, L"a.exe /u /D=C:\\A /D=C:\\B") == UpdateRequested && wcscmp (request.directory, L"C:\\B") == 0, L"%s", request.directory);

	CHECK (_app_update_parse (&request, L"a.exe /u /S /D=C:") == UpdateRequested, L"a drive root is refused%s", L"");
	CHECK (_app_update_parse (&request, L"a.exe /u /S /D=E:\\") == UpdateRequested && wcscmp (request.directory, L"E:") == 0, L"%s", request.directory);
	CHECK (_app_update_parse (&request, L"a.exe /u /S /D=folder") == UpdateInvalid, L"a relative folder%s", L"");
}

// between the check and the copy nobody can change the file
static VOID verified_file_is_locked ()
{
	WCHAR path[MAX_PATH], other[MAX_PATH];
	PR_STRING hash = NULL;
	HANDLE hfile, hwrite;
	NTSTATUS status;

	path_to (path, L"signed.exe");
	path_to (other, L"evil.exe");
	write_file (path, "signed");
	write_file (other, "evil");

	hfile = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	status = _r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, NULL, hfile, &hash);
	CloseHandle (hfile);

	CHECK (NT_SUCCESS (status), L"%x", status);

	hfile = _app_update_openverified (path, hash->buffer);

	CHECK (hfile != NULL, L"%s", hash->buffer);

	hwrite = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);

	CHECK (hwrite == INVALID_HANDLE_VALUE, L"written while held: %s", path);
	CHECK (!DeleteFileW (path) && !MoveFileExW (other, path, MOVEFILE_REPLACE_EXISTING), L"swapped while held: %s", path);

	CloseHandle (hfile);

	CHECK (!_app_update_openverified (other, hash->buffer), L"a different file was accepted: %s", other);

	_r_obj_dereference (hash);
}

const TEST update_tests[] = {
	{L"F11", L"after any failure or power loss a complete copy exists, and the next update repairs the rest", any_failure_keeps_a_copy, 3000},
	{L"F10 F14", L"the install folder is passed on exactly, or refused when it is too long", command_line_round_trip, 100000},
	{L"F15", L"a damaged hash is refused", damaged_hash_is_refused, 5000},
	{L"N16 F14", L"only a complete update command is an update; a drive root is a valid folder", normal_start_is_no_update, 1},
	{L"F17", L"the checked file cannot be swapped before it is copied", verified_file_is_locked, 20},
	{0},
};
