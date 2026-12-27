// tests.exe [seed] [part of a rule's name]

#include "test.h"

#include "rapp.h"

ULONG64 test_seed;
ULONG test_failures;

static ULONG64 random_state;

ULONG64 test_random ()
{
	// splitmix64
	ULONG64 value = (random_state += 0x9E3779B97F4A7C15);

	value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9;
	value = (value ^ (value >> 27)) * 0x94D049BB133111EB;

	return value ^ (value >> 31);
}

LPCWSTR test_language ()
{
	PR_LIST names = app_global.locale.available_list;
	ULONG_PTR index = test_random () % (names->count + 1);
	PR_STRING name = (index < names->count) ? names->items[index] : app_global.locale.resource_name;

	_r_obj_swapreference (&app_global.locale.current_name, name);

	return name->buffer;
}

static LONG WINAPI show_crash (
	PEXCEPTION_POINTERS info
)
{
	wprintf (L"CRASH %x at tests.exe+%llx; see tests.map\n", info->ExceptionRecord->ExceptionCode, (ULONG64)info->ExceptionRecord->ExceptionAddress - (ULONG64)GetModuleHandleW (NULL));

	return EXCEPTION_EXECUTE_HANDLER;
}

INT wmain (
	INT argc,
	LPWSTR argv[]
)
{
	static const PTEST suites[] = {(PTEST)policy_tests, (PTEST)text_tests, (PTEST)memory_tests, (PTEST)process_tests, (PTEST)clean_tests, (PTEST)update_tests, (PTEST)library_tests, (PTEST)pagefile_tests};
	ULONG passed = 0, failed = 0;
	ULONG64 start;

	SetUnhandledExceptionFilter (&show_crash);
	setvbuf (stdout, NULL, _IONBF, 0); // a crash must not hide the last line

	test_seed = (argc > 1) ? _wcstoui64 (argv[1], NULL, 0) : 0;

	if (!test_seed)
		test_seed = GetTickCount64 () ^ ((ULONG64)GetCurrentProcessId () << 32);

	// some rules write settings: only ever to the ini file next to this program
	if (!_r_app_isportable ())
	{
		wprintf (L"memreduct.ini is missing next to tests.exe; use tests\\unit\\run.bat\n");
		return 2;
	}

	// texts come from the resources, as with a language that has no translation for them
	app_global.locale.resource_name = _r_obj_createstring (APP_LANGUAGE_DEFAULT);
	_r_locale_getstring (1); // reads the language files
	app_global.locale.current_name = _r_obj_createstring (L"None");

	wprintf (L"seed %llu\n", test_seed);

	for (ULONG i = 0; i < RTL_NUMBER_OF (suites); i++)
	{
		for (PTEST test = suites[i]; test->function; test++)
		{
			if (argc > 2 && !wcsstr (test->rule, argv[2]))
				continue;

			// every rule has its own numbers, so a failure repeats when run alone
			random_state = test_seed;
			test_failures = 0;
			start = GetTickCount64 ();

			for (ULONG j = 0; j < test->runs && test_failures < 5; j++)
				test->function ();

			wprintf (L"%s  %-16s %s (%u x, %llu ms)\n", test_failures ? L"FAIL" : L"ok  ", test->bug, test->rule, test->runs, GetTickCount64 () - start);

			if (test_failures)
				failed += 1;
			else
				passed += 1;
		}
	}

	wprintf (L"%u passed, %u failed\n", passed, failed);

	return (failed || !passed) ? 1 : 0; // no rule with this name is a failure too
}
