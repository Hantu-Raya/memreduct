// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "settings.h"
#include "options.h"
#include "rapp.h"
#include "areas.h"
#include "resource.h"
#include "tray.h"
#include "window.h"

// All pages share these tables. A control that is not on the current page is skipped.

static const struct
{
	INT ctrl_id;
	APP_OPTION option;
} checkboxes[] = {
	{IDC_ALWAYSONTOP_CHK, OptionAlwaysOnTop},
	{IDC_STARTMINIMIZED_CHK, OptionStartMinimized},
	{IDC_REDUCTCONFIRMATION_CHK, OptionConfirmClean},
	{IDC_AUTOREDUCTENABLE_CHK, OptionLimitEnabled},
	{IDC_AUTOREDUCTINTERVALENABLE_CHK, OptionIntervalEnabled},
	{IDC_HOTKEY_CLEAN_CHK, OptionHotkeyEnabled},
	{IDC_TRAYUSETRANSPARENCY_CHK, OptionTrayTransparent},
	{IDC_TRAYSHOWBORDER_CHK, OptionTrayBorder},
	{IDC_TRAYROUNDCORNERS_CHK, OptionTrayRound},
	{IDC_TRAYCHANGEBG_CHK, OptionTrayColorBackground},
	{IDC_TRAYUSEANTIALIASING_CHK, OptionTrayAntialias},
	{IDC_SHOW_CLEAN_RESULT_CHK, OptionShowResult},
	{IDC_NOTIFICATIONSOUND_CHK, OptionSound},
	{IDC_ALLOWSTANDBYLISTCLEANUP_CHK, OptionFreezesAllowed},
	{IDC_LOGRESULTS_CHK, OptionLogResult},
};

// a number box with arrows; the text box in front of the arrows has the id before it
static const struct
{
	INT ctrl_id;
	APP_OPTION option;
} numbers[] = {
	{IDC_AUTOREDUCTVALUE, OptionLimitPercent},
	{IDC_AUTOREDUCTINTERVALVALUE, OptionIntervalMinutes},
	{IDC_TRAYLEVELWARNING, OptionWarningPercent},
	{IDC_TRAYLEVELDANGER, OptionDangerPercent},
};

C_ASSERT (IDC_AUTOREDUCTVALUE_CTRL == IDC_AUTOREDUCTVALUE - 1);
C_ASSERT (IDC_AUTOREDUCTINTERVALVALUE_CTRL == IDC_AUTOREDUCTINTERVALVALUE - 1);
C_ASSERT (IDC_TRAYLEVELWARNING_CTRL == IDC_TRAYLEVELWARNING - 1);
C_ASSERT (IDC_TRAYLEVELDANGER_CTRL == IDC_TRAYLEVELDANGER - 1);

static const struct
{
	INT ctrl_id;
	APP_OPTION option;
} actions[] = {
	{IDC_TRAYACTIONSC, OptionTrayClick},
	{IDC_TRAYACTIONMC, OptionTrayMiddleClick},
};

static const struct
{
	APP_OPTION option;
	ULONG text_id;
} colors[] = {
	{OptionColorText, IDS_COLOR_TEXT_HINT},
	{OptionColorBackground, IDS_COLOR_BACKGROUND_HINT},
	{OptionColorWarning, IDS_COLOR_WARNING_HINT},
	{OptionColorDanger, IDS_COLOR_DANGER_HINT},
};

static const struct
{
	INT ctrl_id;
	ULONG text_id;
} labels[] = {
	{IDC_ALWAYSONTOP_CHK, IDS_ALWAYSONTOP_CHK},
	{IDC_LOADONSTARTUP_CHK, IDS_LOADONSTARTUP_CHK},
	{IDC_STARTMINIMIZED_CHK, IDS_STARTMINIMIZED_CHK},
	{IDC_REDUCTCONFIRMATION_CHK, IDS_REDUCTCONFIRMATION_CHK},
	{IDC_SKIPUACWARNING_CHK, IDS_SKIPUACWARNING_CHK},
	{IDC_CHECKUPDATES_CHK, IDS_CHECKUPDATES_CHK},
	{IDC_LANGUAGE_HINT, IDS_LANGUAGE_HINT},
	{IDC_AUTOREDUCTENABLE_CHK, IDS_AUTOREDUCTENABLE_CHK},
	{IDC_AUTOREDUCTINTERVALENABLE_CHK, IDS_AUTOREDUCTINTERVALENABLE_CHK},
	{IDC_HOTKEY_CLEAN_CHK, IDS_HOTKEY_CLEAN_CHK},
	{IDC_TRAYUSETRANSPARENCY_CHK, IDS_TRAYUSETRANSPARENCY_CHK},
	{IDC_TRAYSHOWBORDER_CHK, IDS_TRAYSHOWBORDER_CHK},
	{IDC_TRAYROUNDCORNERS_CHK, IDS_TRAYROUNDCORNERS_CHK},
	{IDC_TRAYCHANGEBG_CHK, IDS_TRAYCHANGEBG_CHK},
	{IDC_TRAYUSEANTIALIASING_CHK, IDS_TRAYUSEANTIALIASING_CHK},
	{IDC_FONT_HINT, IDS_FONT_HINT},
	{IDC_TRAYLEVELWARNING_HINT, IDS_TRAYLEVELWARNING_HINT},
	{IDC_TRAYLEVELDANGER_HINT, IDS_TRAYLEVELDANGER_HINT},
	{IDC_TRAYACTIONSC_HINT, IDS_TRAYACTIONSC_HINT},
	{IDC_TRAYACTIONMC_HINT, IDS_TRAYACTIONMC_HINT},
	{IDC_SHOW_CLEAN_RESULT_CHK, IDS_SHOW_CLEAN_RESULT_CHK},
	{IDC_NOTIFICATIONSOUND_CHK, IDS_NOTIFICATIONSOUND_CHK},
	{IDC_ALLOWSTANDBYLISTCLEANUP_CHK, IDS_ALLOWSTANDBYLISTCLEANUP_CHK},
	{IDC_LOGRESULTS_CHK, IDS_LOGRESULTS_CHK},
};

// controls that do nothing until the app runs elevated
static const INT elevated_controls[] = {
	IDC_SKIPUACWARNING_CHK,
	IDC_REGIONS,
	IDC_AUTOREDUCTENABLE_CHK,
	IDC_AUTOREDUCTVALUE_CTRL,
	IDC_AUTOREDUCTINTERVALENABLE_CHK,
	IDC_AUTOREDUCTINTERVALVALUE_CTRL,
	IDC_HOTKEY_CLEAN_CHK,
	IDC_HOTKEY_CLEAN,
};

static VOID _app_settings_showfont (
	_In_ HWND hwnd
)
{
	LOGFONT logfont;
	LONG dpi_value = _r_dc_gettaskbardpi ();

	_app_tray_getfont (&logfont, dpi_value);

	_r_ctrl_setstringformat (hwnd, IDC_FONT, L"%s, %" TEXT (PR_LONG) L"px, %" TEXT (PR_LONG), logfont.lfFaceName, _r_dc_fontheighttosize (logfont.lfHeight, dpi_value), logfont.lfWeight);
}

static VOID _app_settings_initareas (
	_In_ HWND hwnd
)
{
	WCHAR name[128];
	ULONG mask = _app_option_get (OptionAreas);

	_r_listview_setstyle (hwnd, IDC_REGIONS, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER, FALSE);

	_r_wnd_setcontext (hwnd, IDC_REGIONS, INVALID_HANDLE_VALUE); // ticking a box below is not a change by the user

	_r_listview_deleteallcolumns (hwnd, IDC_REGIONS);
	_r_listview_deleteallitems (hwnd, IDC_REGIONS);

	_r_listview_addcolumn (hwnd, IDC_REGIONS, 0, NULL, 10, LVCFMT_LEFT);

	for (ULONG i = 0; i < AREA_COUNT; i++)
	{
		_app_area_getname (i, name, RTL_NUMBER_OF (name));

		_r_listview_additem (hwnd, IDC_REGIONS, i, name, I_DEFAULT, I_DEFAULT, app_areas[i].bit);
		_r_listview_setitemcheck (hwnd, IDC_REGIONS, i, !!(mask & app_areas[i].bit));
	}

	_r_listview_setcolumn (hwnd, IDC_REGIONS, 0, NULL, -100);

	_r_wnd_removecontext (hwnd, IDC_REGIONS);
}

static VOID _app_settings_initcolors (
	_In_ HWND hwnd
)
{
	_r_listview_setstyle (hwnd, IDC_COLORS, LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP, FALSE);

	_r_listview_deleteallcolumns (hwnd, IDC_COLORS);
	_r_listview_deleteallitems (hwnd, IDC_COLORS);

	_r_listview_addcolumn (hwnd, IDC_COLORS, 0, NULL, -100, LVCFMT_LEFT);

	for (ULONG i = 0; i < RTL_NUMBER_OF (colors); i++)
		_r_listview_additem (hwnd, IDC_COLORS, i, _r_locale_getstring (colors[i].text_id), I_DEFAULT, I_DEFAULT, _app_option_get (colors[i].option));
}

static VOID _app_settings_initialize (
	_In_ HWND hwnd,
	_In_ INT dialog_id
)
{
	ULONG min_value, max_value;

	for (ULONG i = 0; i < RTL_NUMBER_OF (numbers); i++)
	{
		if (!GetDlgItem (hwnd, numbers[i].ctrl_id))
			continue;

		_app_option_getrange (numbers[i].option, &min_value, &max_value);

		_r_updown_setrange (hwnd, numbers[i].ctrl_id, min_value, max_value);
		_r_updown_setvalue (hwnd, numbers[i].ctrl_id, _app_option_get (numbers[i].option));
	}

	for (ULONG i = 0; i < RTL_NUMBER_OF (checkboxes); i++)
	{
		if (GetDlgItem (hwnd, checkboxes[i].ctrl_id))
			_r_ctrl_checkbutton (hwnd, checkboxes[i].ctrl_id, !!_app_option_get (checkboxes[i].option));
	}

	switch (dialog_id)
	{
		case IDD_SETTINGS_GENERAL:
		{
			_r_ctrl_checkbutton (hwnd, IDC_LOADONSTARTUP_CHK, _r_autorun_isenabled ());
			_r_ctrl_checkbutton (hwnd, IDC_SKIPUACWARNING_CHK, _r_skipuac_isenabled ());
			_r_ctrl_checkbutton (hwnd, IDC_CHECKUPDATES_CHK, _r_update_isenabled (FALSE));

			_r_locale_enum (hwnd, IDC_LANGUAGE, 0);

			break;
		}

		case IDD_SETTINGS_MEMORY:
		{
			_app_settings_initareas (hwnd);

			// a hotkey takes the key away from every program, so a plain letter gets Ctrl added
			_r_wnd_sendmessage (hwnd, IDC_HOTKEY_CLEAN, HKM_SETRULES, HKCOMB_NONE | HKCOMB_S, MAKELPARAM (HOTKEYF_CONTROL, 0));
			_r_hotkey_set (hwnd, IDC_HOTKEY_CLEAN, _app_option_get (OptionHotkey));
			_r_ctrl_enable (hwnd, IDC_HOTKEY_CLEAN, !!_app_option_get (OptionHotkeyEnabled));

			break;
		}

		case IDD_SETTINGS_APPEARANCE:
		{
			_app_settings_showfont (hwnd);
			_app_settings_initcolors (hwnd);

			break;
		}
	}

	if (!_r_sys_iselevated ())
	{
		for (ULONG i = 0; i < RTL_NUMBER_OF (elevated_controls); i++)
			_r_ctrl_enable (hwnd, elevated_controls[i], FALSE);
	}
}

static VOID _app_settings_localize (
	_In_ HWND hwnd,
	_In_ INT dialog_id
)
{
	for (INT i = 0; i <= IDC_TITLE_9 - IDC_TITLE_1; i++)
		_r_ctrl_setstringformat (hwnd, IDC_TITLE_1 + i, (IDC_TITLE_1 + i == IDC_TITLE_2) ? L"%s: (Language)" : L"%s:", _r_locale_getstring (IDS_TITLE_1 + i));

	for (ULONG i = 0; i < RTL_NUMBER_OF (labels); i++)
		_r_ctrl_setstring (hwnd, labels[i].ctrl_id, _r_locale_getstring (labels[i].text_id));

	if (dialog_id == IDD_SETTINGS_APPEARANCE)
	{
		for (ULONG i = 0; i < RTL_NUMBER_OF (colors); i++)
			_r_listview_setitem (hwnd, IDC_COLORS, i, 0, _r_locale_getstring (colors[i].text_id), I_DEFAULT, I_DEFAULT, I_DEFAULT);
	}
	else if (dialog_id == IDD_SETTINGS_TRAY)
	{
		for (ULONG i = 0; i < RTL_NUMBER_OF (actions); i++)
		{
			_r_combobox_clear (hwnd, actions[i].ctrl_id);

			for (INT j = 0; j < 3; j++)
				_r_combobox_insertitem (hwnd, actions[i].ctrl_id, j, _r_locale_getstring (IDS_TRAY_ACTION_1 + j), j);

			_r_combobox_setcurrentitembylparam (hwnd, actions[i].ctrl_id, _app_option_get (actions[i].option));
		}
	}
}

static LONG_PTR _app_settings_customdraw (
	_In_ LPNMLVCUSTOMDRAW draw
)
{
	COLORREF color;

	if (draw->nmcd.hdr.idFrom != IDC_COLORS)
		return CDRF_DODEFAULT;

	if (draw->nmcd.dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYITEMDRAW;

	if (draw->nmcd.dwDrawStage != CDDS_ITEMPREPAINT)
		return CDRF_DODEFAULT;

	color = (COLORREF)draw->nmcd.lItemlParam;

	draw->clrText = _r_dc_getcolorbrightness (color);
	draw->clrTextBk = color;

	_r_dc_fillrect (draw->nmcd.hdc, &draw->nmcd.rc, color);

	return CDRF_NEWFONT;
}

static VOID _app_settings_choosecolor (
	_In_ HWND hwnd,
	_In_ INT item_id
)
{
	CHOOSECOLOR dialog = {0};
	COLORREF palette[16] = {0};

	if (item_id < 0 || item_id >= RTL_NUMBER_OF (colors))
		return;

	for (ULONG i = 0; i < RTL_NUMBER_OF (colors); i++)
		palette[i] = _app_option_parse (colors[i].option, NULL); // the default

	dialog.lStructSize = sizeof (dialog);
	dialog.Flags = CC_RGBINIT | CC_FULLOPEN;
	dialog.hwndOwner = hwnd;
	dialog.lpCustColors = palette;
	dialog.rgbResult = _app_option_get (colors[item_id].option);

	if (!ChooseColorW (&dialog))
		return;

	_app_option_set (colors[item_id].option, dialog.rgbResult);

	_r_listview_setitem (hwnd, IDC_COLORS, item_id, 0, NULL, I_DEFAULT, I_DEFAULT, dialog.rgbResult);
	_r_listview_redraw (hwnd, IDC_COLORS);

	_app_window_refresh ();
}

static VOID _app_settings_choosefont (
	_In_ HWND hwnd
)
{
	CHOOSEFONT dialog = {0};
	LOGFONT logfont;
	LONG dpi_value = _r_dc_gettaskbardpi ();

	_app_tray_getfont (&logfont, dpi_value);

	dialog.lStructSize = sizeof (dialog);
	dialog.hwndOwner = hwnd;
	dialog.Flags = CF_INITTOLOGFONTSTRUCT | CF_FORCEFONTEXIST | CF_SCREENFONTS;
	dialog.lpLogFont = &logfont;

	if (!ChooseFontW (&dialog))
		return;

	_r_config_setfont (L"TrayFont", &logfont, dpi_value);

	_app_settings_showfont (hwnd);
	_app_window_refresh ();
}

static VOID _app_settings_checkarea (
	_In_ HWND hwnd,
	_In_ LPNMLISTVIEW item
)
{
	ULONG state = item->uNewState & LVIS_STATEIMAGEMASK;
	BOOLEAN is_checked = (state == INDEXTOSTATEIMAGEMASK (2));

	// 0: something other than the tick changed
	if (!state || !(item->uChanged & LVIF_STATE) || _r_wnd_getcontext (hwnd, IDC_REGIONS))
		return;

	if (_app_window_setarea (hwnd, (ULONG)item->lParam, is_checked))
		return;

	_r_wnd_setcontext (hwnd, IDC_REGIONS, INVALID_HANDLE_VALUE);
	_r_listview_setitemcheck (hwnd, IDC_REGIONS, item->iItem, !is_checked);
	_r_wnd_removecontext (hwnd, IDC_REGIONS);
}

static VOID _app_settings_setnumber (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	for (ULONG i = 0; i < RTL_NUMBER_OF (numbers); i++)
	{
		if (numbers[i].ctrl_id != ctrl_id)
			continue;

		_app_option_set (numbers[i].option, _r_updown_getvalue (hwnd, ctrl_id));
		_app_window_refresh ();
	}
}

static VOID _app_settings_command (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code
)
{
	BOOLEAN is_checked = _r_ctrl_isbuttonchecked (hwnd, ctrl_id);

	for (ULONG i = 0; i < RTL_NUMBER_OF (checkboxes); i++)
	{
		if (checkboxes[i].ctrl_id == ctrl_id)
			_app_option_set (checkboxes[i].option, is_checked);
	}

	for (ULONG i = 0; i < RTL_NUMBER_OF (actions); i++)
	{
		if (actions[i].ctrl_id == ctrl_id && notify_code == CBN_SELCHANGE)
			_app_option_set (actions[i].option, _r_combobox_getcurrentitem (hwnd, ctrl_id));
	}

	switch (ctrl_id)
	{
		case IDC_ALWAYSONTOP_CHK:
		{
			_r_wnd_top (_r_app_gethwnd (), is_checked);
			break;
		}

		case IDC_LOADONSTARTUP_CHK:
		{
			_r_autorun_enable (hwnd, is_checked);
			_r_ctrl_checkbutton (hwnd, ctrl_id, _r_autorun_isenabled ());

			break;
		}

		case IDC_SKIPUACWARNING_CHK:
		{
			_r_skipuac_enable (hwnd, is_checked);
			_r_ctrl_checkbutton (hwnd, ctrl_id, _r_skipuac_isenabled ());

			break;
		}

		case IDC_CHECKUPDATES_CHK:
		{
			_r_update_enable (is_checked);
			break;
		}

		case IDC_LANGUAGE:
		{
			if (notify_code == CBN_SELCHANGE)
				_r_locale_apply (hwnd, ctrl_id, 0);

			break;
		}

		case IDC_AUTOREDUCTVALUE_CTRL:
		case IDC_AUTOREDUCTINTERVALVALUE_CTRL:
		case IDC_TRAYLEVELWARNING_CTRL:
		case IDC_TRAYLEVELDANGER_CTRL:
		{
			if (notify_code == EN_CHANGE)
				_app_settings_setnumber (hwnd, ctrl_id + 1);

			break;
		}

		case IDC_HOTKEY_CLEAN_CHK:
		{
			_r_ctrl_enable (hwnd, IDC_HOTKEY_CLEAN, is_checked);
			_app_window_sethotkey (_r_app_gethwnd ());

			break;
		}

		case IDC_HOTKEY_CLEAN:
		{
			if (notify_code == EN_CHANGE && _app_option_get (OptionHotkeyEnabled))
			{
				_app_option_set (OptionHotkey, _r_hotkey_get (hwnd, ctrl_id));
				_app_window_sethotkey (_r_app_gethwnd ());
			}

			break;
		}

		case IDC_TRAYUSETRANSPARENCY_CHK:
		case IDC_TRAYSHOWBORDER_CHK:
		case IDC_TRAYROUNDCORNERS_CHK:
		case IDC_TRAYCHANGEBG_CHK:
		case IDC_TRAYUSEANTIALIASING_CHK:
		{
			_app_window_refresh ();
			break;
		}

		case IDC_FONT:
		{
			_app_settings_choosefont (hwnd);
			break;
		}
	}
}

static INT_PTR CALLBACK _app_settings_proc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	LPNMHDR notify;
	LONG_PTR result;

	switch (msg)
	{
		case RM_INITIALIZE:
		{
			_app_settings_initialize (hwnd, (INT)wparam);
			break;
		}

		case RM_LOCALIZE:
		{
			_app_settings_localize (hwnd, (INT)wparam);
			break;
		}

		case WM_VSCROLL: // the arrows of a number box
		{
			_app_settings_setnumber (hwnd, GetDlgCtrlID ((HWND)lparam));
			break;
		}

		case WM_COMMAND:
		{
			_app_settings_command (hwnd, LOWORD (wparam), HIWORD (wparam));
			break;
		}

		case WM_NOTIFY:
		{
			notify = (LPNMHDR)lparam;

			if (notify->code == NM_CUSTOMDRAW)
			{
				result = _app_settings_customdraw ((LPNMLVCUSTOMDRAW)lparam);

				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, result);

				return result;
			}

			if (notify->code == NM_DBLCLK && notify->idFrom == IDC_COLORS)
				_app_settings_choosecolor (hwnd, ((LPNMITEMACTIVATE)lparam)->iItem);
			else if (notify->code == LVN_ITEMCHANGED && notify->idFrom == IDC_REGIONS)
				_app_settings_checkarea (hwnd, (LPNMLISTVIEW)lparam);

			break;
		}
	}

	return FALSE;
}

VOID _app_settings_addpages ()
{
	_r_settings_addpage (IDD_SETTINGS_GENERAL, IDS_SETTINGS_GENERAL);
	_r_settings_addpage (IDD_SETTINGS_MEMORY, IDS_SETTINGS_MEMORY);
	_r_settings_addpage (IDD_SETTINGS_APPEARANCE, IDS_SETTINGS_APPEARANCE);
	_r_settings_addpage (IDD_SETTINGS_TRAY, IDS_SETTINGS_TRAY);
	_r_settings_addpage (IDD_SETTINGS_ADVANCED, IDS_TITLE_ADVANCED);
}

VOID _app_settings_show (
	_In_ HWND hwnd
)
{
	_r_settings_createwindow (hwnd, &_app_settings_proc, 0);
}
