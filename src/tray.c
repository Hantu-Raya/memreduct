// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "tray.h"
#include "options.h"
#include "policy.h"
#include "rapp.h"
#include "areas.h"
#include "resource.h"

// Windows ties this id to the exe's path, see _app_tray_add
DEFINE_GUID (GUID_TrayIcon, 0xAE9053F0, 0x8D59, 0x4803, 0x9A, 0xBB, 0x74, 0xAF, 0xE6, 0x6B, 0x5F, 0xD2);

#define TRAY_UID 1337
#define TRAY_HOVER_TIME 2000 // milliseconds; the taskbar repeats the message while the pointer moves
#define TRAY_RETRY_TIME 10000 // milliseconds
#define TRAY_IDLE_TIME 10000 // milliseconds without a key or mouse movement

// positions of the submenus in the IDM_TRAY menu
#define TRAY_MENU_AREAS 4
#define TRAY_MENU_LIMIT 5
#define TRAY_MENU_INTERVAL 6

static struct
{
	HWND hwnd;
	HICON hicon;
	APP_TRAY_STATE state;
	ULONG64 hovered; // when the taskbar last reported the pointer
	ULONG64 text_sent;
	ULONG64 added; // when adding the icon was last tried
	ULONG taskbar_pid; // of a taskbar replacement that does not report the pointer, otherwise 0
	BOOLEAN is_added;
	BOOLEAN is_guid;
} tray = {0};

VOID _app_tray_getfont (
	_Out_ PLOGFONT logfont,
	_In_ LONG dpi_value
)
{
	RtlZeroMemory (logfont, sizeof (LOGFONT));

	_r_str_copy (logfont->lfFaceName, LF_FACESIZE, L"Lucida Console");

	logfont->lfHeight = _r_dc_fontsizetoheight (8, dpi_value);
	logfont->lfWeight = FW_NORMAL;

	_r_config_getfont (L"TrayFont", logfont, dpi_value);

	logfont->lfCharSet = DEFAULT_CHARSET;
	logfont->lfQuality = _app_option_get (OptionTrayAntialias) ? CLEARTYPE_QUALITY : NONANTIALIASED_QUALITY;
}

// One layer of the icon: a filled shape with the number on it.
static VOID _app_tray_drawlayer (
	_In_ HDC hdc,
	_In_ HBITMAP hbitmap,
	_In_ PR_STRINGREF text,
	_In_ PRECT rect,
	_In_ COLORREF background,
	_In_ COLORREF border,
	_In_ COLORREF fill,
	_In_ COLORREF text_color
)
{
	HGDIOBJ prev_bitmap = SelectObject (hdc, hbitmap);

	SelectObject (hdc, GetStockObject (DC_BRUSH));
	SelectObject (hdc, GetStockObject (DC_PEN));

	SetBkMode (hdc, TRANSPARENT);
	SetDCPenColor (hdc, border);
	SetDCBrushColor (hdc, fill);

	_r_dc_fillrect (hdc, rect, background);

	if (_app_option_get (OptionTrayRound))
		RoundRect (hdc, rect->left, rect->top, rect->right, rect->bottom, rect->right - 2, rect->right / 2);
	else
		Rectangle (hdc, rect->left, rect->top, rect->right, rect->bottom);

	_r_dc_drawtext (NULL, hdc, text, rect, 0, 0, DT_VCENTER | DT_CENTER | DT_SINGLELINE | DT_NOCLIP | DT_NOPREFIX, text_color);

	SelectObject (hdc, prev_bitmap);
}

static HICON _app_tray_drawicon (
	_In_ ULONG percent,
	_In_ APP_LEVEL level
)
{
	const COLORREF white = RGB (0xFF, 0xFF, 0xFF);
	const COLORREF black = RGB (0x00, 0x00, 0x00);
	COLORREF background = _app_option_get (OptionColorBackground);
	COLORREF text_color = _app_option_get (OptionColorText);
	BOOLEAN is_transparent = !!_app_option_get (OptionTrayTransparent);
	BOOLEAN is_border = !!_app_option_get (OptionTrayBorder);
	LONG dpi_value = _r_dc_gettaskbardpi ();
	LOGFONT logfont;
	ICONINFO icon = {0};
	R_STRINGREF text;
	WCHAR number[8];
	HGDIOBJ prev_font;
	HICON hicon;
	HFONT hfont;
	PVOID bits;
	RECT rect;
	HDC hdc;

	if (level != LevelNormal)
	{
		COLORREF color = _app_option_get (level == LevelDanger ? OptionColorDanger : OptionColorWarning);

		if (_app_option_get (OptionTrayColorBackground))
		{
			background = color;
			is_transparent = FALSE;
		}
		else
		{
			text_color = color;
		}
	}

	hdc = CreateCompatibleDC (NULL);

	if (!hdc)
		return NULL;

	SetRect (&rect, 0, 0, _r_dc_getsystemmetrics (SM_CXSMICON, dpi_value), _r_dc_getsystemmetrics (SM_CYSMICON, dpi_value));

	_app_tray_getfont (&logfont, dpi_value);

	hfont = CreateFontIndirectW (&logfont);
	prev_font = SelectObject (hdc, hfont);

	_r_str_fromulong (number, RTL_NUMBER_OF (number), percent);
	_r_obj_initializestringref (&text, number);

	icon.fIcon = TRUE;
	icon.hbmColor = _r_dc_createbitmap (hdc, rect.right, rect.bottom, &bits);
	icon.hbmMask = CreateBitmap (rect.right, rect.bottom, 1, 1, NULL); // black is drawn, white is see-through

	_app_tray_drawlayer (hdc, icon.hbmColor, &text, &rect, background, is_border ? text_color : background, is_transparent ? text_color : background, text_color);
	_app_tray_drawlayer (hdc, icon.hbmMask, &text, &rect, white, is_border ? black : white, is_transparent ? white : black, black);

	hicon = CreateIconIndirect (&icon);

	DeleteObject (icon.hbmColor);
	DeleteObject (icon.hbmMask);

	SelectObject (hdc, prev_font);
	DeleteObject (hfont);
	DeleteDC (hdc);

	return hicon;
}

static BOOLEAN _app_tray_send (
	_In_ ULONG message,
	_Inout_ PNOTIFYICONDATAW data
)
{
	data->cbSize = sizeof (NOTIFYICONDATAW);
	data->hWnd = tray.hwnd;
	data->uID = TRAY_UID;

	if (tray.is_guid)
	{
		data->uFlags |= NIF_GUID;
		data->guidItem = GUID_TrayIcon;
	}

	return !!Shell_NotifyIconW (message, data);
}

static VOID _app_tray_settext (
	_Inout_ PNOTIFYICONDATAW data
)
{
	APP_MEMORY memory;

	_app_memory_query (&memory, MEMORY_CACHE | MEMORY_PAGEFILES);

	data->uFlags |= NIF_TIP | NIF_SHOWTIP;

	_r_str_printf (
		data->szTip,
		RTL_NUMBER_OF (data->szTip),
		L"%s: %.3f%%\r\n%s: %.3f%%\r\n%s: %.3f%%\r\n%s: %.3f%%",
		_r_locale_getstring (IDS_GROUP_1),
		memory.physical.percent,
		_r_locale_getstring (IDS_GROUP_2),
		memory.pagefile.percent,
		_r_locale_getstring (IDS_GROUP_COMMIT),
		memory.commit.percent,
		_r_locale_getstring (IDS_GROUP_3),
		memory.cache.percent
	);
}

// Windows refuses the id when the same exe was used from another folder before, for example a
// portable copy that was moved. Then the icon is added without the id.
static VOID _app_tray_add ()
{
	NOTIFYICONDATAW data = {0};

	tray.added = GetTickCount64 ();

	for (ULONG attempt = 0; attempt < 2 && !tray.is_added; attempt++)
	{
		tray.is_guid = (attempt == 0);

		RtlZeroMemory (&data, sizeof (data));
		_app_tray_send (NIM_DELETE, &data); // left behind by a copy that was killed

		RtlZeroMemory (&data, sizeof (data));

		data.uFlags = NIF_MESSAGE | NIF_ICON;
		data.uCallbackMessage = RM_TRAYICON;
		data.hIcon = tray.hicon;

		_app_tray_settext (&data);

		tray.is_added = _app_tray_send (NIM_ADD, &data);
	}

	if (tray.is_added)
	{
		data.uVersion = NOTIFYICON_VERSION_4;
		_app_tray_send (NIM_SETVERSION, &data);
	}
}

VOID _app_tray_create (
	_In_ HWND hwnd
)
{
	HWND htaskbar = FindWindowW (L"Shell_TrayWnd", NULL);
	ULONG taskbar_pid = 0, shell_pid = 0;

	GetWindowThreadProcessId (htaskbar, &taskbar_pid);
	GetWindowThreadProcessId (GetShellWindow (), &shell_pid);

	tray.hwnd = hwnd;
	tray.taskbar_pid = (taskbar_pid != shell_pid) ? taskbar_pid : 0;
	tray.is_added = FALSE;
	tray.added = 0;

	_app_tray_invalidate ();
}

VOID _app_tray_destroy ()
{
	NOTIFYICONDATAW data = {0};

	_app_tray_send (NIM_DELETE, &data);

	if (tray.hicon)
		DestroyIcon (tray.hicon);

	RtlZeroMemory (&tray, sizeof (tray));
}

VOID _app_tray_invalidate ()
{
	tray.state.is_valid = FALSE;
}

VOID _app_tray_hover ()
{
	APP_MEMORY memory;

	tray.hovered = GetTickCount64 ();

	// at once, so the text is new when Windows shows it
	if (tray.hovered - tray.text_sent >= 1000)
	{
		_app_memory_query (&memory, 0);
		_app_tray_update (&memory);
	}
}

// Explorer sends a message while the pointer is on the icon. Taskbar replacements may not, so
// there every place on the taskbar counts.
static BOOLEAN _app_tray_iswatched (
	_In_ ULONG64 ticks
)
{
	LASTINPUTINFO input = {sizeof (input)};
	POINT point;
	ULONG pid = 0;

	if (tray.hovered && ticks - tray.hovered < TRAY_HOVER_TIME)
		return TRUE;

	if (!tray.taskbar_pid || !GetCursorPos (&point))
		return FALSE;

	// the pointer can lie on the taskbar all day while nobody is there
	if (GetLastInputInfo (&input) && (ULONG)ticks - input.dwTime >= TRAY_IDLE_TIME)
		return FALSE;

	GetWindowThreadProcessId (WindowFromPoint (point), &pid);

	return (pid == tray.taskbar_pid);
}

VOID _app_tray_update (
	_In_ const APP_MEMORY *memory
)
{
	NOTIFYICONDATAW data = {0};
	ULONG64 ticks = GetTickCount64 ();
	APP_TRAY_UPDATE update;
	HICON hicon = NULL;

	if (!tray.hwnd)
		return;

	update = _app_policy_gettrayupdate (
		&tray.state,
		memory->physical.percent,
		_app_option_get (OptionWarningPercent),
		_app_option_get (OptionDangerPercent),
		_app_tray_iswatched (ticks),
		ticks
	);

	if (update == TrayIcon)
	{
		hicon = tray.hicon;
		tray.hicon = _app_tray_drawicon (tray.state.percent, tray.state.level);
	}

	if (!tray.is_added)
	{
		// the taskbar may not be there yet, right after signing in
		if (!tray.added || ticks - tray.added >= TRAY_RETRY_TIME)
			_app_tray_add ();
	}
	else if (update != TrayKeep)
	{
		if (update == TrayIcon)
		{
			data.uFlags = NIF_ICON;
			data.hIcon = tray.hicon;
		}

		_app_tray_settext (&data);

		tray.is_added = _app_tray_send (NIM_MODIFY, &data);
		tray.text_sent = ticks;
	}

	if (hicon)
		DestroyIcon (hicon);
}

BOOLEAN _app_tray_notify (
	_In_ LPCWSTR text
)
{
	NOTIFYICONDATAW data = {0};

	if (!tray.is_added)
		return FALSE;

	data.uFlags = NIF_INFO | NIF_REALTIME;
	data.dwInfoFlags = NIIF_WARNING;

	if (!_app_option_get (OptionSound))
		data.dwInfoFlags |= NIIF_NOSOUND;

	_r_str_copy (data.szInfoTitle, RTL_NUMBER_OF (data.szInfoTitle), _r_app_getname ());
	_r_str_copy (data.szInfo, RTL_NUMBER_OF (data.szInfo), text);

	return _app_tray_send (NIM_MODIFY, &data);
}

ULONG _app_tray_getmenuvalues (
	_Out_writes_ (TRAY_MENU_VALUES) PULONG values,
	_In_ ULONG current,
	_In_ ULONG max_value
)
{
	ULONG count = 0;

	for (ULONG value = 1; value <= max_value && count < TRAY_MENU_VALUES; value++)
	{
		if ((value % 10 == 0 && value <= 80) || (value + 2 >= current && value <= current + 2))
			values[count++] = value;
	}

	return count;
}

// The menu id of a value is first_id + value, see WM_COMMAND in window.c.
static VOID _app_tray_addmenuvalues (
	_In_ HMENU hmenu,
	_In_ ULONG first_id,
	_In_ LPCWSTR format,
	_In_ APP_OPTION enabled_option,
	_In_ APP_OPTION value_option
)
{
	ULONG values[TRAY_MENU_VALUES];
	WCHAR text[32];
	ULONG current = _app_option_get (value_option);
	ULONG min_value, max_value, count;

	_app_option_getrange (value_option, &min_value, &max_value);

	_r_menu_setitemtext (hmenu, 0, TRUE, _r_locale_getstring (IDS_TRAY_DISABLE));

	count = _app_tray_getmenuvalues (values, current, max_value);

	for (ULONG i = 0; i < count; i++)
	{
		_r_str_printf (text, RTL_NUMBER_OF (text), format, values[i]);
		_r_menu_additem (hmenu, first_id + values[i], text);

		if (!_r_sys_iselevated ())
			_r_menu_enableitem (hmenu, first_id + values[i], FALSE, FALSE);
	}

	if (_app_option_get (enabled_option))
		CheckMenuRadioItem (hmenu, first_id + current, first_id + current, first_id + current, MF_BYCOMMAND);
	else
		CheckMenuRadioItem (hmenu, 0, 0, 0, MF_BYPOSITION);
}

VOID _app_tray_showmenu (
	_In_ HWND hwnd
)
{
	static const struct
	{
		ULONG id;
		ULONG text_id;
		LPCWSTR suffix;
	} items[] = {
		{IDM_TRAY_SHOW, IDS_TRAY_SHOW, L""},
		{IDM_TRAY_CLEAN, IDS_CLEAN, L"..."},
		{IDM_TRAY_SETTINGS, IDS_SETTINGS, L"..."},
		{IDM_TRAY_WEBSITE, IDS_WEBSITE, L""},
		{IDM_TRAY_ABOUT, IDS_ABOUT, L""},
		{IDM_TRAY_EXIT, IDS_EXIT, L""},
	};

	WCHAR name[128];
	HMENU hmenu, hsubmenu, hareas;
	ULONG mask = _app_option_get (OptionAreas);

	hmenu = LoadMenuW (_r_sys_getimagebase (), MAKEINTRESOURCEW (IDM_TRAY));

	if (!hmenu)
		return;

	hsubmenu = GetSubMenu (hmenu, 0);
	hareas = GetSubMenu (hsubmenu, TRAY_MENU_AREAS);

	for (ULONG i = 0; i < RTL_NUMBER_OF (items); i++)
		_r_menu_setitemtextformat (hsubmenu, items[i].id, FALSE, L"%s%s", _r_locale_getstring (items[i].text_id), items[i].suffix);

	_r_menu_setitemtext (hsubmenu, TRAY_MENU_AREAS, TRUE, _r_locale_getstring (IDS_TRAY_POPUP_1));
	_r_menu_setitemtext (hsubmenu, TRAY_MENU_LIMIT, TRUE, _r_locale_getstring (IDS_TRAY_POPUP_2));
	_r_menu_setitemtext (hsubmenu, TRAY_MENU_INTERVAL, TRUE, _r_locale_getstring (IDS_TRAY_POPUP_3));

	for (ULONG i = 0; i < AREA_COUNT; i++)
	{
		_app_area_getname (i, name, RTL_NUMBER_OF (name));

		_r_menu_setitemtext (hareas, IDM_WORKINGSET_CHK + i, FALSE, name);
		_r_menu_checkitem (hareas, IDM_WORKINGSET_CHK + i, 0, MF_BYCOMMAND, !!(mask & app_areas[i].bit));

		if (!_r_sys_iselevated ())
			_r_menu_enableitem (hareas, IDM_WORKINGSET_CHK + i, FALSE, FALSE);
	}

	_app_tray_addmenuvalues (GetSubMenu (hsubmenu, TRAY_MENU_LIMIT), IDX_TRAY_POPUP_1, L"%" TEXT (PR_ULONG) L"%%", OptionLimitEnabled, OptionLimitPercent);
	_app_tray_addmenuvalues (GetSubMenu (hsubmenu, TRAY_MENU_INTERVAL), IDX_TRAY_POPUP_2, L"%" TEXT (PR_ULONG) L" min.", OptionIntervalEnabled, OptionIntervalMinutes);

	SetForegroundWindow (hwnd); // or the menu stays open when the user clicks elsewhere

	_r_menu_popup (hsubmenu, hwnd, NULL, TRUE);

	DestroyMenu (hmenu);
}
