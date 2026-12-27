// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

#define REPORT_TOP_COUNT 12

typedef struct _APP_CONSUMER
{
	ULONG64 bytes;
	ULONG pid;
	WCHAR name[64];
} APP_CONSUMER, *PAPP_CONSUMER;

// Put a process into the list, largest first, if it belongs there. Returns the new count.
ULONG _app_report_insert (
	_Inout_updates_ (REPORT_TOP_COUNT) PAPP_CONSUMER top,
	_In_ ULONG count,
	_In_ const APP_CONSUMER *consumer
);

// Who uses the pagefile: every pagefile, the commit charge, and the processes with the most
// private memory that is not in RAM.
VOID _app_report_show (
	_In_ HWND hwnd
);
