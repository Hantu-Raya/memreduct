#include "test.h"

#include "../../src/policy.h"
#include "../../src/areas.h"
#include "../../src/tray.h"

static APP_POLICY_INPUT random_input ()
{
	APP_POLICY_INPUT input = {0};

	input.now = (LONG64)(test_edgy () >> 1);
	input.last_clean = (LONG64)test_edgy ();
	input.used_percent = (ULONG)test_range (0, 100);
	input.auto_mask = (ULONG)test_range (0, REDUCT_MASK_ALL);
	input.limit_percent = (ULONG)test_range (0, 99);
	input.interval_minutes = (ULONG)test_range (0, 1440);

	return input;
}

// a limit that stays reached always leads to a clean within the longest wait, wherever the saved time is
static VOID clean_always_comes ()
{
	APP_POLICY_STATE state = {0};
	APP_POLICY_INPUT input = random_input ();

	state.limit_wait = (ULONG)test_edgy ();
	input.auto_mask |= REDUCT_WORKINGSET;
	input.limit_percent = (ULONG)test_range (1, 99);
	input.used_percent = (ULONG)test_range (input.limit_percent, 100);
	input.interval_minutes = 0;
	input.now = (LONG64)test_range (0, 1ULL << 40);

	if (_app_policy_getclean (&state, &input) == CleanAuto)
		return;

	input.now += POLICY_WAIT_MAX;

	CHECK (_app_policy_getclean (&state, &input) == CleanAuto, L"now %lld last %lld", input.now, input.last_clean);
}

// one simulated hour above the limit where cleaning never helps
static VOID clean_backs_off ()
{
	APP_POLICY_STATE state = {0};
	APP_POLICY_INPUT input = {0};
	LONG64 previous = 0;
	ULONG count = 0;

	input.now = 1000000 + (LONG64)test_range (0, 1000000);
	input.auto_mask = REDUCT_WORKINGSET;
	input.limit_percent = 50;
	input.used_percent = 60;

	for (ULONG second = 0; second < 3600; second++, input.now++)
	{
		if (_app_policy_getclean (&state, &input) != CleanAuto)
			continue;

		CHECK (!previous || input.now - previous >= POLICY_WAIT_MIN, L"only %lld s apart", input.now - previous);

		previous = input.last_clean = input.now;
		count += 1;
	}

	// every 30 seconds would be 120
	CHECK (count >= 6 && count <= 12, L"%u cleans in an hour", count);
}

static VOID clean_only_when_enabled ()
{
	APP_POLICY_STATE state = {0};
	APP_POLICY_INPUT input = random_input ();

	if (test_random () % 2)
		input.auto_mask = 0;
	else
		input.limit_percent = input.interval_minutes = 0;

	CHECK (_app_policy_getclean (&state, &input) == CleanNone, L"mask %u limit %u interval %u", input.auto_mask, input.limit_percent, input.interval_minutes);
}

static VOID clean_interval ()
{
	APP_POLICY_STATE state = {0};
	APP_POLICY_INPUT input = {0};
	LONG64 elapsed = (LONG64)test_range (0, 200000);
	BOOLEAN is_due;

	input.auto_mask = REDUCT_WORKINGSET;
	input.interval_minutes = (ULONG)test_range (1, 1440);
	input.last_clean = (LONG64)test_range (1, 1ULL << 40);
	input.now = input.last_clean + elapsed;

	is_due = (elapsed >= (LONG64)input.interval_minutes * 60);

	CHECK ((_app_policy_getclean (&state, &input) == CleanAuto) == is_due, L"%lld s of %u min", elapsed, input.interval_minutes);
}

static VOID clean_smart ()
{
	APP_POLICY_STATE state = {0};
	APP_POLICY_INPUT input = {0};
	BOOLEAN is_due;

	input.now = 1000000;
	input.standby_bytes = test_range (0, 8);
	input.free_bytes = test_range (0, 8);
	input.smart_standby_bytes = test_range (0, 8);
	input.smart_free_bytes = test_range (0, 8);

	is_due = (input.standby_bytes >= input.smart_standby_bytes && input.free_bytes < input.smart_free_bytes);

	CHECK ((_app_policy_getclean (&state, &input) == CleanSmart) == is_due, L"standby %llu free %llu", input.standby_bytes, input.free_bytes);
	CHECK (_app_policy_getclean (&state, &input) == CleanNone, L"twice in one second, %llu", input.standby_bytes);
}

static VOID mask_rules ()
{
	ULONG mask = (ULONG)test_range (0, REDUCT_MASK_ALL);

	CHECK (!(_app_policy_getmask (CleanAuto, mask, FALSE) & REDUCT_MASK_FREEZES), L"mask %u", mask);
	CHECK (_app_policy_getmask (CleanAuto, mask, TRUE) == mask, L"mask %u", mask);
	CHECK (_app_policy_getmask (CleanManual, mask, FALSE) == mask, L"mask %u", mask);
	CHECK (_app_policy_getmask (CleanSmart, mask, FALSE) == REDUCT_STANDBYLIST, L"mask %u", mask);
}

static VOID percent_rules ()
{
	ULONG64 total = test_edgy (), used = test_edgy (), more;
	ULONG percent = _app_policy_getpercent (used, total);

	CHECK (percent <= 100, L"%llu of %llu is %u", used, total, percent);
	CHECK (total || !percent, L"%llu of 0 is %u", used, percent);

	if (total && total < (1ULL << 56))
		CHECK (percent == (used >= total ? 100 : (ULONG)(used * 100 / total)), L"%llu of %llu is %u", used, total, percent);

	more = (used < MAXULONG64) ? used + 1 : used;

	CHECK (_app_policy_getpercent (more, total) >= percent, L"%llu of %llu", more, total);
}

static VOID level_rules ()
{
	ULONG percent = (ULONG)test_range (0, 100), warning = (ULONG)test_range (0, 100), danger = (ULONG)test_range (0, 100);
	APP_LEVEL level = _app_policy_getlevel (percent, warning, danger);

	CHECK ((level == LevelDanger) == (percent >= danger), L"%u %u %u", percent, warning, danger);
	CHECK ((level == LevelNormal) == (percent < danger && percent < warning), L"%u %u %u", percent, warning, danger);
}

// ten simulated minutes of changing memory use
static VOID tray_rules ()
{
	APP_TRAY_STATE state = {0};
	APP_TRAY_UPDATE update;
	ULONG64 ticks = test_range (0, 1ULL << 40), changed = 0;
	DOUBLE used = (DOUBLE)test_range (0, 10000) / 100.0;
	ULONG warning = (ULONG)test_range (0, 100), danger = (ULONG)test_range (0, 100);
	ULONG updates = 0;
	APP_LEVEL level;
	BOOLEAN is_watched;

	for (ULONG second = 0; second < 600; second++, ticks += 1000)
	{
		used += ((DOUBLE)test_range (0, 200) - 100.0) / 100.0;
		used = min (max (used, 0.0), 100.0);
		is_watched = (test_random () % 20 == 0);
		level = state.level;

		update = _app_policy_gettrayupdate (&state, used, warning, danger, is_watched, ticks);

		CHECK (second || update == TrayIcon, L"no icon at the start, %u", second);
		CHECK (_app_policy_getlevel ((ULONG)used, warning, danger) <= state.level, L"%f is over a limit and %u%% is shown as normal", used, state.percent);
		CHECK (state.percent <= 100 && state.level == _app_policy_getlevel (state.percent, warning, danger), L"%u%%", state.percent);

		if (is_watched)
			CHECK (update != TrayKeep && state.percent == (ULONG)used, L"stale while watched: %u for %f", state.percent, used);

		if (update == TrayIcon)
		{
			// a new colour is always shown at once
			CHECK (!second || is_watched || state.level != level || ticks - changed >= POLICY_TRAY_WAIT, L"%llu ms apart", ticks - changed);

			changed = ticks;
			updates += 1;
		}
		else if (ticks - changed >= POLICY_TRAY_WAIT_SMALL)
		{
			CHECK (used > state.percent - 0.25 && used < state.percent + 1.25, L"shows %u for %f", state.percent, used);
		}
		else if (ticks - changed >= POLICY_TRAY_WAIT)
		{
			CHECK (used > state.percent - 1.25 && used < state.percent + 2.25, L"shows %u for %f", state.percent, used);
		}
	}
}

// memory use that swings around a whole percent must not redraw the icon
static VOID tray_does_not_flicker ()
{
	APP_TRAY_STATE state = {0};
	DOUBLE middle = (DOUBLE)test_range (1, 99);
	ULONG updates = 0;

	for (ULONG second = 0; second < 600; second++)
	{
		if (_app_policy_gettrayupdate (&state, middle + ((second & 1) ? 0.1 : -0.1), 70, 90, FALSE, second * 1000) != TrayKeep)
			updates += 1;
	}

	// one more when the middle is a warning limit
	CHECK (updates <= 2, L"%u updates around %f", updates, middle);
}

static VOID menu_values ()
{
	ULONG values[TRAY_MENU_VALUES];
	static ULONG number = 0; // every value of both menus, not a random one

	ULONG max_value = (number < 99) ? 99 : 1440;
	ULONG current = (number < 99) ? number + 1 : number - 98;
	ULONG count = _app_tray_getmenuvalues (values, current, max_value);
	BOOLEAN is_found = FALSE;

	number = (number + 1) % (99 + 1440);

	for (ULONG i = 0; i < count; i++)
	{
		CHECK (values[i] >= 1 && values[i] <= max_value, L"%u of %u", values[i], max_value);
		CHECK (!i || values[i] > values[i - 1], L"%u after %u", values[i], values[i ? i - 1 : 0]);

		is_found |= (values[i] == current);
	}

	CHECK (is_found, L"%u of %u is missing", current, max_value);

	for (ULONG near_value = (current > 2) ? current - 2 : 1; near_value <= min (current + 2, max_value); near_value++)
	{
		is_found = FALSE;

		for (ULONG i = 0; i < count; i++)
			is_found |= (values[i] == near_value);

		CHECK (is_found, L"%u next to %u is missing", near_value, current);
	}
}

const TEST policy_tests[] = {
	{L"N01", L"a clock that was set back does not stop automatic cleaning", clean_always_comes, 200000},
	{L"N02 U191", L"cleaning that does not help is repeated less and less often", clean_backs_off, 200},
	{L"N15", L"nothing starts when it is off or has no region to clean", clean_only_when_enabled, 100000},
	{L"", L"the interval is exact", clean_interval, 200000},
	{L"", L"smart standby needs a large standby list and little free memory", clean_smart, 100000},
	{L"", L"automatic cleans leave out regions that can freeze the PC", mask_rules, 10000},
	{L"F24", L"percent is 0 to 100, exact, and 0 when the total is 0", percent_rules, 500000},
	{L"F02", L"the level follows the warning and danger limits", level_rules, 100000},
	{L"F02", L"the tray shows the right number, and at once when watched or on a new colour", tray_rules, 2000},
	{L"", L"the tray icon does not flicker between two numbers", tray_does_not_flicker, 500},
	{L"F05 F06", L"menu values are in order, unique, and include the current one", menu_values, 99 + 1440},
	{0},
};
