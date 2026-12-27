// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "window.h"
#include "clean.h"
#include "memory.h"
#include "options.h"
#include "pagefile.h"
#include "policy.h"
#include "rapp.h"
#include "areas.h"
#include "report.h"
#include "resource.h"
#include "settings.h"
#include "text.h"
#include "tray.h"

#define WINDOW_UID 1337 // of the timer and the hotkey
#define WINDOW_TIMER_VISIBLE 1000 // milliseconds
#define WINDOW_TIMER_HIDDEN 5000 // waking up is most of the cost of a hidden window

// positions in the IDM_MAIN menu
#define MENU_VIEW 1
#define MENU_LANGUAGE 4

// The list: groups of three rows, then one row per pagefile.
#define ROWS_PER_GROUP 3
#define VALUE_MARGIN 6 // pixels, as Windows draws it

enum
{
	RowPhysical = 0,
	RowPagefile = 3,
	RowCache = 6,
	RowCommit = 9,
	RowLists = 12,
	RowPagefiles = 15,
	RowCount = RowPagefiles + MEMORY_MAX_PAGEFILES
};

static const ULONG group_titles[] = {
	IDS_GROUP_1,
	IDS_GROUP_2,
	IDS_GROUP_3,
	IDS_GROUP_COMMIT,
	IDS_GROUP_LISTS,
	IDS_GROUP_PAGEFILES,
};

static const ULONG row_labels[RowPagefiles] = {
	IDS_ITEM_1, IDS_ITEM_2, IDS_ITEM_3, // physical memory
	IDS_ITEM_1, IDS_ITEM_2, IDS_ITEM_3, // all pagefiles
	IDS_ITEM_1, IDS_ITEM_2, IDS_ITEM_3, // system file cache
	IDS_ITEM_1, IDS_ITEM_2, IDS_ITEM_LIMIT, // commit charge
	IDS_ITEM_STANDBY, IDS_ITEM_MODIFIED, IDS_ITEM_FREE, // memory lists
};

static const struct
{
	ULONG id; // or the position, for a submenu
	ULONG text_id;
	LPCWSTR suffix;
} menu_texts[] = {
	{IDM_SETTINGS, IDS_SETTINGS, L"...\tF2"},
	{IDM_EXIT, IDS_EXIT, L""},
	{IDM_ALWAYSONTOP_CHK, IDS_ALWAYSONTOP_CHK, L""},
	{IDM_LOADONSTARTUP_CHK, IDS_LOADONSTARTUP_CHK, L""},
	{IDM_USEDARKTHEME, IDS_USEDARKTHEME, L""},
	{IDM_STARTMINIMIZED_CHK, IDS_STARTMINIMIZED_CHK, L""},
	{IDM_REDUCTCONFIRMATION_CHK, IDS_REDUCTCONFIRMATION_CHK, L""},
	{IDM_SKIPUACWARNING_CHK, IDS_SKIPUACWARNING_CHK, L""},
	{IDM_CHECKUPDATES_CHK, IDS_CHECKUPDATES_CHK, L""},
	{IDM_CLEARPAGEFILE_CHK, IDS_CLEARPAGEFILE_CHK, L""},
	{IDM_ENCRYPTPAGEFILE_CHK, IDS_ENCRYPTPAGEFILE_CHK, L""},
	{IDM_WEBSITE, IDS_WEBSITE, L""},
	{IDM_CHECKUPDATES, IDS_CHECKUPDATES, L""},
	{IDM_ABOUT, IDS_ABOUT, L"\tF1"},
	{IDM_PAGEFILE_REPORT, IDS_PAGEFILE_REPORT, L"..."},
};

static const ULONG menu_titles[] = {
	IDS_FILE,
	IDS_VIEW,
	IDS_SETTINGS,
	IDS_HELP,
};

static const ULONG menu_checks[] = {
	IDM_ALWAYSONTOP_CHK,
	IDM_USEDARKTHEME,
	IDM_REDUCTCONFIRMATION_CHK,
	IDM_LOADONSTARTUP_CHK,
	IDM_STARTMINIMIZED_CHK,
	IDM_SKIPUACWARNING_CHK,
	IDM_CHECKUPDATES_CHK,
	IDM_SMARTSTANDBY_CHK,
	IDM_PAGEFILEGUARD_CHK,
	IDM_CLEARPAGEFILE_CHK,
	IDM_ENCRYPTPAGEFILE_CHK,
};

// What each row shows. The list asks for these texts when it draws, see LVN_GETDISPINFO.
static struct
{
	WCHAR text[96];
	APP_LEVEL level;
	BOOLEAN is_changed; // not drawn yet
} rows[RowCount] = {0};

static ULONG pagefile_rows = 0;
static WCHAR pagefile_names[MEMORY_MAX_PAGEFILES][RTL_FIELD_SIZE (APP_PAGEFILE, name) / sizeof (WCHAR)] = {0};

//
// List
//

static COLORREF _app_window_getcolor (
	_In_ HWND hlist,
	_In_ APP_LEVEL level
)
{
	if (level == LevelNormal)
		return (COLORREF)SendMessageW (hlist, LVM_GETTEXTCOLOR, 0, 0);

	return _app_option_get (level == LevelDanger ? OptionColorDanger : OptionColorWarning);
}

// Draws the values that changed. When the list draws a row itself it draws every group heading
// again too, which costs more than everything else the open window does.
static VOID _app_window_drawchanges (
	_In_ HWND hwnd
)
{
	HWND hlist = GetDlgItem (hwnd, IDC_LISTVIEW);
	COLORREF background = (COLORREF)SendMessageW (hlist, LVM_GETBKCOLOR, 0, 0);
	ULONG hot_row = (ULONG)SendMessageW (hlist, LVM_GETHOTITEM, 0, 0);
	HGDIOBJ prev_font;
	RECT rect;
	HDC hdc = GetDC (hlist);

	if (!hdc)
		return;

	prev_font = SelectObject (hdc, (HFONT)SendMessageW (hlist, WM_GETFONT, 0, 0));

	SetBkMode (hdc, TRANSPARENT);

	for (ULONG row = 0; row < RowCount; row++)
	{
		if (!rows[row].is_changed)
			continue;

		rows[row].is_changed = FALSE;

		rect.left = LVIR_LABEL;
		rect.top = 1; // the list wants the column number here

		if (SendMessageW (hlist, LVM_GETGROUPSTATE, min (row, RowPagefiles) / ROWS_PER_GROUP, LVGS_COLLAPSED) || !SendMessageW (hlist, LVM_GETSUBITEMRECT, row, (LPARAM)&rect))
			continue;

		// the row under the pointer and the selected one have a special background
		if (row == hot_row || SendMessageW (hlist, LVM_GETITEMSTATE, row, LVIS_SELECTED | LVIS_FOCUSED))
		{
			InvalidateRect (hlist, &rect, FALSE);
			continue;
		}

		rect.right -= 2; // keep the line at the end of the column

		_r_dc_fillrect (hdc, &rect, background);

		rect.left += VALUE_MARGIN;

		SetTextColor (hdc, _app_window_getcolor (hlist, rows[row].level));
		DrawTextW (hdc, rows[row].text, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
	}

	SelectObject (hdc, prev_font);
	ReleaseDC (hlist, hdc);
}

static VOID _app_window_setrow (
	_In_ HWND hwnd,
	_In_ ULONG row,
	_In_ LPCWSTR text,
	_In_ APP_LEVEL level
)
{
	if (wcscmp (rows[row].text, text) != 0)
	{
		_r_str_copy (rows[row].text, RTL_NUMBER_OF (rows[row].text), text);
		rows[row].is_changed = TRUE;
	}

	if (rows[row].level != level)
	{
		rows[row].level = level;
		_r_wnd_sendmessage (hwnd, IDC_LISTVIEW, LVM_REDRAWITEMS, row, row); // the label changes colour too
	}
}

static VOID _app_window_setbytes (
	_In_ HWND hwnd,
	_In_ ULONG row,
	_In_ ULONG64 bytes,
	_In_ APP_LEVEL level
)
{
	WCHAR text[64];

	_r_format_bytesize64 (text, RTL_NUMBER_OF (text), bytes);
	_app_window_setrow (hwnd, row, text, level);
}

static VOID _app_window_setusage (
	_In_ HWND hwnd,
	_In_ ULONG row,
	_In_ const APP_USAGE *usage,
	_In_ ULONG warning,
	_In_ ULONG danger
)
{
	WCHAR text[64];
	APP_LEVEL level = _app_policy_getlevel ((ULONG)usage->percent, warning, danger);

	_r_str_printf (text, RTL_NUMBER_OF (text), L"%.3f%%", usage->percent);

	_app_window_setrow (hwnd, row, text, level);
	_app_window_setbytes (hwnd, row + 1, usage->free_bytes, level);
	_app_window_setbytes (hwnd, row + 2, usage->total_bytes, level);
}

static VOID _app_window_setpagefiles (
	_In_ HWND hwnd,
	_In_ const APP_MEMORY *memory,
	_In_ ULONG warning,
	_In_ ULONG danger
)
{
	WCHAR used[32], total[32], text[96];
	const APP_PAGEFILE *pagefile;

	while (pagefile_rows > memory->pagefile_count)
	{
		pagefile_rows -= 1;
		rows[RowPagefiles + pagefile_rows].text[0] = UNICODE_NULL;

		_r_listview_deleteitem (hwnd, IDC_LISTVIEW, RowPagefiles + pagefile_rows);
	}

	for (ULONG i = 0; i < memory->pagefile_count; i++)
	{
		pagefile = &memory->pagefiles[i];

		if (i == pagefile_rows)
		{
			_r_listview_additem (hwnd, IDC_LISTVIEW, RowPagefiles + i, (LPWSTR)pagefile->name, I_DEFAULT, RowPagefiles / ROWS_PER_GROUP, 0);
			_r_listview_setitem (hwnd, IDC_LISTVIEW, RowPagefiles + i, 1, LPSTR_TEXTCALLBACK, I_DEFAULT, I_DEFAULT, I_DEFAULT);
			pagefile_rows += 1;
		}
		else if (wcscmp (pagefile_names[i], pagefile->name) != 0) // another file took this place
		{
			_r_listview_setitem (hwnd, IDC_LISTVIEW, RowPagefiles + i, 0, (LPWSTR)pagefile->name, I_DEFAULT, I_DEFAULT, I_DEFAULT);
		}

		_r_str_copy (pagefile_names[i], RTL_NUMBER_OF (pagefile_names[i]), pagefile->name);

		_r_format_bytesize64 (used, RTL_NUMBER_OF (used), pagefile->usage.used_bytes);
		_r_format_bytesize64 (total, RTL_NUMBER_OF (total), pagefile->usage.total_bytes);
		_r_str_printf (text, RTL_NUMBER_OF (text), L"%s / %s", used, total);

		_app_window_setrow (hwnd, RowPagefiles + i, text, _app_policy_getlevel ((ULONG)pagefile->usage.percent, warning, danger));
	}
}

static VOID _app_window_showmemory (
	_In_ HWND hwnd,
	_In_ const APP_MEMORY *memory
)
{
	ULONG warning = _app_option_get (OptionWarningPercent);
	ULONG danger = _app_option_get (OptionDangerPercent);

	_app_window_setusage (hwnd, RowPhysical, &memory->physical, warning, danger);
	_app_window_setusage (hwnd, RowPagefile, &memory->pagefile, warning, danger);
	_app_window_setusage (hwnd, RowCache, &memory->cache, warning, danger);
	_app_window_setusage (hwnd, RowCommit, &memory->commit, warning, danger);

	if (memory->is_lists_valid)
	{
		_app_window_setbytes (hwnd, RowLists, memory->standby_bytes, LevelNormal);
		_app_window_setbytes (hwnd, RowLists + 1, memory->modified_bytes, LevelNormal);
		_app_window_setbytes (hwnd, RowLists + 2, memory->free_bytes, LevelNormal);
	}
	else
	{
		for (ULONG i = 0; i < ROWS_PER_GROUP; i++)
			_app_window_setrow (hwnd, RowLists + i, L"n/a", LevelNormal);
	}

	_app_window_setpagefiles (hwnd, memory, warning, danger);
	_app_window_drawchanges (hwnd);
}

static LONG_PTR _app_window_customdraw (
	_In_ LPNMLVCUSTOMDRAW draw
)
{
	APP_LEVEL level;

	if (draw->nmcd.dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYITEMDRAW;

	if (draw->nmcd.dwDrawStage != CDDS_ITEMPREPAINT || draw->nmcd.dwItemSpec >= RowCount)
		return CDRF_DODEFAULT;

	level = rows[draw->nmcd.dwItemSpec].level;

	if (level == LevelNormal)
		return CDRF_DODEFAULT;

	draw->clrText = _app_window_getcolor (draw->nmcd.hdr.hwndFrom, level);

	return CDRF_NEWFONT;
}

static VOID _app_window_resizecolumns (
	_In_ HWND hwnd
)
{
	_r_listview_setcolumn (hwnd, IDC_LISTVIEW, 0, NULL, -50);
	_r_listview_setcolumn (hwnd, IDC_LISTVIEW, 1, NULL, -50);
}

//
// Timer
//

static VOID CALLBACK _app_window_timer (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ UINT_PTR id_event,
	_In_ ULONG time
);

static VOID _app_window_settimer (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_visible
)
{
	static ULONG current = 0;

	ULONG interval = is_visible ? WINDOW_TIMER_VISIBLE : WINDOW_TIMER_HIDDEN;

	if (interval == current)
		return;

	// the tolerance lets Windows wake the PC once for several programs
	if (SetCoalescableTimer (hwnd, WINDOW_UID, interval, &_app_window_timer, interval / 10) || SetTimer (hwnd, WINDOW_UID, interval, &_app_window_timer))
		current = interval;
}

static VOID _app_window_checkclean (
	_In_ HWND hwnd,
	_In_ const APP_MEMORY *memory
)
{
	static APP_POLICY_STATE state = {0};

	APP_POLICY_INPUT input = {0};
	APP_CLEAN_SOURCE source;
	INT focus_id;

	if (_app_clean_isbusy () || !_r_sys_iselevated ())
		return;

	// the user is typing a new limit: "80" passes through "8"
	focus_id = GetDlgCtrlID (GetFocus ());

	if (focus_id == IDC_AUTOREDUCTVALUE_CTRL || focus_id == IDC_AUTOREDUCTINTERVALVALUE_CTRL)
		return;

	input.now = _r_unixtime_now ();
	input.last_clean = _app_clean_getlasttime ();
	input.used_percent = _app_policy_getpercent (memory->physical.used_bytes, memory->physical.total_bytes);
	input.auto_mask = _app_policy_getmask (CleanAuto, _app_option_get (OptionAreas), !!_app_option_get (OptionFreezesAllowed));

	if (_app_option_get (OptionLimitEnabled))
		input.limit_percent = _app_option_get (OptionLimitPercent);

	if (_app_option_get (OptionIntervalEnabled))
		input.interval_minutes = _app_option_get (OptionIntervalMinutes);

	if (memory->is_lists_valid && _app_option_get (OptionSmartEnabled))
	{
		input.standby_bytes = memory->standby_bytes;
		input.free_bytes = memory->free_bytes;
		input.smart_standby_bytes = (ULONG64)_app_option_get (OptionSmartStandbyMb) << 20;
		input.smart_free_bytes = (ULONG64)_app_option_get (OptionSmartFreeMb) << 20;
	}

	source = _app_policy_getclean (&state, &input);

	if (source != CleanNone)
		_app_clean_start (hwnd, source, 0);
}

static VOID _app_window_update (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_visible,
	_In_ BOOLEAN is_timer
)
{
	APP_MEMORY memory;
	ULONG flags = 0;

	if (is_visible)
		flags = MEMORY_ALL;
	else if (is_timer && _app_option_get (OptionSmartEnabled))
		flags = MEMORY_LISTS;

	_app_window_settimer (hwnd, is_visible);

	_app_memory_query (&memory, flags);

	// only the timer may start a clean, never a change of colour or size
	if (is_timer)
		_app_window_checkclean (hwnd, &memory);

	_app_tray_update (&memory);

	if (is_visible)
		_app_window_showmemory (hwnd, &memory);
}

static VOID CALLBACK _app_window_timer (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ UINT_PTR id_event,
	_In_ ULONG time
)
{
	_app_window_update (hwnd, _r_wnd_isvisible (hwnd, TRUE), TRUE);
}

VOID _app_window_refresh ()
{
	HWND hwnd = _r_app_gethwnd ();

	_app_tray_invalidate ();
	_app_window_update (hwnd, _r_wnd_isvisible (hwnd, TRUE), FALSE);
	_r_listview_redraw (hwnd, IDC_LISTVIEW);
}

//
// Commands
//

static BOOLEAN _app_window_ischecked (
	_In_ ULONG menu_id
)
{
	switch (menu_id)
	{
		case IDM_ALWAYSONTOP_CHK:
			return !!_app_option_get (OptionAlwaysOnTop);

		case IDM_USEDARKTHEME:
			return _r_theme_isenabled ();

		case IDM_REDUCTCONFIRMATION_CHK:
			return !!_app_option_get (OptionConfirmClean);

		case IDM_LOADONSTARTUP_CHK:
			return _r_autorun_isenabled ();

		case IDM_STARTMINIMIZED_CHK:
			return !!_app_option_get (OptionStartMinimized);

		case IDM_SKIPUACWARNING_CHK:
			return _r_skipuac_isenabled ();

		case IDM_CHECKUPDATES_CHK:
			return _r_update_isenabled (FALSE);

		case IDM_SMARTSTANDBY_CHK:
			return !!_app_option_get (OptionSmartEnabled);

		case IDM_PAGEFILEGUARD_CHK:
			return !!_app_option_get (OptionGuardEnabled);

		case IDM_CLEARPAGEFILE_CHK:
			return _app_pagefile_iswiped ();

		case IDM_ENCRYPTPAGEFILE_CHK:
			return _app_pagefile_isencrypted ();
	}

	return FALSE;
}

static VOID _app_window_toggle (
	_In_ HWND hwnd,
	_In_ ULONG menu_id
)
{
	BOOLEAN is_enabled = !_app_window_ischecked (menu_id);

	switch (menu_id)
	{
		case IDM_ALWAYSONTOP_CHK:
		{
			_app_option_set (OptionAlwaysOnTop, is_enabled);
			_r_wnd_top (hwnd, is_enabled);

			break;
		}

		case IDM_USEDARKTHEME:
		{
			_r_theme_enable (hwnd, is_enabled);
			break;
		}

		case IDM_REDUCTCONFIRMATION_CHK:
		{
			_app_option_set (OptionConfirmClean, is_enabled);
			break;
		}

		case IDM_LOADONSTARTUP_CHK:
		{
			_r_autorun_enable (hwnd, is_enabled);
			break;
		}

		case IDM_STARTMINIMIZED_CHK:
		{
			_app_option_set (OptionStartMinimized, is_enabled);
			break;
		}

		case IDM_SKIPUACWARNING_CHK:
		{
			_r_skipuac_enable (hwnd, is_enabled);
			break;
		}

		case IDM_CHECKUPDATES_CHK:
		{
			_r_update_enable (is_enabled);
			break;
		}

		case IDM_SMARTSTANDBY_CHK:
		{
			_app_option_set (OptionSmartEnabled, is_enabled);
			break;
		}

		case IDM_PAGEFILEGUARD_CHK:
		{
			_app_option_set (OptionGuardEnabled, is_enabled);
			break;
		}

		case IDM_CLEARPAGEFILE_CHK:
		{
			LSTATUS status = _app_pagefile_setwiped (is_enabled);

			if (status != ERROR_SUCCESS)
				_r_show_errormessage (hwnd, NULL, status, NULL, ET_WINDOWS);

			break;
		}

		case IDM_ENCRYPTPAGEFILE_CHK:
		{
			LSTATUS status = _app_pagefile_setencrypted (is_enabled);

			if (status != ERROR_SUCCESS)
				_r_show_errormessage (hwnd, NULL, status, NULL, ET_WINDOWS);
			else if (is_enabled)
				_r_show_message (hwnd, MB_OK | MB_ICONINFORMATION, _r_locale_getstring (IDS_ENCRYPTPAGEFILE_CHK), _r_locale_getstring (IDS_ENCRYPTPAGEFILE_NOTE));

			break;
		}
	}
}

// Ticks are set when a menu opens, so they are right however the setting was changed.
static VOID _app_window_checkmenu (
	_In_ HMENU hmenu
)
{
	for (ULONG i = 0; i < RTL_NUMBER_OF (menu_checks); i++)
	{
		if (GetMenuState (hmenu, menu_checks[i], MF_BYCOMMAND) != ULONG_MAX)
			_r_menu_checkitem (hmenu, menu_checks[i], 0, MF_BYCOMMAND, _app_window_ischecked (menu_checks[i]));
	}
}

BOOLEAN _app_window_setarea (
	_In_ HWND hwnd,
	_In_ ULONG bit,
	_In_ BOOLEAN is_enabled
)
{
	ULONG mask;

	if (is_enabled && (bit & REDUCT_MASK_FREEZES) && !_r_show_confirmmessage (hwnd, _r_locale_getstring (IDS_QUESTION_WARNING), NULL, L"IsShowWarningConfirmation", FALSE))
		return FALSE;

	mask = _app_option_get (OptionAreas); // after the question: another area may have changed meanwhile

	_app_option_set (OptionAreas, is_enabled ? (mask | bit) : (mask & ~bit));

	return TRUE;
}

VOID _app_window_sethotkey (
	_In_ HWND hwnd
)
{
	ULONG hotkey = _app_option_get (OptionHotkey);
	ULONG key = LOBYTE (hotkey);
	ULONG flags = HIBYTE (hotkey);
	ULONG modifiers = 0;

	UnregisterHotKey (hwnd, WINDOW_UID);

	if (!_app_option_get (OptionHotkeyEnabled) || !key || !_r_sys_iselevated ())
		return;

	if (flags & HOTKEYF_SHIFT)
		modifiers |= MOD_SHIFT;

	if (flags & HOTKEYF_CONTROL)
		modifiers |= MOD_CONTROL;

	if (flags & HOTKEYF_ALT)
		modifiers |= MOD_ALT;

	// a plain letter would stop working in every other program
	if (!(modifiers & (MOD_CONTROL | MOD_ALT)) && (key < VK_F1 || key > VK_F24))
		return;

	if (!RegisterHotKey (hwnd, WINDOW_UID, modifiers, key))
		_r_show_errormessage (hwnd, L"Could not register hotkey!", NtLastError (), NULL, ET_WINDOWS);
}

// The arrow next to the Clean button.
static VOID _app_window_showareamenu (
	_In_ HWND hwnd,
	_In_ HWND hbutton
)
{
	R_RECTANGLE rectangle;
	WCHAR name[128];
	RECT rect;
	HMENU hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	for (ULONG i = 0; i < AREA_COUNT; i++)
	{
		_app_area_getname (i, name, RTL_NUMBER_OF (name));
		_r_menu_additem (hmenu, IDM_CLEAN_WORKINGSET + i, name);
	}

	if (GetClientRect (hbutton, &rect))
	{
		ClientToScreen (hbutton, (PPOINT)&rect);

		_r_wnd_recttorectangle (&rectangle, &rect);
		_r_wnd_adjustrectangletoworkingarea (&rectangle, hbutton);
		_r_wnd_rectangletorect (&rect, &rectangle);

		_r_menu_popup (hmenu, hwnd, (PPOINT)&rect, TRUE);
	}

	DestroyMenu (hmenu);
}

static VOID _app_window_command (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code
)
{
	WCHAR path[MAX_PATH];
	ULONG min_value, max_value;

	if (notify_code == 0 && ctrl_id >= IDX_LANGUAGE && ctrl_id <= IDX_LANGUAGE + (INT)_r_locale_getcount () + 1)
	{
		_r_locale_apply (GetSubMenu (GetSubMenu (GetMenu (hwnd), MENU_VIEW), MENU_LANGUAGE), ctrl_id, IDX_LANGUAGE);

		return;
	}

	_app_option_getrange (OptionLimitPercent, &min_value, &max_value);

	if (ctrl_id >= IDX_TRAY_POPUP_1 + (INT)min_value && ctrl_id <= IDX_TRAY_POPUP_1 + (INT)max_value)
	{
		_app_option_set (OptionLimitPercent, ctrl_id - IDX_TRAY_POPUP_1);
		_app_option_set (OptionLimitEnabled, TRUE);

		return;
	}

	_app_option_getrange (OptionIntervalMinutes, &min_value, &max_value);

	if (ctrl_id >= IDX_TRAY_POPUP_2 + (INT)min_value && ctrl_id <= IDX_TRAY_POPUP_2 + (INT)max_value)
	{
		_app_option_set (OptionIntervalMinutes, ctrl_id - IDX_TRAY_POPUP_2);
		_app_option_set (OptionIntervalEnabled, TRUE);

		return;
	}

	if (ctrl_id >= IDM_WORKINGSET_CHK && ctrl_id < IDM_WORKINGSET_CHK + AREA_COUNT)
	{
		ULONG bit = app_areas[ctrl_id - IDM_WORKINGSET_CHK].bit;

		_app_window_setarea (hwnd, bit, !(_app_option_get (OptionAreas) & bit));

		return;
	}

	if (ctrl_id >= IDM_CLEAN_WORKINGSET && ctrl_id < IDM_CLEAN_WORKINGSET + AREA_COUNT)
	{
		_app_clean_start (hwnd, CleanArea, app_areas[ctrl_id - IDM_CLEAN_WORKINGSET].bit);

		return;
	}

	switch (ctrl_id)
	{
		case IDM_ALWAYSONTOP_CHK:
		case IDM_USEDARKTHEME:
		case IDM_REDUCTCONFIRMATION_CHK:
		case IDM_LOADONSTARTUP_CHK:
		case IDM_STARTMINIMIZED_CHK:
		case IDM_SKIPUACWARNING_CHK:
		case IDM_CHECKUPDATES_CHK:
		case IDM_SMARTSTANDBY_CHK:
		case IDM_PAGEFILEGUARD_CHK:
		case IDM_CLEARPAGEFILE_CHK:
		case IDM_ENCRYPTPAGEFILE_CHK:
		{
			_app_window_toggle (hwnd, ctrl_id);
			break;
		}

		case IDM_TRAY_DISABLE_1:
		{
			_app_option_set (OptionLimitEnabled, FALSE);
			break;
		}

		case IDM_TRAY_DISABLE_2:
		{
			_app_option_set (OptionIntervalEnabled, FALSE);
			break;
		}

		case IDM_PAGEFILE_REPORT:
		{
			_app_report_show (hwnd);
			break;
		}

		case IDM_SETTINGS:
		case IDM_TRAY_SETTINGS:
		{
			_app_settings_show (hwnd);
			break;
		}

		case IDM_EXIT:
		case IDM_TRAY_EXIT: // the updater of a newer version also sends this, so keep its number
		{
			DestroyWindow (hwnd);
			break;
		}

		case IDCANCEL: // the Esc key
		case IDM_TRAY_SHOW:
		{
			_r_wnd_toggle (hwnd, FALSE);
			break;
		}

		case IDOK: // the Enter key
		case IDC_CLEAN:
		case IDM_TRAY_CLEAN:
		{
			_app_clean_start (hwnd, CleanManual, 0);
			break;
		}

		case IDM_WEBSITE:
		case IDM_TRAY_WEBSITE:
		{
			_r_shell_opendefault (_r_app_getwebsite_url ());
			break;
		}

		case IDM_CHECKUPDATES:
		{
			_r_update_check (hwnd);
			break;
		}

		case IDM_ABOUT:
		case IDM_TRAY_ABOUT:
		{
			_r_show_aboutmessage (hwnd);
			break;
		}

		case IDM_TRAY_TASKMGR:
		{
			// the full path, or a taskmgr.exe in the current folder would run elevated
			_r_str_copy (path, RTL_NUMBER_OF (path), L"");

			if (GetSystemDirectoryW (path, RTL_NUMBER_OF (path)))
			{
				_r_str_append (path, RTL_NUMBER_OF (path), L"\\taskmgr.exe");
				_r_sys_createprocess (path, NULL, NULL, FALSE);
			}

			break;
		}
	}
}

static VOID _app_window_trayevent (
	_In_ HWND hwnd,
	_In_ ULONG event
)
{
	// in the order of the texts IDS_TRAY_ACTION_1 to _3
	static const INT actions[] = {
		IDM_TRAY_SHOW,
		IDM_TRAY_CLEAN,
		IDM_TRAY_TASKMGR,
	};

	switch (event)
	{
		case WM_MOUSEMOVE:
		case NIN_POPUPOPEN:
		{
			_app_tray_hover ();
			break;
		}

		case NIN_KEYSELECT:
		{
			if (GetForegroundWindow () != hwnd)
				_r_wnd_toggle (hwnd, TRUE);

			break;
		}

		case WM_LBUTTONDOWN:
		case WM_MBUTTONDOWN:
		{
			_app_window_command (hwnd, actions[_app_option_get (event == WM_LBUTTONDOWN ? OptionTrayClick : OptionTrayMiddleClick)], 0);
			SetForegroundWindow (hwnd);

			break;
		}

		case WM_CONTEXTMENU:
		{
			_app_tray_showmenu (hwnd);
			break;
		}
	}
}

//
// Window
//

static VOID _app_window_initialize (
	_In_ HWND hwnd
)
{
	_r_app_sethwnd (hwnd); // routine sets it only after this message, and the functions below need it

	_r_ctrl_setbuttonmargins (hwnd, IDC_CLEAN, _r_dc_getwindowdpi (hwnd));

	if (!_r_sys_iselevated ())
		_r_ctrl_setbuttonshield (hwnd, IDC_CLEAN, TRUE);

	_r_listview_setstyle (hwnd, IDC_LISTVIEW, LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER, TRUE);

	_r_listview_addcolumn (hwnd, IDC_LISTVIEW, 1, NULL, 10, LVCFMT_RIGHT);
	_r_listview_addcolumn (hwnd, IDC_LISTVIEW, 2, NULL, 10, LVCFMT_LEFT);

	_app_window_resizecolumns (hwnd);

	for (INT i = 0; i < RTL_NUMBER_OF (group_titles); i++)
		_r_listview_addgroup (hwnd, IDC_LISTVIEW, i, _r_locale_getstring (group_titles[i]), 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);

	for (INT i = 0; i < RTL_NUMBER_OF (row_labels); i++)
		_r_listview_additem (hwnd, IDC_LISTVIEW, i, _r_locale_getstring (row_labels[i]), I_DEFAULT, i / ROWS_PER_GROUP, 0);

	for (INT i = 0; i < RTL_NUMBER_OF (row_labels); i++)
		_r_listview_setitem (hwnd, IDC_LISTVIEW, i, 1, LPSTR_TEXTCALLBACK, I_DEFAULT, I_DEFAULT, I_DEFAULT);

	_app_settings_addpages ();
}

static VOID _app_window_localize (
	_In_ HWND hwnd
)
{
	WCHAR text[256], first[16], second[16];
	LPCWSTR args[] = {first, second};
	HMENU hmenu = GetMenu (hwnd);

	for (ULONG i = 0; i < RTL_NUMBER_OF (menu_titles); i++)
		_r_menu_setitemtext (hmenu, i, TRUE, _r_locale_getstring (menu_titles[i]));

	for (ULONG i = 0; i < RTL_NUMBER_OF (menu_texts); i++)
		_r_menu_setitemtextformat (hmenu, menu_texts[i].id, FALSE, L"%s%s", _r_locale_getstring (menu_texts[i].text_id), menu_texts[i].suffix);

	_r_menu_setitemtextformat (GetSubMenu (hmenu, MENU_VIEW), MENU_LANGUAGE, TRUE, L"%s (Language)", _r_locale_getstring (IDS_LANGUAGE));

	_r_str_fromulong (first, RTL_NUMBER_OF (first), _app_option_get (OptionSmartStandbyMb));
	_r_str_fromulong (second, RTL_NUMBER_OF (second), _app_option_get (OptionSmartFreeMb));
	_app_text_format (text, RTL_NUMBER_OF (text), _r_locale_getstring (IDS_SMARTSTANDBY_CHK), args, 2);
	_r_menu_setitemtext (hmenu, IDM_SMARTSTANDBY_CHK, FALSE, text);

	_r_str_fromulong (first, RTL_NUMBER_OF (first), _app_option_get (OptionGuardPercent));
	_app_text_format (text, RTL_NUMBER_OF (text), _r_locale_getstring (IDS_PAGEFILEGUARD_CHK), args, 1);
	_r_menu_setitemtext (hmenu, IDM_PAGEFILEGUARD_CHK, FALSE, text);

	for (INT i = 0; i < RTL_NUMBER_OF (group_titles); i++)
		_r_listview_setgroup (hwnd, IDC_LISTVIEW, i, _r_locale_getstring (group_titles[i]), 0, 0);

	for (INT i = 0; i < RTL_NUMBER_OF (row_labels); i++)
		_r_listview_setitem (hwnd, IDC_LISTVIEW, i, 0, _r_locale_getstring (row_labels[i]), I_DEFAULT, I_DEFAULT, I_DEFAULT);

	_r_ctrl_setstring (hwnd, IDC_CLEAN, _r_locale_getstring (IDS_CLEAN));

	_r_locale_enum (GetSubMenu (hmenu, MENU_VIEW), MENU_LANGUAGE, IDX_LANGUAGE);

	_app_tray_invalidate ();
}

INT_PTR CALLBACK _app_window_proc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	switch (msg)
	{
		case WM_INITDIALOG:
		{
			_app_window_initialize (hwnd);
			break;
		}

		case WM_DESTROY:
		{
			KillTimer (hwnd, WINDOW_UID);

			_app_tray_destroy ();

			PostQuitMessage (0);

			break;
		}

		case RM_INITIALIZE:
		{
			if (!_r_sys_iselevated ())
			{
				_r_menu_enableitem (GetMenu (hwnd), IDM_SKIPUACWARNING_CHK, FALSE, FALSE);
				_r_menu_enableitem (GetMenu (hwnd), IDM_CLEARPAGEFILE_CHK, FALSE, FALSE);
				_r_menu_enableitem (GetMenu (hwnd), IDM_ENCRYPTPAGEFILE_CHK, FALSE, FALSE);
			}
			else
			{
				_app_pagefile_endswitch ();
			}

			_app_tray_create (hwnd);
			_app_window_refresh ();

			break;
		}

		case RM_INITIALIZE_POST:
		case RM_CONFIG_RESET:
		{
			_app_window_sethotkey (hwnd);
			break;
		}

		case RM_TASKBARCREATED:
		{
			_app_tray_create (hwnd);
			_app_window_refresh ();

			break;
		}

		case RM_LOCALIZE:
		{
			_app_window_localize (hwnd);
			break;
		}

		case WM_DPICHANGED:
		{
			_app_window_resizecolumns (hwnd);
			_r_ctrl_setbuttonmargins (hwnd, IDC_CLEAN, LOWORD (wparam));
			_app_window_refresh ();

			break;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc = BeginPaint (hwnd, &ps);

			if (hdc)
			{
				_r_dc_drawwindow (hdc, hwnd, TRUE);
				EndPaint (hwnd, &ps);
			}

			break;
		}

		case RM_CLEANDONE:
		{
			_app_clean_finish (lparam);
			break;
		}

		case WM_HOTKEY:
		{
			if (wparam == WINDOW_UID)
				_app_clean_start (hwnd, CleanHotkey, 0);

			break;
		}

		case WM_SHOWWINDOW:
		{
			// before the window appears, so it never shows old values
			if (wparam)
				_app_window_update (hwnd, TRUE, FALSE);

			break;
		}

		case WM_SIZE:
		{
			// back from minimized, which counts as hidden
			if (wparam != SIZE_MINIMIZED && _r_wnd_isvisible (hwnd, FALSE))
				_app_window_update (hwnd, TRUE, FALSE);

			break;
		}

		case WM_INITMENUPOPUP:
		{
			_app_window_checkmenu ((HMENU)wparam);
			break;
		}

		case WM_NOTIFY:
		{
			LPNMHDR notify = (LPNMHDR)lparam;

			if (notify->code == BCN_DROPDOWN)
			{
				_app_window_showareamenu (hwnd, notify->hwndFrom);
			}
			else if (notify->code == LVN_GETDISPINFO && notify->idFrom == IDC_LISTVIEW)
			{
				LVITEMW *item = &((NMLVDISPINFOW *)lparam)->item;

				if ((item->mask & LVIF_TEXT) && item->iSubItem == 1 && item->iItem < RowCount)
					item->pszText = rows[item->iItem].text;
			}
			else if (notify->code == NM_CUSTOMDRAW && notify->idFrom == IDC_LISTVIEW)
			{
				LONG_PTR result = _app_window_customdraw ((LPNMLVCUSTOMDRAW)lparam);

				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, result);

				return result;
			}

			break;
		}

		case RM_TRAYICON:
		{
			_app_window_trayevent (hwnd, LOWORD (lparam));
			break;
		}

		case WM_COMMAND:
		{
			_app_window_command (hwnd, LOWORD (wparam), HIWORD (wparam));
			break;
		}
	}

	return FALSE;
}
