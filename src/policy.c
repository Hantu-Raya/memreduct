// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "policy.h"
#include "areas.h"

// A saved time later than now means the clock was set back. That counts as long ago: waiting for
// the clock to catch up would switch cleaning off for hours or years.
static BOOLEAN _app_policy_iselapsed (
	_In_ LONG64 now,
	_In_ LONG64 last,
	_In_ LONG64 seconds
)
{
	return (last < 0 || now < last || now - last >= seconds);
}

APP_CLEAN_SOURCE _app_policy_getclean (
	_Inout_ PAPP_POLICY_STATE state,
	_In_ const APP_POLICY_INPUT *input
)
{
	if (state->limit_wait < POLICY_WAIT_MIN || state->limit_wait > POLICY_WAIT_MAX)
		state->limit_wait = POLICY_WAIT_MIN;

	if (input->auto_mask)
	{
		if (input->limit_percent && input->used_percent >= input->limit_percent && _app_policy_iselapsed (input->now, input->last_clean, state->limit_wait))
		{
			// at the limit again right after a clean: cleaning does not help, so wait longer
			if (_app_policy_iselapsed (input->now, input->last_clean, (LONG64)state->limit_wait * 2))
				state->limit_wait = POLICY_WAIT_MIN;
			else
				state->limit_wait = min (state->limit_wait * 2, POLICY_WAIT_MAX);

			return CleanAuto;
		}

		if (input->interval_minutes && _app_policy_iselapsed (input->now, input->last_clean, (LONG64)input->interval_minutes * 60))
			return CleanAuto;
	}

	if (input->standby_bytes >= input->smart_standby_bytes && input->free_bytes < input->smart_free_bytes && _app_policy_iselapsed (input->now, state->smart_last, POLICY_WAIT_MIN))
	{
		state->smart_last = input->now;

		return CleanSmart;
	}

	return CleanNone;
}

ULONG _app_policy_getmask (
	_In_ APP_CLEAN_SOURCE source,
	_In_ ULONG configured_mask,
	_In_ BOOLEAN is_freezes_allowed
)
{
	if (source == CleanSmart)
		return REDUCT_STANDBYLIST;

	if (source == CleanAuto && !is_freezes_allowed)
		return configured_mask & ~REDUCT_MASK_FREEZES;

	return configured_mask;
}

ULONG _app_policy_getpercent (
	_In_ ULONG64 used,
	_In_ ULONG64 total
)
{
	if (!total)
		return 0;

	if (used >= total)
		return 100;

	// used * 100 must not overflow; the shift changes nothing below 180 petabytes
	while (total > MAXULONG64 / 100)
	{
		total >>= 1;
		used >>= 1;
	}

	return (ULONG)(used * 100 / total);
}

APP_LEVEL _app_policy_getlevel (
	_In_ ULONG percent,
	_In_ ULONG warning,
	_In_ ULONG danger
)
{
	if (percent >= danger)
		return LevelDanger;

	if (percent >= warning)
		return LevelWarning;

	return LevelNormal;
}

APP_TRAY_UPDATE _app_policy_gettrayupdate (
	_Inout_ PAPP_TRAY_STATE state,
	_In_ DOUBLE used_percent,
	_In_ ULONG warning,
	_In_ ULONG danger,
	_In_ BOOLEAN is_watched,
	_In_ ULONG64 ticks
)
{
	ULONG percent = (ULONG)used_percent;
	BOOLEAN is_small = (used_percent > state->percent - 1.25 && used_percent < state->percent + 2.25);
	APP_LEVEL level;

	// 47.9 and 48.1 in turn must not redraw the icon every time, but a warning is never held back
	if (state->is_valid && !is_watched && used_percent > state->percent - 0.25 && used_percent < state->percent + 1.25 && _app_policy_getlevel (percent, warning, danger) <= state->level)
		percent = state->percent;

	level = _app_policy_getlevel (percent, warning, danger);

	if (state->is_valid && level == state->level)
	{
		if (percent == state->percent)
			return is_watched ? TrayText : TrayKeep;

		if (!is_watched && ticks - state->sent < (is_small ? POLICY_TRAY_WAIT_SMALL : POLICY_TRAY_WAIT))
			return TrayKeep;
	}

	state->is_valid = TRUE;
	state->percent = percent;
	state->level = level;
	state->sent = ticks;

	return TrayIcon;
}
