/*=============================================================================
	OpenGL_DistanceFog.h
	
	Support structure for Distance Fog handling.

	Revision history:
	* Created by Fernando Velazquez
=============================================================================*/

struct FOpenGLDistanceFogParams
{
	GLushort Enabled, Mode;
	GLfloat  Start, End, Density;

	FOpenGLDistanceFogParams& operator=(const FOpenGLDistanceFogParams& Other);
	bool operator==( const FOpenGLDistanceFogParams& Other );
	bool operator!=( const FOpenGLDistanceFogParams& Other );

	FPlane ToLegacyFogState() const;
};
typedef FOpenGLDistanceFogParams FDistanceFogParams;


/*-----------------------------------------------------------------------------
	FOpenGLDistanceFogParams.
-----------------------------------------------------------------------------*/

inline FOpenGLDistanceFogParams& FOpenGLDistanceFogParams::operator=( const FOpenGLDistanceFogParams& Other )
{
#if USES_TRAWDATA
	TRawData<FDistanceFogParams>::Copy(*this, Other);
#else
	*(GLuint*)&Enabled = *(GLuint*)&Other.Enabled;
	Start = Other.Start;
	End = Other.End;
	Density = Other.Density;
#endif
	return *this;
}

inline bool FOpenGLDistanceFogParams::operator==( const FOpenGLDistanceFogParams& Other )
{
#if USES_TRAWDATA
	return TRawData<FDistanceFogParams>::Equals(*this, Other);
#else
	return *(GLuint*)&Enabled == *(GLuint*)&Other.Enabled && Start == Other.Start && End == Other.End && Density == Other.Density;
#endif
}

inline bool FOpenGLDistanceFogParams::operator!=( const FOpenGLDistanceFogParams& Other )
{
	return !operator==( Other );
}

//
// Create a plane that resembles the one from the legacy GL fog state
//
inline FPlane FOpenGLDistanceFogParams::ToLegacyFogState() const
{
	FPlane Result;
	Result.X = Density;
	Result.Y = Start;
	Result.Z = End;
	Result.W = 1.0f / (End - Start);
	return Result;
}
