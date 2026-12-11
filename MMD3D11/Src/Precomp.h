#pragma once

#if defined(_M_IX86) || defined(_M_X64) || defined(__i386__) || defined(__x86_64__)
#define USE_SSE2
#endif

#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN

#pragma pack(push, 8)
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <dxgi1_5.h>
#include <comdef.h>
#undef min
#undef max
#include <mutex>
#include <vector>
#include <algorithm>
#include <memory>
#include <map>
#include <unordered_map>
#include <set>
#include <functional>
#ifdef USE_SSE2
#include <emmintrin.h>
//#include <immintrin.h>
#endif
#pragma pack(pop)

#define UTGLR_NO_APP_MALLOC
#include <stdlib.h>

#ifdef _MSC_VER
#pragma warning(disable: 4297) // warning C4297: 'UObject::operator delete': function assumed not to throw an exception but does
#endif

#include "Engine.h"
#include "UnRender.h"

#if !defined(UNREALGOLD) && !defined(DEUSEX)
#define OLDUNREAL469SDK
#endif

#if defined(OLDUNREAL469SDK)
#include "Render.h"
#endif

// MMD3D11: the engine (built with MSVC) passes FPlane and FVector by value
// through copies only 8-byte aligned; clang takes their declared 16-byte
// alignment for granted and loads them with aligned instructions, which
// fault. Each such parameter is copied first through a pointer whose
// alignment the compiler cannot see.
template<class T> static inline T MMArg(const T& V)
{
	const void* P = &V;
	__asm__("" : "+r"(P));
	T R;
	memcpy((void*)&R, P, sizeof(T));
	return R;
}
