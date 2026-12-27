// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// Every number, colour and on/off setting stored in the ini file. The key, default and allowed
// range of each one are in the table in options.c and nowhere else.

typedef enum _APP_OPTION
{
	OptionAlwaysOnTop,
	OptionStartMinimized,
	OptionConfirmClean,
	OptionLimitEnabled,
	OptionLimitPercent,
	OptionIntervalEnabled,
	OptionIntervalMinutes,
	OptionSmartEnabled,
	OptionSmartStandbyMb,
	OptionSmartFreeMb,
	OptionGuardEnabled,
	OptionGuardPercent,
	OptionAreas,
	OptionFreezesAllowed,
	OptionHotkeyEnabled,
	OptionHotkey,
	OptionShowResult,
	OptionSound,
	OptionLogResult,
	OptionTrayClick,
	OptionTrayMiddleClick,
	OptionWarningPercent,
	OptionDangerPercent,
	OptionColorText,
	OptionColorBackground,
	OptionColorWarning,
	OptionColorDanger,
	OptionTrayTransparent,
	OptionTrayBorder,
	OptionTrayRound,
	OptionTrayColorBackground,
	OptionTrayAntialias,
	OptionCount
} APP_OPTION;

// Always a valid value: text that is not a number gives the default, and a number outside the
// allowed range gives the nearest allowed one.
ULONG _app_option_get (
	_In_ APP_OPTION option
);

VOID _app_option_set (
	_In_ APP_OPTION option,
	_In_ ULONG value
);

VOID _app_option_toggle (
	_In_ APP_OPTION option
);

VOID _app_option_getrange (
	_In_ APP_OPTION option,
	_Out_ PULONG min_value,
	_Out_ PULONG max_value
);

// What _app_option_get returns when the ini file contains this text (NULL: no such line).
ULONG _app_option_parse (
	_In_ APP_OPTION option,
	_In_opt_ LPCWSTR text
);
