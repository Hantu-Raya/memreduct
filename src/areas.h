// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// The memory areas the app can clean. One table row describes a area everywhere: in the
// settings, both menus, the result text and the cleaner.

// bits of the "ReductMask2" setting; never renumber them, they are in users' ini files
#define REDUCT_WORKINGSET 0x01
#define REDUCT_SYSTEMFILECACHE 0x02
#define REDUCT_STANDBYPRIORITY0LIST 0x04
#define REDUCT_STANDBYLIST 0x08
#define REDUCT_MODIFIEDLIST 0x10
#define REDUCT_COMBINEMEMORYLISTS 0x20
#define REDUCT_REGISTRYCACHE 0x40
#define REDUCT_MODIFIEDFILECACHE 0x80

#define REDUCT_MASK_ALL 0xFF
#define REDUCT_MASK_FREEZES (REDUCT_STANDBYLIST | REDUCT_MODIFIEDLIST) // can freeze the PC for up to a minute
#define REDUCT_MASK_DEFAULT (REDUCT_MASK_ALL & ~REDUCT_MASK_FREEZES)

#define AREA_COUNT 8

typedef struct _APP_AREA
{
	ULONG bit;
	ULONG name_id;
	LPCWSTR suffix;
	LPCWSTR log_name;
} APP_AREA, *PAPP_AREA;

// In cleaning order: working sets first, so the pages they give up can be written and purged by
// the later steps. The menu ids IDM_WORKINGSET_CHK + index and IDM_CLEAN_WORKINGSET + index follow
// the same order.
extern const APP_AREA app_areas[AREA_COUNT];

// The translated name with its suffix, for example "Standby list*".
VOID _app_area_getname (
	_In_ ULONG index,
	_Out_writes_z_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
);
