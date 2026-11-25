/*=============================================================================
	OpenGLDrv.h: Unreal OpenGL support header.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
	* Created by Tim Sweeney
	* Multitexture and context support - Andy Hanson (hanson@3dfx.com) and
	  Jack Mathews (jack@3dfx.com)
	* Unified by Daniel Vogel

=============================================================================*/

#pragma once

/*-----------------------------------------------------------------------------
	Includes.
-----------------------------------------------------------------------------*/

#include "Engine.h"
#include "UnRender.h"

#ifdef WIN32
# undef WIN32_LEAN_AND_MEAN
# define WIN32_LEAN_AND_MEAN 1
#else
# if SDL2BUILD
#  include <SDL2/SDL.h>
# else
#  include <SDL3/SDL.h>
# endif
#endif

#undef GL_VERSION_1_1
#include "glcorearb.h"
#include "glext.h"

#include <stdlib.h>


/*-----------------------------------------------------------------------------
	Compatibility.
-----------------------------------------------------------------------------*/

#ifndef FASTCALL
# define FASTCALL
#endif

#ifndef FORCEINLINE
# define FORCEINLINE inline
#endif

#if SDL2BUILD
namespace
{
	inline bool SDL_GL_LoadLibrary( const char* path )
	{
		return ::SDL_GL_LoadLibrary(path) == 0;
	}
	
	inline bool SDL_GL_DestroyContext( SDL_GLContext context )
	{
		SDL_ClearError();
		SDL_GL_DeleteContext(context);
		const char* Error = SDL_GetError();
		return (Error == nullptr) || (Error[0] == '\0');
	}

	inline SDL_Window* SDL_CreateWindow( const char *title, int w, int h, SDL_WindowFlags flags )
	{
		return ::SDL_CreateWindow(title, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, w, h, (Uint32)flags);
	}
} // Anonymous namespace
#endif

namespace FGLCompat
{
	inline const TCHAR* ToTCHAR( const TCHAR* Str )  { return Str; }
	inline const TCHAR* ToTCHAR( const FString& Str) { return *Str; }
}

inline const TCHAR* LocalizeErrorTCHAR( const ANSICHAR* Key )
{
	return FGLCompat::ToTCHAR( LocalizeError(Key) );
}


/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
