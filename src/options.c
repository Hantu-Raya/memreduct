// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "options.h"
#include "rapp.h"
#include "areas.h"

// a yes/no option is stored as "true" or "false"
#define OPTION_BOOLEAN(key, value) {key, value, 0, 1}

static const struct
{
	LPCWSTR key;
	ULONG default_value;
	ULONG min_value;
	ULONG max_value;
} options[] = {
	[OptionAlwaysOnTop] = OPTION_BOOLEAN (L"AlwaysOnTop", FALSE),
	[OptionStartMinimized] = OPTION_BOOLEAN (L"IsStartMinimized", FALSE),
	[OptionConfirmClean] = OPTION_BOOLEAN (L"IsShowReductConfirmation", TRUE),
	[OptionLimitEnabled] = OPTION_BOOLEAN (L"AutoreductEnable", FALSE),
	[OptionLimitPercent] = {L"AutoreductValue", 90, 1, 99},
	[OptionIntervalEnabled] = OPTION_BOOLEAN (L"AutoreductIntervalEnable", FALSE),
	[OptionIntervalMinutes] = {L"AutoreductIntervalValue", 30, 1, 1440},
	[OptionSmartEnabled] = OPTION_BOOLEAN (L"SmartStandbyEnable", FALSE),
	[OptionSmartStandbyMb] = {L"SmartStandbyListMB", 1024, 0, 0x4000000},
	[OptionSmartFreeMb] = {L"SmartStandbyFreeMB", 1024, 0, 0x4000000},
	[OptionGuardEnabled] = OPTION_BOOLEAN (L"PagefileGuardEnable", TRUE),
	[OptionGuardPercent] = {L"PagefileGuardPercent", 90, 1, 100},
	[OptionAreas] = {L"ReductMask2", REDUCT_MASK_DEFAULT, 0, REDUCT_MASK_ALL},
	[OptionFreezesAllowed] = OPTION_BOOLEAN (L"IsAllowStandbyListCleanup", FALSE),
	[OptionHotkeyEnabled] = OPTION_BOOLEAN (L"HotkeyCleanEnable", FALSE),
	[OptionHotkey] = {L"HotkeyClean", MAKEWORD (VK_F1, HOTKEYF_CONTROL), 0, 0xFFFF},
	[OptionShowResult] = OPTION_BOOLEAN (L"BalloonCleanResults", TRUE),
	[OptionSound] = OPTION_BOOLEAN (L"IsNotificationsSound", TRUE),
	[OptionLogResult] = OPTION_BOOLEAN (L"LogCleanResults", FALSE),
	[OptionTrayClick] = {L"TrayActionDc", 0, 0, 2},
	[OptionTrayMiddleClick] = {L"TrayActionMc", 1, 0, 2},
	[OptionWarningPercent] = {L"TrayLevelWarning", 70, 0, 100},
	[OptionDangerPercent] = {L"TrayLevelDanger", 90, 0, 100},
	[OptionColorText] = {L"TrayColorText", RGB (0xFF, 0xFF, 0xFF), 0, 0xFFFFFF},
	[OptionColorBackground] = {L"TrayColorBg", RGB (0x00, 0x80, 0x40), 0, 0xFFFFFF},
	[OptionColorWarning] = {L"TrayColorWarning", RGB (0xFF, 0x80, 0x40), 0, 0xFFFFFF},
	[OptionColorDanger] = {L"TrayColorDanger", RGB (0xEC, 0x1C, 0x24), 0, 0xFFFFFF},
	[OptionTrayTransparent] = OPTION_BOOLEAN (L"TrayUseTransparency", FALSE),
	[OptionTrayBorder] = OPTION_BOOLEAN (L"TrayShowBorder", FALSE),
	[OptionTrayRound] = OPTION_BOOLEAN (L"TrayRoundCorners", FALSE),
	[OptionTrayColorBackground] = OPTION_BOOLEAN (L"TrayChangeBg", TRUE),
	[OptionTrayAntialias] = OPTION_BOOLEAN (L"TrayUseAntialiasing", FALSE),
};

C_ASSERT (RTL_NUMBER_OF (options) == OptionCount);

ULONG _app_option_parse (
	_In_ APP_OPTION option,
	_In_opt_ LPCWSTR text
)
{
	ULONG64 value = 0;

	if (!text || !*text)
		return options[option].default_value;

	if (options[option].max_value == 1)
	{
		if (_wcsicmp (text, L"true") == 0)
			return TRUE;

		if (_wcsicmp (text, L"false") == 0)
			return FALSE;
	}

	for (; *text; text++)
	{
		if (*text < L'0' || *text > L'9')
			return options[option].default_value;

		// anything this large is over every maximum
		if (value <= ULONG_MAX)
			value = value * 10 + (*text - L'0');
	}

	// a bit of another version is ignored; the nearest allowed number would switch every area on
	if (option == OptionAreas)
		return (ULONG)value & REDUCT_MASK_ALL;

	if (value < options[option].min_value)
		return options[option].min_value;

	if (value > options[option].max_value)
		return options[option].max_value;

	return (ULONG)value;
}

ULONG _app_option_get (
	_In_ APP_OPTION option
)
{
	PR_STRING string = _r_config_getstring (options[option].key, NULL);
	ULONG value = _app_option_parse (option, string ? string->buffer : NULL);

	if (string)
		_r_obj_dereference (string);

	return value;
}

VOID _app_option_set (
	_In_ APP_OPTION option,
	_In_ ULONG value
)
{
	if (options[option].max_value == 1)
		_r_config_setboolean (options[option].key, !!value);
	else
		_r_config_setulong (options[option].key, value);
}

VOID _app_option_toggle (
	_In_ APP_OPTION option
)
{
	_app_option_set (option, !_app_option_get (option));
}

VOID _app_option_getrange (
	_In_ APP_OPTION option,
	_Out_ PULONG min_value,
	_Out_ PULONG max_value
)
{
	*min_value = options[option].min_value;
	*max_value = options[option].max_value;
}
