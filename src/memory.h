// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// One measurement of the PC's memory.

#define MEMORY_MAX_PAGEFILES 16

typedef struct _APP_USAGE
{
	ULONG64 total_bytes;
	ULONG64 used_bytes; // never more than total_bytes
	ULONG64 free_bytes;
	DOUBLE percent; // 0 to 100, also when the total is 0
} APP_USAGE, *PAPP_USAGE;

typedef struct _APP_PAGEFILE
{
	WCHAR name[128];
	APP_USAGE usage;
	ULONG64 peak_bytes;
	ULONG64 min_bytes;
	ULONG64 max_bytes;
} APP_PAGEFILE, *PAPP_PAGEFILE;

typedef struct _APP_MEMORY
{
	// always measured
	APP_USAGE physical;
	APP_USAGE commit;
	ULONG64 commit_peak;

	// with MEMORY_CACHE
	APP_USAGE cache;

	// with MEMORY_LISTS; needs an elevated process, otherwise is_lists_valid is FALSE
	BOOLEAN is_lists_valid;
	ULONG64 standby_bytes;
	ULONG64 modified_bytes;
	ULONG64 modified_pagefile_bytes;
	ULONG64 free_bytes;

	// with MEMORY_PAGEFILES
	BOOLEAN is_pagefile_valid; // FALSE: Windows did not answer, which is not the same as no pagefile
	APP_USAGE pagefile; // all pagefiles together
	ULONG pagefile_count;
	APP_PAGEFILE pagefiles[MEMORY_MAX_PAGEFILES];
} APP_MEMORY, *PAPP_MEMORY;

#define MEMORY_CACHE 0x01
#define MEMORY_LISTS 0x02
#define MEMORY_PAGEFILES 0x04
#define MEMORY_ALL (MEMORY_CACHE | MEMORY_LISTS | MEMORY_PAGEFILES)

// Physical memory and commit charge cost two fast calls; ask for the rest only when it is used.
VOID _app_memory_query (
	_Out_ PAPP_MEMORY memory,
	_In_ ULONG flags
);
