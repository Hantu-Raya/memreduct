// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include <exdisp.h> // IShellWindows
#include <shldisp.h> // IShellDispatch2, IShellFolderViewDual
#include <shlguid.h> // SID_STopLevelBrowser

#include "shell.h"

// Ask the running desktop shell to start the program, through the documented path
// desktop folder view -> IShellDispatch2.
static BOOLEAN _app_shell_execute (
	_In_ LPCWSTR path,
	_In_ LPCWSTR directory
)
{
	IShellWindows *shell_windows = NULL;
	IDispatch *desktop_dispatch = NULL;
	IServiceProvider *service_provider = NULL;
	IShellBrowser *shell_browser = NULL;
	IShellView *shell_view = NULL;
	IDispatch *view_dispatch = NULL;
	IShellFolderViewDual *folder_view = NULL;
	IDispatch *app_dispatch = NULL;
	IShellDispatch2 *shell_dispatch = NULL;
	VARIANT var_empty;
	VARIANT var_dir;
	VARIANT var_show;
	BSTR file = NULL;
	LONG hwnd = 0;
	HRESULT status;
	BOOLEAN is_com;

	is_com = SUCCEEDED (CoInitializeEx (NULL, COINIT_APARTMENTTHREADED));

	VariantInit (&var_empty);
	VariantInit (&var_dir);
	VariantInit (&var_show);

	status = CoCreateInstance (&CLSID_ShellWindows, NULL, CLSCTX_LOCAL_SERVER, &IID_IShellWindows, (PVOID_PTR)&shell_windows);

	if (SUCCEEDED (status))
		status = shell_windows->lpVtbl->FindWindowSW (shell_windows, &var_empty, &var_empty, SWC_DESKTOP, &hwnd, SWFO_NEEDDISPATCH, &desktop_dispatch);

	if (SUCCEEDED (status))
		status = desktop_dispatch ? desktop_dispatch->lpVtbl->QueryInterface (desktop_dispatch, &IID_IServiceProvider, (PVOID_PTR)&service_provider) : E_FAIL;

	if (SUCCEEDED (status))
		status = service_provider->lpVtbl->QueryService (service_provider, &SID_STopLevelBrowser, &IID_IShellBrowser, (PVOID_PTR)&shell_browser);

	if (SUCCEEDED (status))
		status = shell_browser->lpVtbl->QueryActiveShellView (shell_browser, &shell_view);

	if (SUCCEEDED (status))
		status = shell_view->lpVtbl->GetItemObject (shell_view, SVGIO_BACKGROUND, &IID_IDispatch, (PVOID_PTR)&view_dispatch);

	if (SUCCEEDED (status))
		status = view_dispatch->lpVtbl->QueryInterface (view_dispatch, &IID_IShellFolderViewDual, (PVOID_PTR)&folder_view);

	if (SUCCEEDED (status))
		status = folder_view->lpVtbl->get_Application (folder_view, &app_dispatch);

	if (SUCCEEDED (status))
		status = app_dispatch->lpVtbl->QueryInterface (app_dispatch, &IID_IShellDispatch2, (PVOID_PTR)&shell_dispatch);

	if (SUCCEEDED (status))
	{
		file = SysAllocString (path);

		var_dir.vt = VT_BSTR;
		var_dir.bstrVal = SysAllocString (directory);

		var_show.vt = VT_I4;
		var_show.lVal = SW_SHOWNORMAL;

		status = (file && var_dir.bstrVal) ? shell_dispatch->lpVtbl->ShellExecute (shell_dispatch, file, var_empty, var_dir, var_empty, var_show) : E_OUTOFMEMORY;
	}

	if (file)
		SysFreeString (file);

	VariantClear (&var_dir);

	if (shell_dispatch)
		shell_dispatch->lpVtbl->Release (shell_dispatch);

	if (app_dispatch)
		app_dispatch->lpVtbl->Release (app_dispatch);

	if (folder_view)
		folder_view->lpVtbl->Release (folder_view);

	if (view_dispatch)
		view_dispatch->lpVtbl->Release (view_dispatch);

	if (shell_view)
		shell_view->lpVtbl->Release (shell_view);

	if (shell_browser)
		shell_browser->lpVtbl->Release (shell_browser);

	if (service_provider)
		service_provider->lpVtbl->Release (service_provider);

	if (desktop_dispatch)
		desktop_dispatch->lpVtbl->Release (desktop_dispatch);

	if (shell_windows)
		shell_windows->lpVtbl->Release (shell_windows);

	if (is_com)
		CoUninitialize ();

	return SUCCEEDED (status);
}

BOOLEAN _app_shell_launch (
	_In_ LPCWSTR path,
	_In_ LPCWSTR directory
)
{
	if (_app_shell_execute (path, directory))
		return TRUE;

	return ((INT_PTR)ShellExecuteW (NULL, NULL, path, NULL, directory, SW_SHOWNORMAL) > 32);
}
