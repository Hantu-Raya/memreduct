// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "text.h"

static VOID _app_text_append (
	_Inout_updates_z_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length,
	_Inout_ PULONG_PTR position,
	_In_ LPCWSTR text
)
{
	while (*text && *position + 1 < length)
		buffer[(*position)++] = *text++;
}

VOID _app_text_format (
	_Out_writes_z_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length,
	_In_opt_ LPCWSTR text,
	_In_reads_ (count) const LPCWSTR *args,
	_In_ ULONG count
)
{
	ULONG_PTR position = 0;
	ULONG used = 0;

	if (!length)
		return;

	if (!text)
		text = L"";

	while (*text && position + 1 < length)
	{
		if (text[0] == L'%' && text[1] == L'%')
		{
			buffer[position++] = L'%';
			text += 2;
		}
		else if (text[0] == L'%' && (text[1] == L's' || text[1] == L'u') && used < count)
		{
			_app_text_append (buffer, length, &position, args[used++]);
			text += 2;
		}
		else
		{
			buffer[position++] = *text++;
		}
	}

	while (used < count)
	{
		_app_text_append (buffer, length, &position, L" ");
		_app_text_append (buffer, length, &position, args[used++]);
	}

	buffer[position] = UNICODE_NULL;
}
