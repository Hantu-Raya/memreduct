// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// Self-update. The update check in routine downloads the new exe and runs it elevated as
//   <new exe> /u /S [/H=<sha256>] /D=<install folder>
// The new exe then replaces the installed copy with itself.

#define UPDATE_HASH_LENGTH 64

typedef struct _APP_UPDATE_REQUEST
{
	WCHAR directory[MAX_PATH]; // without a backslash at the end
	WCHAR hash[UPDATE_HASH_LENGTH + 1]; // empty when an app older than 3.5.3.2 started the update
} APP_UPDATE_REQUEST, *PAPP_UPDATE_REQUEST;

typedef enum _APP_UPDATE_PARSE
{
	UpdateNotAsked, // a normal start
	UpdateInvalid, // asked for, but the folder is unusable
	UpdateRequested
} APP_UPDATE_PARSE;

APP_UPDATE_PARSE _app_update_parse (
	_Out_ PAPP_UPDATE_REQUEST request,
	_In_ LPCWSTR cmdline
);

typedef enum _APP_UPDATE_RESULT
{
	UpdateInstalled,
	UpdateUnchanged, // failed, the installed copy is as it was
	UpdateSavedAsOld // failed, the installed copy could not be put back and is in "<target>.old"
} APP_UPDATE_RESULT;

// Replace target with source. At every moment, also when the PC loses power, a complete copy
// exists as target or as "<target>.old"; the next update puts it back.
APP_UPDATE_RESULT _app_update_replace (
	_In_ LPCWSTR source,
	_In_ LPCWSTR target
);

// Returns TRUE when this process was started as an update; it must then exit.
BOOLEAN _app_update_run ();
