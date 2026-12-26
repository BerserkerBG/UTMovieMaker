/*=============================================================================
	MM_Swaps.cpp: a texture of the game's shown as another picture, for custom
	shaders (MM_Shaders.cpp).

	A shader sees the finished picture: it can paint over what the game has
	drawn, but not change what it draws with. A line in its file does that,

	  //@replace Botpack.JuRocket1 = "rocket.png"

	and so do the settings a line //@textures makes. While the shader is on, a
	texture of that name is drawn with something else instead: a picture out of a
	file, or another texture of the game's. It is changed where the renderer is
	handed a texture to draw with (MMSwapFor): the game's own is neither touched
	nor known to differ.

	A picture is made as large as the texture, or 2, 4, 8... times as large,
	so that everything that counts in the texture's own pixels fits as it is;
	one of another shape is stretched. It goes to the card as any texture does,
	under a number of its own. Another texture is used as it is, with its size taken
	into account.

	HOW IT IS DRAWN stays what it was: whether it is added to what is behind it,
	multiplied with it or has holes is said by the surface, the mesh or the sprite,
	not by the texture. So where the old one was added black does not show in the
	new one either, where it was multiplied middle grey does not, and where it had
	holes the new one has them where it is transparent.

	A STAND-IN (MMSwapStand) is a texture that nothing in the game has. A mesh is
	given it for one of its slots (MM_Meshes.cpp), and it is drawn with what it
	stands for: so one slot can be changed, and only on that mesh.

	Only in a demo that is played back or a game of one's own: this is told what
	to change by MM_Shaders.cpp, which asks first and lets go of all of it with the
	level.
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"
#include "MM_Thing.h"

// (MM_SkyDecode.cpp)
bool MMSkyDecode(const unsigned char* D, size_t N, int& W, int& H, float*& Floats, unsigned char*& Bytes, const char*& Kind, char* Err, int ErrLen);
void MMSkyFree(float* Floats, unsigned char* Bytes);

INT GMMSwaps = 0;     // how many there are: with none, nothing here is asked

namespace MMSwaps
{
	enum { MAX_SIZE = 2048 };

	// A picture made for textures of one size.
	struct FMade
	{
		INT          ForU, ForV, Times;
		TArray<BYTE> Data[MAX_MIPS];     // BGRA
		FMipmapBase  Mip[MAX_MIPS];
		INT          NumMips;
		QWORD        CacheID;
		FTextureInfo Info;
	};
	struct FSwap
	{
		FString        What;             // the texture's name; a * at its end: all that begin so
		UTexture*      Stand;            // or the stand-in it is for
		FString        Of;               // what is shown: a picture's path, or a texture's name
		FMMThing       With;             // the texture, if it is one
		FTextureInfo   Info;             // ... as it is now
		TArray<BYTE>   Pic;              // or the picture, as the file has it (RGBA)
		INT            W, H;
		TArray<FMade*> Made;
		FSwap() : Stand(nullptr), W(0), H(0) {}
		~FSwap()
		{
			for ( INT i = 0; i < Made.Num(); i++ )
				delete Made(i);
			if ( Stand )
				Stand->RemoveFromRoot();
		}
	};
	static TArray<FSwap*> Swaps;
	static FColor White(255, 255, 255, 255);
	static DWORD  Next = 0;              // numbers for the card's record of textures

	// Which one a texture has, found once by its name.
	struct FSeen { UTexture* T; FName Name; FSwap* S; };
	static FSeen Seen[1024];

	// The letters, and what the game's windows are made of: never meant by a * that
	// does not name their package, and with them changed nobody could change it back.
	static UBOOL Fixed(UTexture* T, UObject* Top, const FString& What)
	{
		for ( TObjectIterator<UFont> It; It; ++It )
			for ( INT i = 0; i < It->Pages.Num(); i++ )
				if ( It->Pages(i).Texture == T )
					return 1;
		static const TCHAR* const Of[] =
			{ TEXT("UWindow"), TEXT("UMenu"), TEXT("UTMenu"), TEXT("UBrowser"), TEXT("UTBrowser"), TEXT("UTMovieMaker"), TEXT("BersCam"), TEXT("BersWeapons") };
		if ( What.InStr(TEXT(".")) >= 0 )
			return 0;
		for ( INT i = 0; i < ARRAY_COUNT(Of); i++ )
			if ( !appStricmp(Top->GetName(), Of[i]) )
				return 1;
		return 0;
	}

	static UBOOL Is(UTexture* T, const FString& What)
	{
		const UBOOL bAll = What.Len() && (*What)[What.Len() - 1] == '*';
		UObject* Top = T;
		while ( Top->GetOuter() )
			Top = Top->GetOuter();
		const FString Name[3] = { FString(T->GetPathName()), FString(Top->GetName()) + TEXT(".") + T->GetName(), FString(T->GetName()) };
		for ( INT i = 0; i < 3; i++ )
			if ( bAll ? !appStrnicmp(*Name[i], *What, What.Len() - 1) : !appStricmp(*Name[i], *What) )
				return !bAll || !Fixed(T, Top, What);
		return 0;
	}

	// The picture made U x V: each pixel the mean of those it covers, or
	// between the nearest ones where it is made larger.
	static void Fit(const FSwap& S, INT U, INT V, TArray<BYTE>& Out)
	{
		Out.Empty();
		Out.Add(U * V * 4);
		const FLOAT SX = (FLOAT)S.W / U, SY = (FLOAT)S.H / V;
		for ( INT y = 0; y < V; y++ )
			for ( INT x = 0; x < U; x++ )
			{
				const FLOAT CX = (x + 0.5f) * SX - 0.5f, CY = (y + 0.5f) * SY - 0.5f, RX = Max(SX, 1.0f), RY = Max(SY, 1.0f);
				FLOAT Sum[4] = { 0, 0, 0, 0 }, All = 0;
				for ( INT j = appFloor(CY - RY) + 1; j <= appFloor(CY + RY); j++ )
					for ( INT i = appFloor(CX - RX) + 1; i <= appFloor(CX + RX); i++ )
					{
						const FLOAT Wt = Max(1.0f - Abs(i - CX) / RX, 0.0f) * Max(1.0f - Abs(j - CY) / RY, 0.0f);
						const BYTE* P = &S.Pic((Clamp(j, 0, S.H - 1) * S.W + Clamp(i, 0, S.W - 1)) * 4);
						// (what is cut out lends no colour)
						const FLOAT A = Wt * (P[3] + 0.01f);
						for ( INT k = 0; k < 3; k++ )
							Sum[k] += P[k] * A;
						Sum[3] += A;
						All += Wt;
					}
				BYTE* D = &Out((y * U + x) * 4);
				D[0] = (BYTE)Clamp(appRound(Sum[2] / Sum[3]), 0, 255);
				D[1] = (BYTE)Clamp(appRound(Sum[1] / Sum[3]), 0, 255);
				D[2] = (BYTE)Clamp(appRound(Sum[0] / Sum[3]), 0, 255);
				D[3] = (BYTE)Clamp(appRound(Sum[3] / All - 0.01f), 0, 255);
			}
	}

	static void Half(const TArray<BYTE>& S, INT W, INT H, TArray<BYTE>& Out)
	{
		const INT DW = Max(W / 2, 1), DH = Max(H / 2, 1);
		Out.Empty();
		Out.Add(DW * DH * 4);
		for ( INT y = 0; y < DH; y++ )
			for ( INT x = 0; x < DW; x++ )
			{
				INT Sum[4] = { 0, 0, 0, 0 };
				for ( INT n = 0; n < 4; n++ )
				{
					const BYTE* P = &S((Min(y * 2 + (n >> 1), H - 1) * W + Min(x * 2 + (n & 1), W - 1)) * 4);
					for ( INT k = 0; k < 3; k++ )
						Sum[k] += P[k] * (P[3] + 1);
					Sum[3] += P[3];
				}
				BYTE* D = &Out((y * DW + x) * 4);
				for ( INT k = 0; k < 3; k++ )
					D[k] = (BYTE)(Sum[k] / (Sum[3] + 4));
				D[3] = (BYTE)((Sum[3] + 2) / 4);
			}
	}

	// The picture for a texture of U x V.
	static FMade* Make(FSwap& S, INT U, INT V)
	{
		for ( INT i = 0; i < S.Made.Num(); i++ )
			if ( S.Made(i)->ForU == U && S.Made(i)->ForV == V )
				return S.Made(i);
		FMade* M = new FMade;
		S.Made.AddItem(M);
		M->ForU = U;
		M->ForV = V;
		M->Times = 1;
		while ( (U * M->Times < S.W || V * M->Times < S.H) && U * M->Times * 2 <= MAX_SIZE && V * M->Times * 2 <= MAX_SIZE )
			M->Times *= 2;
		INT W = U * M->Times, H = V * M->Times;
		Fit(S, W, H, M->Data[0]);
		for ( M->NumMips = 0; M->NumMips < MAX_MIPS; )
		{
			const INT n = M->NumMips++;
			M->Mip[n].DataPtr = &M->Data[n](0);
			M->Mip[n].USize = W;
			M->Mip[n].VSize = H;
			M->Mip[n].UBits = (BYTE)appCeilLogTwo(W);
			M->Mip[n].VBits = (BYTE)appCeilLogTwo(H);
			if ( (W == 1 && H == 1) || n + 1 == MAX_MIPS )
				break;
			Half(M->Data[n], W, H, M->Data[n + 1]);
			W = Max(W / 2, 1);
			H = Max(H / 2, 1);
		}
		// (as a texture of the game's is numbered, but far beyond all of them)
		M->CacheID = ((QWORD)(0x60000000 + ++Next) << 8) + CID_RenderTexture;
		return M;
	}

	static UTexture* Find(const FString& Name)
	{
		const UBOOL Whole = Name.InStr(TEXT(".")) > 0;
		UObject* O = UObject::StaticFindObject(UTexture::StaticClass(), Whole ? nullptr : ANY_PACKAGE, *Name);
		if ( !O && Whole )
			O = UObject::StaticLoadObject(UTexture::StaticClass(), nullptr, *Name, nullptr, LOAD_NoWarn | LOAD_Quiet, nullptr);
		return (UTexture*)O;
	}

	// The file at Path into S. Empty, or what is wrong with it.
	static FString Read(FSwap& S, const FString& Path)
	{
		TArray<BYTE> File;
		if ( GFileManager->FileSize(*Path) < 0 )
			return TEXT("no such file");
		if ( GFileManager->FileSize(*Path) > 64 * 1024 * 1024 || !appLoadFileToArray(File, *Path) || !File.Num() )
			return TEXT("too large, or not readable");
		INT W = 0, H = 0;
		float* PF = nullptr;
		unsigned char* PB = nullptr;
		const char* K = "";
		char Err[160];
		if ( !MMSkyDecode(&File(0), (size_t)File.Num(), W, H, PF, PB, K, Err, sizeof(Err)) )
			return appFromAnsi(Err);
		if ( W < 1 || H < 1 || W > 8192 || H > 8192 )
		{
			MMSkyFree(PF, PB);
			return TEXT("too large");
		}
		S.W = W;
		S.H = H;
		S.Pic.Add(W * H * 4);
		for ( INT i = 0; i < W * H * 4; i++ )
			S.Pic(i) = PF ? (BYTE)Clamp(appRound(PF[i] * 255.0f), 0, 255) : PB[i];
		MMSkyFree(PF, PB);
		return FString();
	}

	// One more, of something that is shown as With, a picture's path or a texture's
	// name. Why: what is wrong with that.
	static FSwap* Add(const FString& With, FString& Why)
	{
		FSwap* S = new FSwap;
		S->Of = With;
		if ( MMIsPicture(With) )
			Why = Read(*S, With);
		else
		{
			S->With.Set(Find(With));
			Why = S->With.O ? TEXT("") : TEXT("no such texture");
		}
		if ( Why.Len() )
		{
			delete S;
			return nullptr;
		}
		Swaps.AddItem(S);
		GMMSwaps = Swaps.Num();
		appMemzero(Seen, sizeof(Seen));
		return S;
	}
}

// Is it a picture's file that is named, and not a texture of the game's? By its ending.
UBOOL MMIsPicture(const FString& Name)
{
	static const TCHAR* const Ends[] =
		{ TEXT(".png"), TEXT(".jpg"), TEXT(".jpeg"), TEXT(".tga"), TEXT(".bmp"), TEXT(".pcx"), TEXT(".gif"), TEXT(".psd"), TEXT(".qoi"), TEXT(".hdr"), TEXT(".exr") };
	for ( INT i = 0; i < ARRAY_COUNT(Ends); i++ )
	{
		const INT E = appStrlen(Ends[i]);
		if ( Name.Len() > E && !appStricmp(*Name + Name.Len() - E, Ends[i]) )
			return 1;
	}
	return 0;
}

void MMSwapsClear()
{
	using namespace MMSwaps;
	for ( INT i = 0; i < Swaps.Num(); i++ )
		delete Swaps(i);
	Swaps.Empty();
	GMMSwaps = 0;
	appMemzero(Seen, sizeof(Seen));
}

// The texture What is shown as With from now on. Empty, or what is wrong with that.
FString MMSwapAdd(const FString& What, const FString& With)
{
	FString Why;
	MMSwaps::FSwap* S = MMSwaps::Add(With, Why);
	if ( S )
		S->What = What;
	return Why;
}

// A texture of nobody's that is drawn with With (see the top). Null, and Why: it cannot be.
UTexture* MMSwapStand(const FString& With, FString& Why)
{
	enum { SIDE = 8 };   // (the picture is made as much larger as it is)
	MMSwaps::FSwap* S = MMSwaps::Add(With, Why);
	if ( !S )
		return nullptr;
	UTexture* T = new(UObject::GetTransientPackage(), NAME_None, RF_Transient) UTexture;
	T->Init(SIDE, SIDE);
	T->PolyFlags = 0;
	T->Palette = new(T, NAME_None, RF_Transient) UPalette;
	T->Palette->Colors.AddZeroed(256);
	T->AddToRoot();   // (nothing the engine knows of has it)
	S->Stand = T;
	return T;
}

// As a frame starts: a texture that has gone with its level is looked for again.
void MMSwapsFrame()
{
	using namespace MMSwaps;
	UBOOL Any = 0;
	for ( INT i = 0; i < Swaps.Num(); i++ )
		if ( Swaps(i)->With.Gone() )
		{
			Swaps(i)->With.Set(Find(Swaps(i)->Of));
			Any = 1;
		}
	if ( Any )
		appMemzero(Seen, sizeof(Seen));
}

// What is drawn with in place of Info: itself, for most. bMasked: it is drawn with holes.
FTextureInfo* MMSwapFor(FTextureInfo* Info, UBOOL bMasked, URenderDevice* RenDev)
{
	using namespace MMSwaps;
	if ( !GMMSwaps || !Info || !Info->Texture || Info->USize < 1 || Info->VSize < 1 )
		return Info;
	UTexture* T = Info->Texture;
	FSeen& E = Seen[((size_t)T >> 5) & 1023];
	if ( E.T != T || E.Name != T->GetFName() )
	{
		E.T = T;
		E.Name = T->GetFName();
		E.S = nullptr;
		for ( INT i = 0; i < Swaps.Num() && !E.S; i++ )
			if ( Swaps(i)->Stand ? Swaps(i)->Stand == T : Is(T, Swaps(i)->What) )
				E.S = Swaps(i);
	}
	FSwap* S = E.S;
	if ( !S )
		return Info;
	if ( S->With.O )
	{
		const FTime Now = RenDev->Viewport->CurrentTime;
		UTexture* N = ((UTexture*)S->With.O)->Get(Now);
		if ( N == T )
			return Info;
		FTextureInfo& O = S->Info;
		N->Lock(O, Now, -1, RenDev);
		FGL::FixCacheID(O, bMasked);
		O.Pan = Info->Pan;
		O.UScale = Info->UScale * Info->USize / Max(O.USize, 1);
		O.VScale = Info->VScale * Info->VSize / Max(O.VSize, 1);
		return &O;
	}
	if ( !S->Pic.Num() )
		return Info;
	FMade* M = Make(*S, Info->USize, Info->VSize);
	FTextureInfo& O = M->Info;
	O = *Info;
	O.Texture = nullptr;
	O.CacheID = M->CacheID;
	O.PaletteCacheID = 0;
	O.Palette = nullptr;
	O.MaxColor = &White;
	O.Format = TEXF_BGRA8;
	O.USize = Info->USize * M->Times;
	O.VSize = Info->VSize * M->Times;
	O.UScale = Info->UScale / M->Times;
	O.VScale = Info->VScale / M->Times;
	O.UClamp = Info->UClamp * M->Times;
	O.VClamp = Info->VClamp * M->Times;
	O.NumMips = M->NumMips;
	O.LOD = 0;
	O.bRealtime = O.bParametric = O.bRealtimeChanged = 0;
	for ( INT i = 0; i < MAX_MIPS; i++ )
		O.Mips[i] = i < M->NumMips ? &M->Mip[i] : nullptr;
	return &O;
}
