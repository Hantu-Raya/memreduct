// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// When to clean, and when to update the tray icon.
//
// Pure decisions: no clock, settings, window or Windows call. The caller passes in what it
// measured, so tests/ can check every rule and the model checker can prove it.

#define POLICY_WAIT_MIN 30 // seconds between two automatic cleans, at least
#define POLICY_WAIT_MAX 600 // ... and at most, while cleaning does not get below the limit

// milliseconds between two changes of the tray number while nobody is looking at it
#define POLICY_TRAY_WAIT 4500
#define POLICY_TRAY_WAIT_SMALL 29500 // when it is only one percent off

typedef enum _APP_CLEAN_SOURCE
{
	CleanNone,
	CleanAuto, // memory use reached the limit, or the interval has passed
	CleanSmart, // smart standby: the standby list is large and free memory is low
	CleanManual, // the user pressed Clean
	CleanArea, // the user picked one area from the Clean menu
	CleanHotkey,
	CleanCommandLine
} APP_CLEAN_SOURCE;

typedef struct _APP_POLICY_INPUT
{
	LONG64 now; // unix time; the clock can be moved either way
	LONG64 last_clean; // unix time of the last clean, 0 if never
	ULONG used_percent;
	ULONG auto_mask; // areas an automatic clean may touch
	ULONG limit_percent; // 0: the limit is off
	ULONG interval_minutes; // 0: the interval is off
	ULONG64 standby_bytes;
	ULONG64 free_bytes;
	ULONG64 smart_standby_bytes;
	ULONG64 smart_free_bytes; // 0: smart standby is off
} APP_POLICY_INPUT, *PAPP_POLICY_INPUT;

typedef struct _APP_POLICY_STATE
{
	LONG64 smart_last;
	ULONG limit_wait; // doubles while cleaning does not help
} APP_POLICY_STATE, *PAPP_POLICY_STATE;

// The clean to start now, or CleanNone.
APP_CLEAN_SOURCE _app_policy_getclean (
	_Inout_ PAPP_POLICY_STATE state,
	_In_ const APP_POLICY_INPUT *input
);

// The areas a clean from this source touches; 0 means there is nothing to do.
ULONG _app_policy_getmask (
	_In_ APP_CLEAN_SOURCE source,
	_In_ ULONG configured_mask,
	_In_ BOOLEAN is_freezes_allowed
);

// Whole percent, rounded down, 0 to 100. A total of 0 gives 0.
ULONG _app_policy_getpercent (
	_In_ ULONG64 used,
	_In_ ULONG64 total
);

typedef enum _APP_LEVEL
{
	LevelNormal,
	LevelWarning,
	LevelDanger
} APP_LEVEL;

APP_LEVEL _app_policy_getlevel (
	_In_ ULONG percent,
	_In_ ULONG warning,
	_In_ ULONG danger
);

typedef struct _APP_TRAY_STATE
{
	ULONG64 sent; // when the icon was last sent, in milliseconds since startup
	ULONG percent; // the number on the icon
	APP_LEVEL level;
	BOOLEAN is_valid; // FALSE: the taskbar has no current icon
} APP_TRAY_STATE, *PAPP_TRAY_STATE;

typedef enum _APP_TRAY_UPDATE
{
	TrayKeep, // the taskbar is up to date
	TrayText, // someone is looking: refresh the tooltip
	TrayIcon // draw a new icon and refresh the tooltip
} APP_TRAY_UPDATE;

// What to send to the taskbar. Each update costs the taskbar far more than the whole tick costs
// this app, so nothing is sent while the icon is still right.
APP_TRAY_UPDATE _app_policy_gettrayupdate (
	_Inout_ PAPP_TRAY_STATE state,
	_In_ DOUBLE used_percent,
	_In_ ULONG warning,
	_In_ ULONG danger,
	_In_ BOOLEAN is_watched, // the pointer is on the icon or the window is open
	_In_ ULONG64 ticks
);
