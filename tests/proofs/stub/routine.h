// The few Windows definitions the proven modules need. The model checker cannot read the real
// Windows headers. The types have the same size and sign as on 64-bit Windows.

#pragma once

typedef unsigned long long size_t;

#define NULL ((void *)0)

typedef unsigned char BYTE, UCHAR, BOOLEAN, *PBYTE, *PBOOLEAN;
typedef unsigned short USHORT, WCHAR, *PWCHAR, *LPWSTR;
typedef const WCHAR *LPCWSTR;
typedef int BOOL, INT;
typedef int LONG, NTSTATUS;
typedef unsigned int ULONG, DWORD, UINT, *PULONG;
typedef long long LONG64;
typedef unsigned long long ULONG64, ULONG_PTR, SIZE_T, *PULONG_PTR;
typedef double DOUBLE;
typedef void VOID, *PVOID, *HANDLE, *HWND;
typedef long long LPARAM;

#define TRUE 1
#define FALSE 0
#define UNICODE_NULL ((WCHAR)0)
#define ULONG_MAX 0xFFFFFFFFu
#define MAXULONG64 0xFFFFFFFFFFFFFFFFull
#define MAX_PATH 260

#define _In_
#define _In_opt_
#define _Out_
#define _Inout_
#define _Ret_maybenull_
#define _In_reads_(x)
#define _In_reads_bytes_(x)
#define _Out_writes_(x)
#define _Out_writes_z_(x)
#define _Inout_updates_(x)
#define _Inout_updates_z_(x)

#define TEXT_(x) L##x
#define TEXT(x) TEXT_ (x)
#define PR_ULONG "u"

#define min(a, b) (((a) < (b)) ? (a) : (b))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define RTL_NUMBER_OF(a) (sizeof (a) / sizeof ((a)[0]))
#define PTR_ADD_OFFSET(p, o) ((PVOID)((ULONG_PTR)(p) + (ULONG_PTR)(o)))
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)

void *memcpy (void *, const void *, size_t);
void *memset (void *, int, size_t);

#define RtlCopyMemory(to, from, size) memcpy ((to), (from), (size))
#define RtlZeroMemory(to, size) memset ((to), 0, (size))

// tools of the model checker
#define ASSUME(x) __CPROVER_assume (x)
#define PROVE(x, text) __CPROVER_assert ((x), text)

ULONG nondet_ulong ();
ULONG64 nondet_ulong64 ();
LONG64 nondet_long64 ();
DOUBLE nondet_double ();
BOOLEAN nondet_boolean ();
WCHAR nondet_wchar ();
