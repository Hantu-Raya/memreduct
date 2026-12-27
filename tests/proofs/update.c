// Proof about _app_update_replace in src/update.c: with any combination of failing file calls and a
// power loss at any moment, a complete copy of the program is always left, and the next update
// finds it.
//
// The file system is modelled as four files, each missing, damaged, or a complete copy. Assumed: a
// rename is complete or did not happen, and Windows can tell whether a file exists. Not modelled:
// whether the disk really kept what Windows reported as written.

#include "routine.h"

typedef enum
{
	FileMissing,
	FileDamaged,
	FileInstalled, // the version that was installed
	FileEarlier, // a complete older version, left by an earlier update
	FileNew
} FILE_STATE;

static FILE_STATE file_source, file_target, file_old, file_new;
static BOOLEAN is_power_lost;
static BOOLEAN is_reliable; // no more failures

#define PATH_SOURCE 1
#define PATH_TARGET 2
#define PATH_OLD 3
#define PATH_NEW 4

// a path is a number in this model: its first character
static FILE_STATE *file_at (LPCWSTR path)
{
	switch (path[0])
	{
		case PATH_SOURCE: return &file_source;
		case PATH_TARGET: return &file_target;
		case PATH_OLD: return &file_old;
	}

	return &file_new;
}

// "%s.old" and "%s.new"
static void _r_str_printf (LPWSTR buffer, ULONG_PTR length, LPCWSTR format, LPCWSTR path)
{
	buffer[0] = (format[3] == L'o') ? PATH_OLD : PATH_NEW;
	buffer[1] = UNICODE_NULL;
}

static ULONG GetFileAttributesW (LPCWSTR path)
{
	return (*file_at (path) == FileMissing) ? 0xFFFFFFFFu : 0;
}

static BOOL SetFileAttributesW (LPCWSTR path, ULONG attributes)
{
	return TRUE;
}

// every call can fail; after a power loss nothing changes any more
static BOOLEAN works ()
{
	if (is_reliable)
		return TRUE;

	if (nondet_boolean ())
		is_power_lost = TRUE;

	return !is_power_lost && nondet_boolean ();
}

static BOOL DeleteFileW (LPCWSTR path)
{
	if (*file_at (path) == FileMissing || !works ())
		return FALSE;

	*file_at (path) = FileMissing;

	return TRUE;
}

#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_DELAY_UNTIL_REBOOT 4
#define MOVEFILE_WRITE_THROUGH 8
#define FILE_ATTRIBUTE_NORMAL 0
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu

// a rename happens completely or not at all
static BOOL MoveFileExW (LPCWSTR from, LPCWSTR to, ULONG flags)
{
	// Deleting at the next restart would hit whatever has the name by then.
	PROVE (to != NULL, "nothing is scheduled for deletion");

	if (*file_at (from) == FileMissing || (*file_at (to) != FileMissing && !(flags & MOVEFILE_REPLACE_EXISTING)) || !works ())
		return FALSE;

	*file_at (to) = *file_at (from);
	*file_at (from) = FileMissing;

	return TRUE;
}

// a copy that fails or is interrupted can leave a damaged file
static BOOL CopyFileW (LPCWSTR from, LPCWSTR to, BOOL is_new)
{
	if (is_power_lost)
		return FALSE;

	*file_at (to) = FileDamaged;

	if (!works ())
		return FALSE;

	*file_at (to) = *file_at (from);

	return TRUE;
}

#include "update_replace.h"

// After any failure or power loss, an update without failures installs the new version.
void the_next_update_repairs ()
{
	static const WCHAR source[] = {PATH_SOURCE, 0}, target[] = {PATH_TARGET, 0};

	file_source = FileNew;
	file_target = FileInstalled;
	file_old = nondet_boolean () ? FileMissing : FileEarlier;
	file_new = nondet_boolean () ? FileMissing : FileDamaged;
	is_power_lost = FALSE;

	_app_update_replace (source, target);

	is_power_lost = FALSE;
	is_reliable = TRUE;

	PROVE (_app_update_replace (source, target) == UpdateInstalled, "it reports success");
	PROVE (file_target == FileNew && file_old == FileMissing && file_new == FileMissing, "the new version, and nothing left behind");
}

void a_complete_copy_is_always_left ()
{
	static const WCHAR source[] = {PATH_SOURCE, 0}, target[] = {PATH_TARGET, 0};
	APP_UPDATE_RESULT result;
	FILE_STATE installed;

	// every state an earlier update can leave
	file_source = FileNew;
	file_target = nondet_ulong ();
	file_old = nondet_ulong ();
	file_new = nondet_ulong ();
	ASSUME (file_new <= FileNew);
	ASSUME ((file_target == FileInstalled && (file_old == FileMissing || file_old == FileEarlier)) || (file_target == FileMissing && file_old == FileInstalled));
	is_power_lost = FALSE;

	result = _app_update_replace (source, target);

	PROVE (file_target != FileDamaged, "the installed program is never half a file");
	PROVE (file_target == FileInstalled || file_target == FileNew || (file_target == FileMissing && file_old == FileInstalled), "a complete current copy is left");

	if (!is_power_lost)
	{
		PROVE (result != UpdateInstalled || file_target == FileNew, "installed means the new version is there");
		PROVE (result != UpdateUnchanged || file_target == FileInstalled, "unchanged means the old version is there");
		PROVE (result != UpdateSavedAsOld || file_old == FileInstalled, "saved as .old means it is there");
	}
}
