// Proofs about src/policy.c, for every possible input.

#include "routine.h"

#include "../../src/policy.c"

static APP_POLICY_INPUT any_input ()
{
	APP_POLICY_INPUT input;

	input.now = nondet_long64 ();
	input.last_clean = nondet_long64 ();
	input.used_percent = nondet_ulong ();
	input.auto_mask = nondet_ulong ();
	input.limit_percent = nondet_ulong ();
	input.interval_minutes = nondet_ulong ();
	input.standby_bytes = nondet_ulong64 ();
	input.free_bytes = nondet_ulong64 ();
	input.smart_standby_bytes = nondet_ulong64 ();
	input.smart_free_bytes = nondet_ulong64 ();

	ASSUME (input.now >= 0); // after 1970
	ASSUME (input.interval_minutes <= 1440);

	return input;
}

static APP_POLICY_STATE any_state ()
{
	APP_POLICY_STATE state;

	state.smart_last = nondet_long64 ();
	state.limit_wait = nondet_ulong ();

	return state;
}

// While use stays at the limit, a clean starts within POLICY_WAIT_MAX seconds. This holds for every
// saved time, also one in the future or a negative one, and for every state.
void limit_clean_always_comes ()
{
	APP_POLICY_INPUT input = any_input ();
	APP_POLICY_STATE state = any_state ();

	ASSUME (input.auto_mask && input.limit_percent && input.used_percent >= input.limit_percent);
	ASSUME (input.now <= 0x7FFFFFFFFFFFFFFF - POLICY_WAIT_MAX);

	if (_app_policy_getclean (&state, &input) != CleanAuto)
	{
		input.now += POLICY_WAIT_MAX;

		PROVE (_app_policy_getclean (&state, &input) == CleanAuto, "a clean comes");
	}
}

// Two automatic cleans are never less than 30 seconds apart while the clock runs forward.
void automatic_cleans_keep_distance ()
{
	APP_POLICY_INPUT input = any_input ();
	APP_POLICY_STATE state = any_state ();
	LONG64 first;

	ASSUME (_app_policy_getclean (&state, &input) == CleanAuto);

	first = input.last_clean = input.now;

	input.now = nondet_long64 ();
	input.used_percent = nondet_ulong ();
	ASSUME (input.now >= first);

	if (_app_policy_getclean (&state, &input) == CleanAuto)
		PROVE (input.now - first >= POLICY_WAIT_MIN, "30 seconds apart");
}

void state_stays_in_range ()
{
	APP_POLICY_INPUT input = any_input ();
	APP_POLICY_STATE state = any_state ();
	APP_CLEAN_SOURCE source = _app_policy_getclean (&state, &input);

	PROVE (state.limit_wait >= POLICY_WAIT_MIN && state.limit_wait <= POLICY_WAIT_MAX, "wait in range");
	PROVE (source == CleanNone || source == CleanAuto || source == CleanSmart, "only automatic sources");
	PROVE (source != CleanAuto || (input.auto_mask && (input.limit_percent || input.interval_minutes)), "only when it is on and has a area");
	PROVE (source != CleanSmart || input.smart_free_bytes, "smart only when it is on");
}

void percent_is_a_percent ()
{
	ULONG64 used = nondet_ulong64 (), total = nondet_ulong64 ();
	ULONG percent = _app_policy_getpercent (used, total);

	PROVE (percent <= 100, "at most 100");
	PROVE (total || !percent, "0 when the total is 0");
	PROVE (!total || used < total || percent == 100, "100 when full");
	PROVE (total < 100 || used < total / 2 || percent >= 49, "half is about 50");
	PROVE (used > total / 2 || percent <= 50, "half is about 50");
}

void mask_respects_freezes ()
{
	ULONG mask = nondet_ulong ();

	PROVE (!(_app_policy_getmask (CleanAuto, mask, FALSE) & REDUCT_MASK_FREEZES), "no freezing areas");
	PROVE ((_app_policy_getmask (CleanAuto, mask, nondet_boolean ()) & ~mask) == 0, "nothing the user did not choose");
}

// One tick with any memory use, limits and state the program can be in.
void tray_is_right ()
{
	APP_TRAY_STATE state, before;
	APP_TRAY_UPDATE update;
	DOUBLE used = nondet_double ();
	ULONG warning = nondet_ulong (), danger = nondet_ulong ();
	BOOLEAN is_watched = nondet_boolean ();
	ULONG64 ticks = nondet_ulong64 ();

	state.sent = nondet_ulong64 ();
	state.percent = nondet_ulong ();
	state.is_valid = nondet_boolean ();

	ASSUME (used >= 0.0 && used <= 100.0);
	ASSUME (warning <= 100 && danger <= 100);
	ASSUME (state.percent <= 100 && state.sent <= ticks);

	state.level = _app_policy_getlevel (state.percent, warning, danger);
	before = state;

	update = _app_policy_gettrayupdate (&state, used, warning, danger, is_watched, ticks);

	PROVE (state.percent <= 100, "at most 100");
	PROVE (state.is_valid, "an icon is there");
	PROVE (state.level == _app_policy_getlevel (state.percent, warning, danger), "the colour belongs to the number");
	PROVE (!is_watched || (update != TrayKeep && state.percent == (ULONG)used), "exact while watched");
	PROVE (update == TrayIcon || (state.percent == before.percent && state.level == before.level), "every change is sent");

	PROVE (_app_policy_getlevel ((ULONG)used, warning, danger) <= state.level, "a warning is never late");
	PROVE (update == TrayIcon || _app_policy_getlevel ((ULONG)used, warning, danger) == state.level || (used > state.percent - 0.25 && used < state.percent + 1.25), "a new colour is shown at once");

	// how far off the number can be, by the time since it was last sent
	PROVE (ticks - state.sent < POLICY_TRAY_WAIT || (used > state.percent - 1.25 && used < state.percent + 2.25), "one percent off at most");
	PROVE (ticks - state.sent < POLICY_TRAY_WAIT_SMALL || (used > state.percent - 0.25 && used < state.percent + 1.25), "close when not watched");
}
