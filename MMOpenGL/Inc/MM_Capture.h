/*=============================================================================
	MM_Capture.h: the frame writer of MMOpenGL.

	The encoders and the threads that run them live in MM_Encoders.cpp, which
	includes no engine headers. The device side (MM_Capture.cpp) reads frames
	off the graphics card and hands them over here.

	Only plain C types cross between the two: with Microsoft's compiler the
	engine headers put the engine's own new/delete into every file that
	includes them, so memory allocated on one side and freed on the other
	broke the heap (seen: a crash freeing a frame on a writer thread). Frame
	buffers are therefore made and freed by this side alone (NewFrame, and
	Queue takes them over).
=============================================================================*/
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace MMCap
{
	enum EFormat
	{
		FMT_PNG = 0,   // lossless, fast (fpng)
		FMT_QOI = 1,   // lossless, fastest compressed, about PNG's size
		FMT_JPG = 2,   // lossy, small
		FMT_TGA = 3,   // uncompressed
		FMT_BMP = 4,   // uncompressed
		// Video: one file per pass for the whole take (MM_Video.cpp, FFmpeg).
		FMT_MAGICYUV = 5,    // lossless RGB, fast, .avi
		FMT_UTVIDEO  = 6,    // lossless RGB, fast, .avi
		FMT_FFV1     = 7,    // lossless RGB, smaller, slower, .mkv
		FMT_PRORES   = 8,    // ProRes 4444 (10-bit 4:4:4, visually lossless), .mov
		FMT_DNXHR    = 9,    // DNxHR 444 (10-bit 4:4:4, visually lossless), .mov
		FMT_H264_NVENC = 10, // H.264 on an NVIDIA card, small, .mp4
		FMT_HEVC_NVENC = 11, // H.265 on an NVIDIA card, smaller, .mp4
		FMT_AV1_NVENC  = 12, // AV1 on an NVIDIA RTX 40 or later, smallest, .mp4
		FMT_MPEG4      = 13, // MPEG-4 Part 2 on the processor: plays anywhere, .mp4
		FMT_H264_MF    = 14, // H.264 through Windows Media Foundation: any graphics card that can (else Windows' own), .mp4
		FMT_HEVC_MF    = 15, // H.265 through Windows Media Foundation, .mp4
		FMT_H264_AMF   = 16, // H.264 on an AMD card (AMF), .mp4
		FMT_HEVC_AMF   = 17, // H.265 on an AMD card, .mp4
		FMT_AV1_AMF    = 18, // AV1 on an AMD RX 7000 or later, .mp4
		FMT_H264_VAAPI = 19, // H.264 through VA-API (Linux: AMD, Intel), .mp4
		FMT_HEVC_VAAPI = 20, // H.265 through VA-API, .mp4
		FMT_AV1_VAAPI  = 21, // AV1 through VA-API (AMD RX 7000, Intel Arc or later), .mp4
		FMT_MAX
	};

	inline bool IsVideo(int Format) { return Format >= FMT_MAGICYUV && Format < FMT_MAX; }
	// The formats made as 8-bit 4:2:0 (NV12 or its planar kind).
	inline bool IsYuv420(int Format) { return Format >= FMT_H264_NVENC && Format < FMT_MAX; }
	// The formats that can keep an alpha channel (Alpha cutout): PNG, QOI,
	// TGA; MagicYUV, UTVideo, FFV1 (RGBA) and ProRes (4444 with alpha).
	inline bool HasAlpha(int Format) { return Format == FMT_PNG || Format == FMT_QOI || Format == FMT_TGA
		|| Format == FMT_MAGICYUV || Format == FMT_UTVIDEO || Format == FMT_FFV1 || Format == FMT_PRORES; }

	const wchar_t* Extension(int Format);   // L"png" ...
	const wchar_t* Name(int Format);        // L"PNG" ...

	// Start the writer threads (0 = as many as the processor has, less one).
	void Start(int Threads, int MaxQueued);
	// A buffer for one frame (malloc'd on the writer's side).
	uint8_t* NewFrame(size_t Bytes);
	void FreeFrame(uint8_t* Frame);
	// Hand over one frame: RGBA rows bottom-up as read from OpenGL; the buffer
	// (from NewFrame) is the writer's from then on. Waits while MaxQueued
	// frames are already waiting to be written.
	void Queue(const wchar_t* Path, int Width, int Height, uint8_t* RGBA, int Format, int Quality, bool Alpha = false);   // Alpha: kept, where the format has one
	// How a depth map is made (MOVIEDEPTHSET): the distance in units along
	// the view; Near to Far mapped to the grey scale on a Curve
	// (0 even, 1 logarithmic - more shades near, 2 inverse - most shades near),
	// white near (or far: WhiteFar); Exr: a 32-bit float OpenEXR file of the
	// distance itself instead (channel Z, units, no mapping).
	struct FDepthParams
	{
		float Near = 0.0f, Far = 4096.0f;
		int   Curve = 0, WhiteFar = 1, Exr = 0;   // WhiteFar: black at the camera; Exr: 0 16-bit PNG, 1 EXR, 2 as the take's frames (8-bit grey, its format)
		int   Weapon = 0;                      // the first-person weapon in it (read after it is drawn)
		float NearZ = 0.5f, FarZ = 49152.0f;   // the projection's planes
	};
	// A depth map: the depth buffer as floats (0-1, rows bottom-up, from
	// NewFrame, taken over), saved as a 16-bit greyscale PNG or an EXR.
	void QueueDepth(const wchar_t* Path, int Width, int Height, uint8_t* Floats, const FDepthParams& P);
	// The same as a picture: RGBA rows bottom-up, 8 bits (a take's frames)
	// or 16 (the screen: the gamma after it would show 8 bits' steps).
	void DepthToRGBA16(const float* Z, uint16_t* RGBA, int Width, int Height, const FDepthParams& P, int Threads);
	void DepthToRGBA(const float* Z, uint8_t* RGBA, int Width, int Height, const FDepthParams& P, int Threads);
	// Motion blur: a picture added to Sum (linear light) with its weight, bright parts boosted by Boost[brightest
	// channel] if Boost is given; the average of Sum (divided by the weights' sum) into RGBA, the bright parts
	// clipped (Mode 0), scaled to keep their colour (1) or the boost undone by Y (2), and Sum emptied.
	void AccumAdd(float* Sum, const uint8_t* RGBA, size_t Pixels, const float* ToLinear, int Threads, float Weight, const float* Boost);
	void AccumAverage(float* Sum, uint8_t* RGBA, size_t Pixels, float Weights, const uint8_t* ToScreen, int Threads, const float* ToLinear, int Mode, const float* Y);
	// Wait until every queued frame is written.
	void Drain();
	// Wait, then stop the threads.
	void Stop();

	struct FStats
	{
		uint64_t Written;
		uint64_t Failed;
		uint64_t Bytes;
		double   EncodeSeconds;   // summed over all threads
		double   WaitSeconds;     // the game held up waiting for room in the queue
		wchar_t  LastError[512];  // the last file that could not be written
	};
	FStats Stats();
	void ResetStats();
	int Threads();
	int Cores();          // the processor's threads
	// Full power (THREADS=ALL): the writer threads at normal priority and,
	// on Windows, the process kept out of power throttling; off: below the
	// game. KeepPriority: from a writer thread as it takes a job.
	void SetFullPower(bool On);
	bool FullPower();
	void KeepPriority();
	// A copy of Bytes at Src (a mapped buffer, left mapped until the copy is
	// taken) into a new frame, on a thread of its own. False: one is still
	// going. CopyTake: 1 the copy is in Out (null if out of memory), 0 not
	// finished yet, -1 none started; Wait: until it is.
	bool CopyStart(const void* Src, size_t Bytes);
	// The same from rows top-down, Pitch bytes apart (a Direct3D mapped
	// texture), into rows bottom-up as the rest of the writer takes them.
	bool CopyStartRows(const void* Src, size_t Pitch, size_t RowBytes, int Rows);
	int  CopyTake(uint8_t** Out, bool Wait);
	void CopyStop();      // any copy finished and dropped, the thread ended
}

// Video files (MM_Video.cpp). The FFmpeg libraries (LGPL, unchanged builds) are
// DLLs in System\MMOpenGL\, loaded when a video take begins, so the
// renderer runs without them and only video formats need them.
namespace MMVid
{
	// Load the libraries and check the encoder can be opened here (an NVENC
	// format needs an NVIDIA card that has that encoder). False: Error says why.
	bool Check(int Format, wchar_t* Error, int ErrorLen);
	// Whether the libraries are there and load. False: Error says why.
	bool Ready(wchar_t* Error, int ErrorLen);
	// Begin a take: Threads as for images (0 = all but one).
	void Begin(int Format, int Quality, double Fps, int Threads, int MaxQueued);
	// One frame of a pass: RGBA rows bottom-up (from MMCap::NewFrame, taken
	// over). File is the pass's file (made with its first frame). Waits while
	// MaxQueued frames are waiting.
	// Alpha: the file made with an alpha channel, where the format has one.
	// Repeat: the picture fills that many frames of the file. NoWait: with
	// MaxQueued waiting, the picture is dropped (freed) and false returned.
	bool Queue(const wchar_t* File, int Width, int Height, uint8_t* RGBA, bool Alpha = false, int Repeat = 1, bool NoWait = false);
	// The same with the picture made NV12 already (a 4:2:0 format; rows
	// top-down, the odd last column and row left out: (W & ~1) x (H & ~1)
	// luma, then the chroma interleaved at half size). Width and Height are
	// the picture's own.
	bool QueueYuv(const wchar_t* File, int Width, int Height, uint8_t* Nv12, int Repeat = 1, bool NoWait = false);
	// After Check of FMT_H264_MF or FMT_HEVC_MF: whether Windows encodes it on
	// the graphics card (false: Windows' own encoder, on the processor).
	bool HardwareMf();
	int  Waiting();   // frames queued, not yet taken
	void SetLive(bool On);   // before Check and Begin: the encoders' faster settings, for a live recording
	// Wait for every queued frame, then finish and close every file.
	void End();
	// Wait for every queued frame (files stay open).
	void Drain();
	void AddStats(MMCap::FStats& S);   // its frames, bytes, failures into S
	void ResetStats();
	void SetFps(double Fps);           // for files not made yet (the take clock's rate)
	int  Threads();
	// After End: a line per file - frames, size, and the first frame's average
	// level going in and as encoded (0-255).
	void TakeReport(wchar_t* Out, int Len);
}
