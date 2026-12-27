// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// Fill in a translated text. Translations come from files anyone can edit, so they are never
// used as a printf format: only the %s, %u and %% markers are replaced, in order.
// An argument the text has no marker for is added at the end, so a broken translation still shows it.
VOID _app_text_format (
	_Out_writes_z_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length,
	_In_opt_ LPCWSTR text, // NULL: there is no translation
	_In_reads_ (count) const LPCWSTR *args,
	_In_ ULONG count
);
