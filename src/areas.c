// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "areas.h"
#include "rapp.h"
#include "resource.h"

const APP_AREA app_areas[AREA_COUNT] = {
	{REDUCT_WORKINGSET, IDS_MEMREGION_WORKINGSET, L"", L"MemoryEmptyWorkingSets"},
	{REDUCT_SYSTEMFILECACHE, IDS_MEMREGION_SYSTEMFILECACHE, L"", L"SystemFileCacheInformation"},
	{REDUCT_MODIFIEDFILECACHE, IDS_MEMREGION_MODIFIEDFILECACHE, L"", L"FlushVolumes"},
	{REDUCT_MODIFIEDLIST, IDS_MEMREGION_MODIFIEDLIST, L"*", L"MemoryFlushModifiedList"},
	{REDUCT_STANDBYLIST, IDS_MEMREGION_STANDBYLIST, L"*", L"MemoryPurgeStandbyList"},
	{REDUCT_STANDBYPRIORITY0LIST, IDS_MEMREGION_STANDBYLISTPRIORITY0, L"", L"MemoryPurgeLowPriorityStandbyList"},
	{REDUCT_REGISTRYCACHE, IDS_MEMREGION_REGISTRYCACHE, L" (win8.1+)", L"SystemRegistryReconciliationInformation"},
	{REDUCT_COMBINEMEMORYLISTS, IDS_MEMREGION_COMBINEMEMORYLISTS, L" (win10+)", L"SystemCombinePhysicalMemoryInformation"},
};

C_ASSERT (IDM_COMBINEMEMORYLISTS_CHK == IDM_WORKINGSET_CHK + AREA_COUNT - 1);
C_ASSERT (IDM_CLEAN_COMBINEMEMORYLISTS == IDM_CLEAN_WORKINGSET + AREA_COUNT - 1);

VOID _app_area_getname (
	_In_ ULONG index,
	_Out_writes_z_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
)
{
	_r_str_printf (buffer, length, L"%s%s", _r_locale_getstring (app_areas[index].name_id), app_areas[index].suffix);
}
