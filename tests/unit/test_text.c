#include "test.h"

#include "../../src/options.h"
#include "../../src/process.h"
#include "../../src/areas.h"
#include "../../src/resource.h"
#include "../../src/text.h"

static VOID random_text (
	LPWSTR buffer,
	ULONG length
)
{
	static const WCHAR letters[] = L"%%%%sudn 09azAZ-";
	ULONG count = (ULONG)test_range (0, length - 1);

	for (ULONG i = 0; i < count; i++)
		buffer[i] = letters[test_random () % (RTL_NUMBER_OF (letters) - 1)];

	buffer[count] = UNICODE_NULL;
}

// any text as a translation: it ends inside the buffer, and every argument is shown when there is room
static VOID format_is_safe ()
{
	WCHAR text[64], buffer[256 + 1], tiny[16 + 1];
	LPCWSTR args[] = {L"<ONE>", L"<TWO>"};
	ULONG length = (ULONG)test_range (0, 16);

	random_text (text, RTL_NUMBER_OF (text));

	buffer[256] = 0xBEEF;
	_app_text_format (buffer, 256, text, args, 2);

	CHECK (buffer[256] == 0xBEEF && wcslen (buffer) < 256, L"%s", text);
	CHECK (wcsstr (buffer, L"<ONE>") && wcsstr (buffer, L"<TWO>"), L"%s -> %s", text, buffer);

	for (ULONG i = 0; i < RTL_NUMBER_OF (tiny); i++)
		tiny[i] = 0xBEEF;

	_app_text_format (tiny, length, text, args, 2);

	CHECK (tiny[length] == 0xBEEF, L"length %u", length);
	CHECK (!length || wcsnlen (tiny, length) < length, L"length %u", length);
}

static VOID option_is_valid ()
{
	WCHAR text[32];
	APP_OPTION option = (APP_OPTION)test_range (0, OptionCount - 1);
	ULONG min_value, max_value, value, expected;
	ULONG64 number;

	_app_option_getrange (option, &min_value, &max_value);

	// anything a user could type into the ini file
	random_text (text, RTL_NUMBER_OF (text));
	value = _app_option_parse (option, text);

	CHECK (value >= min_value && value <= max_value, L"option %u, %s -> %u", option, text, value);

	expected = _app_option_parse (option, NULL);

	CHECK (expected >= min_value && expected <= max_value, L"default of option %u", option);
	CHECK (_app_option_parse (option, L"90%") == expected && _app_option_parse (option, L"-1") == expected && _app_option_parse (option, L"abc") == expected, L"option %u", option);

	if (option == OptionAreas)
	{
		CHECK (_app_option_parse (option, L"256") == 0 && _app_option_parse (option, L"257") == 1, L"%u", _app_option_parse (option, L"256"));
		return;
	}

	// a number is kept, or moved to the nearest allowed one
	number = test_edgy ();
	_ui64tow_s (number, text, RTL_NUMBER_OF (text), 10);
	value = _app_option_parse (option, text);

	CHECK (value == (ULONG)min (max (number, min_value), max_value), L"option %u, %s -> %u", option, text, value);
}

// through the real ini file next to tests.exe
static VOID option_is_stored ()
{
	APP_OPTION option = (APP_OPTION)test_range (0, OptionCount - 1);
	ULONG min_value, max_value, value;

	_app_option_getrange (option, &min_value, &max_value);

	value = (ULONG)test_range (min_value, max_value);
	_app_option_set (option, value);

	CHECK (_app_option_get (option) == value, L"option %u: %u", option, value);
}

static VOID exclusion_rules ()
{
	static const LPCWSTR names[] = {L"game.exe", L"obs64.exe", L"a.exe", L"System Idle Process", L"no-extension"};
	static const LPCWSTR separators[] = {L";", L",", L"; ", L" ,\t", L";;"};
	WCHAR list[256] = {0}, item[64];
	UNICODE_STRING name;
	BOOLEAN is_listed[RTL_NUMBER_OF (names)] = {0};
	LPWSTR dot;

	for (ULONG i = 0; i < 4; i++)
	{
		ULONG index = (ULONG)(test_random () % RTL_NUMBER_OF (names));

		wcscpy_s (item, RTL_NUMBER_OF (item), names[index]);

		if (test_random () % 2)
			_wcsupr_s (item, RTL_NUMBER_OF (item));

		if ((dot = wcsrchr (item, L'.')) != NULL && test_random () % 2)
			*dot = UNICODE_NULL;

		if (test_random () % 2)
			continue;

		wcscat_s (list, RTL_NUMBER_OF (list), item);
		wcscat_s (list, RTL_NUMBER_OF (list), separators[test_random () % RTL_NUMBER_OF (separators)]);
		is_listed[index] = TRUE;
	}

	for (ULONG i = 0; i < RTL_NUMBER_OF (names); i++)
	{
		RtlInitUnicodeString (&name, names[i]);

		CHECK (_app_process_isexcluded (list, &name) == is_listed[i], L"%s in \"%s\"", names[i], list);
	}
}

static VOID area_table ()
{
	ULONG mask = 0;

	for (ULONG i = 0; i < AREA_COUNT; i++)
	{
		CHECK (app_areas[i].bit && !(app_areas[i].bit & (app_areas[i].bit - 1)) && !(mask & app_areas[i].bit), L"row %u", i);

		mask |= app_areas[i].bit;
	}

	CHECK (mask == REDUCT_MASK_ALL, L"%u", mask);
	CHECK (REDUCT_MASK_DEFAULT == 0xE7, L"%u", REDUCT_MASK_DEFAULT); // in users' ini files since 3.4
}

static VOID translations_keep_markers ()
{
	LPCWSTR language = test_language ();
	LPCWSTR smart = _r_locale_getstring (IDS_SMARTSTANDBY_CHK), first = wcsstr (smart, L"%u");

	CHECK (wcsstr (_r_locale_getstring (IDS_STATUS_CLEANED), L"%s") != NULL, L"%s", language);
	CHECK (first && wcsstr (first + 1, L"%u"), L"%s", language);
	CHECK (wcsstr (_r_locale_getstring (IDS_PAGEFILEGUARD_CHK), L"%u") != NULL, L"%s", language);
}

const TEST text_tests[] = {
	{L"N11 N12", L"any translation is safe and shows every value", format_is_safe, 200000},
	{L"N11", L"every translation has a place for its values", translations_keep_markers, 1000},
	{L"N14", L"any text in the ini file gives a valid setting", option_is_valid, 200000},
	{L"", L"a setting that was saved is read back", option_is_stored, 300},
	{L"N08", L"the exclusion list matches names with and without .exe", exclusion_rules, 50000},
	{L"", L"every region has its own bit", area_table, 1},
	{0},
};
