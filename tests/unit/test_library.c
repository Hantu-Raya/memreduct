// The functions of the routine library that past bugs were in.

#include "test.h"

#include "rapp.h"
#include "../../src/resource.h"

#include <psapi.h>

NTSTATUS _r_update_verifymanifest (PR_STRINGREF manifest);

static PWCHAR read_text (
	LPCWSTR path
)
{
	HANDLE hfile = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	ULONG size, read = 0;
	PCHAR bytes;
	PWCHAR text;

	if (hfile == INVALID_HANDLE_VALUE)
	{
		wprintf (L"%s not found: run this from the repository root\n", path);
		exit (2);
	}

	size = GetFileSize (hfile, NULL);
	bytes = calloc (size + 1, 1);
	text = calloc (size + 1, sizeof (WCHAR));

	ReadFile (hfile, bytes, size, &read, NULL);
	CloseHandle (hfile);

	for (ULONG i = 0; i < read; i++)
		text[i] = (UCHAR)bytes[i];

	free (bytes);

	return text;
}

static BOOLEAN is_accepted (
	LPWSTR text
)
{
	R_STRINGREF string;

	_r_obj_initializestringref (&string, text);

	return NT_SUCCESS (_r_update_verifymanifest (&string));
}

// one changed character anywhere in the live VERSION file
static VOID changed_manifest_is_refused ()
{
	static PWCHAR original = NULL;
	WCHAR text[2048], replacement;
	ULONG length, position, end;

	if (!original)
		original = read_text (L"VERSION");

	length = (ULONG)wcslen (original);
	end = (ULONG)(wcsstr (original, L"signature=") - original) + 10 + 128;

	wcscpy_s (text, RTL_NUMBER_OF (text), original);

	CHECK (is_accepted (text), L"the real VERSION is refused, %u characters", length);

	position = (ULONG)test_range (0, end - 1);
	replacement = (WCHAR)test_range (1, 0x17F);

	if (towlower (replacement) == towlower (text[position]) || text[position] == L'\r')
		return;

	text[position] = replacement;

	CHECK (!is_accepted (text), L"accepted with character %u changed to %u", position, replacement);

	// cut off, or with something added
	wcscpy_s (text, RTL_NUMBER_OF (text), original);

	if (test_random () % 2)
		text[position] = UNICODE_NULL;
	else
		wcscat_s (text, RTL_NUMBER_OF (text), L"memreduct=9.9|http://evil/a.exe|00;");

	CHECK (!is_accepted (text), L"accepted when cut or extended at %u", position);
}

static VOID partial_hash_is_an_error ()
{
	WCHAR path[MAX_PATH];
	HANDLE hfile, hlock;
	OVERLAPPED at = {0};
	PR_STRING hash = NULL, whole = NULL;
	ULONG size = (ULONG)test_range (1, 300000), written;
	PBYTE bytes = malloc (size);
	NTSTATUS status, locked_status;

	GetTempPathW (RTL_NUMBER_OF (path), path);
	_r_str_appendformat (path, RTL_NUMBER_OF (path), L"memreduct-hash-%u.bin", GetCurrentProcessId ());

	for (ULONG i = 0; i < size; i++)
		bytes[i] = (BYTE)test_random ();

	hfile = CreateFileW (path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, NULL);
	WriteFile (hfile, bytes, size, &written, NULL);
	SetFilePointer (hfile, 0, NULL, FILE_BEGIN);

	status = _r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, NULL, hfile, &whole);

	// another program locks one byte, so reading fails somewhere in the middle
	hlock = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
	at.Offset = (ULONG)test_range (0, size - 1);
	LockFileEx (hlock, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &at);
	SetFilePointer (hfile, 0, NULL, FILE_BEGIN);

	locked_status = _r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, NULL, hfile, &hash);

	CloseHandle (hlock);
	CloseHandle (hfile);
	free (bytes);

	CHECK (NT_SUCCESS (status) && whole && whole->length == 64 * sizeof (WCHAR), L"%x", status);
	_r_obj_dereference (whole);

	CHECK (!NT_SUCCESS (locked_status) && !hash, L"%u bytes, byte %u unreadable, status %x", size, at.Offset, locked_status);
}

static VOID failed_hash_leaks_no_handle ()
{
	R_STRINGREF path;
	PR_STRING hash = NULL;
	DWORD before, after;

	_r_obj_initializestringref (&path, L"VERSION");

	_r_crypt_getfilehash (L"no such algorithm", &path, NULL, &hash);
	GetProcessHandleCount (GetCurrentProcess (), &before);

	for (ULONG i = 0; i < 100; i++)
		_r_crypt_getfilehash (L"no such algorithm", &path, NULL, &hash);

	GetProcessHandleCount (GetCurrentProcess (), &after);

	CHECK (after < before + 50 && !hash, L"%u handles, then %u", before, after);
}

// settings are stored under a 32-bit hash of their name: two names with one hash would share a value
static VOID setting_names_do_not_collide ()
{
	static const LPCWSTR files[] = {L"src\\options.c", L"src\\clean.c", L"src\\tray.c", L"routine\\src\\rapp.c"};
	static WCHAR names[128][64];
	static ULONG hashes[128];
	WCHAR full[80];
	R_STRINGREF string;
	ULONG count = 0, length;
	PWCHAR text, ptr, end;
	BOOLEAN is_known;

	for (ULONG i = 0; i < RTL_NUMBER_OF (files); i++)
	{
		text = read_text (files[i]);

		for (ptr = text; (ptr = wcsstr (ptr, L"L\"")) != NULL; ptr = end)
		{
			ptr += 2;
			end = ptr;

			while (iswalnum (*end))
				end++;

			length = (ULONG)(end - ptr);

			if (*end != L'"' || length < 4 || length >= 64)
				continue;

			_r_str_printf (full, RTL_NUMBER_OF (full), L"memreduct\\%.*s", length, ptr);
			_r_obj_initializestringref (&string, full);

			is_known = FALSE;

			for (ULONG j = 0; j < count; j++)
				is_known |= (_wcsicmp (names[j], full) == 0);

			if (is_known || count == RTL_NUMBER_OF (names))
				continue;

			wcscpy_s (names[count], 64, full);
			hashes[count] = _r_str_gethash2 (&string, TRUE);

			CHECK (hashes[count], L"%s", full);

			for (ULONG j = 0; j < count; j++)
				CHECK (hashes[j] != hashes[count], L"%s and %s", names[j], names[count]);

			count += 1;
		}

		free (text);
	}

	CHECK (count >= 35, L"only %u names found", count);
}

static SIZE_T private_bytes ()
{
	PROCESS_MEMORY_COUNTERS_EX counters = {0};

	K32GetProcessMemoryInfo (GetCurrentProcess (), (PPROCESS_MEMORY_COUNTERS)&counters, sizeof (counters));

	return counters.PrivateUsage;
}

// the app looks up four texts for every tooltip, for weeks
static VOID text_lookup_leaks_nothing ()
{
	SIZE_T before, after;

	_r_locale_getstring (IDS_GROUP_COMMIT);
	before = private_bytes ();

	for (ULONG i = 0; i < 200000; i++)
		_r_locale_getstring (IDS_GROUP_COMMIT);

	after = private_bytes ();

	CHECK (after < before + 0x100000, L"%zu KB lost in 200000 lookups", (after - before) / 1024);
}

const TEST library_tests[] = {
	{L"F15 F18", L"the update manifest is refused after any change", changed_manifest_is_refused, 3000},
	{L"F19", L"a file that cannot be read to the end has no hash", partial_hash_is_an_error, 200},
	{L"F20", L"a failed hash closes its file", failed_hash_leaks_no_handle, 1},
	{L"N21", L"looking up a text that has no translation loses no memory", text_lookup_leaks_nothing, 1},
	{L"", L"no two settings share a hash", setting_names_do_not_collide, 1},
	{0},
};
