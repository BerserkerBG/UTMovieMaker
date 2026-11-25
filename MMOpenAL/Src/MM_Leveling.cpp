/*=============================================================================
	MM_Leveling.cpp: loud and quiet sounds evened out and quiet ones lifted
	(EqualizeSounds; the two amounts are fixed, MM_EQUALIZE_LEVELING and
	MM_EQUALIZE_LIFT); the level's own ambient sounds.

	When a sound is loaded its loudness is measured once: the strongest
	50 ms of it, as RMS. While it plays its volume is multiplied by
	(Reference / Loudness) ^ (0.6 * Leveling / 100), held to 0.35-2.5:
	the loud ones come down and the quiet ones up, each by how loud it is
	itself, so the quiet ones still come through with loud ones playing.
	The reference is the middle of the stock sounds, so the mix as a whole
	stays as loud. The speech and
	interface slots (voices, the announcer) have their own volumes and are
	left alone.

	The lift raises only the quiet ones, by the same measure, and leaves the
	loud ones as they are.

	And the level's own ambient sounds at their own volume (MapAmbience,
	0-100): the loops of the actors the mapper placed - AmbientSound actors,
	lights, decorations - not the movers' (their moving sounds), nor
	anything that comes and goes in play: pawns, what they carry,
	projectiles, effects. Placed actors are the static and no-delete ones.
	They are never lifted, and come last for a channel (see StartAmbience).
=============================================================================*/

#include "ALAudio.h"

static TMap<INT, FLOAT> GMMLoudness;   // by buffer

static const FLOAT MMLevelReference = 0.33f;   // UT's typical sound's strongest 50 ms (RMS of full scale; the middle of the stock sounds): it stays as it is

void MMNoteLoudness(ALuint Buffer, ALenum Format, const void* Data, INT Bytes, INT Freq)
{
	if ( !Data || Bytes <= 0 || Freq <= 0 )
		return;
	INT Channels = 1, SampleBytes = 2;
	UBOOL bFloat = 0;
	switch ( Format )
	{
		case AL_FORMAT_MONO8:            SampleBytes = 1; break;
		case AL_FORMAT_STEREO8:          SampleBytes = 1; Channels = 2; break;
		case AL_FORMAT_MONO16:           break;
		case AL_FORMAT_STEREO16:         Channels = 2; break;
		case AL_FORMAT_MONO_FLOAT32:     SampleBytes = 4; bFloat = 1; break;
		case AL_FORMAT_STEREO_FLOAT32:   SampleBytes = 4; bFloat = 1; Channels = 2; break;
		default: return;
	}
	const INT Frames = Bytes / (SampleBytes * Channels);
	const INT Window = Max(Freq / 20, 1);
	DOUBLE Sum = 0.0, Best = 0.0;
	INT InWindow = 0;
	for ( INT f = 0; f < Frames; f++ )
	{
		for ( INT c = 0; c < Channels; c++ )
		{
			const INT i = f * Channels + c;
			FLOAT V;
			if ( bFloat )
				V = ((const FLOAT*)Data)[i];
			else if ( SampleBytes == 2 )
				V = ((const SWORD*)Data)[i] / 32768.f;
			else
				V = (((const BYTE*)Data)[i] - 128) / 128.f;
			Sum += V * V;
		}
		if ( ++InWindow == Window || f == Frames - 1 )
		{
			// a sound shorter than the window counts over its own length
			Best = Max(Best, Sum / (InWindow * Channels));
			Sum = 0.0;
			InWindow = 0;
		}
	}
	GMMLoudness.Set((INT)Buffer, (FLOAT)appSqrt(Best));
}

void MMForgetLoudness(ALuint Buffer)
{
	GMMLoudness.Remove((INT)Buffer);
}

// Even out (Leveling) brings each sound toward the reference, the loud
// down and the quiet up; Lift brings only the quiet up, the loud as they
// are. The level's own ambient sounds are only ever brought down.
FLOAT MMLevelGain(ALuint Buffer, INT Leveling, INT Lift, UBOOL bMapAmbience)
{
	const FLOAT* L = GMMLoudness.Find((INT)Buffer);
	if ( !L || *L < 1e-4f )
		return 1.f;
	const FLOAT Ratio = MMLevelReference / *L;
	FLOAT Gain = 1.f;
	if ( Leveling > 0 )
		Gain *= Clamp((FLOAT)appPow(Ratio, 0.6f * Clamp(Leveling, 0, 100) / 100.f), 0.35f, 2.5f);
	if ( Lift > 0 && Ratio > 1.f )
		Gain *= Min((FLOAT)appPow(Ratio, 0.6f * Clamp(Lift, 0, 100) / 100.f), 2.5f);
	if ( bMapAmbience )
		Gain = Min(Gain, 1.f);
	return Clamp(Gain, 0.35f, 3.f);
}

UBOOL MMIsMapAmbience(AActor* Actor)
{
	return Actor && (Actor->bStatic || Actor->bNoDelete) && !Actor->IsA(AMover::StaticClass());
}
