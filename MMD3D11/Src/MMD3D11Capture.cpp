/*=============================================================================
	MMD3D11Capture.cpp: MMD3D11's side of the takes and live recordings
	(MMOpenGL's MM_Capture.cpp, built into MMD3D11).

	A frame is read back the way MMOpenGL reads it with a PBO: right before
	Present, the back buffer - the finished picture, brightness and gamma
	included - is copied into a staging texture on the graphics card
	(MMRead::Copy, which does not wait); a later frame maps it and copies
	the rows out (MMRead::Take, or Map and the writer's copy thread for a
	live recording). The rows go out bottom-up, as OpenGL gives them, which
	is what the writers (MM_Encoders.cpp, MM_Video.cpp) take.
=============================================================================*/

#include "Precomp.h"
#include "MMD3D11RenderDevice.h"
#include "MMShared.h"
#include <string.h>

UMMD3D11RenderDevice* GMMD3D11 = nullptr;

namespace MMRead
{
	static const int Sets = 2, Slots = 3;
	static ID3D11Texture2D* Tex[Sets][Slots] = {};
	static UINT  TexW[Sets][Slots] = {}, TexH[Sets][Slots] = {};
	static DXGI_FORMAT TexFormat[Sets][Slots] = {};
	static bool  Mapped[Sets][Slots] = {};

	static bool Ok(int Set, int i)
	{
		return Set >= 0 && Set < Sets && i >= 0 && i < Slots && GMMD3D11 && GMMD3D11->Device && GMMD3D11->Context;
	}

	bool Copy(int Set, int i, int W, int H)
	{
		// with MOVIERES in a take, the picture drawn for it (MMResPresent); else the back buffer
		ID3D11Texture2D* Source = nullptr;
		if (GMMD3D11)
			Source = (Set == 0 && GMMD3D11->MMResDrawn && GMMD3D11->MMResTex) ? GMMD3D11->MMResTex.get() : GMMD3D11->BackBuffer.get();
		if (!Ok(Set, i) || !Source)
			return false;
		D3D11_TEXTURE2D_DESC Back = {};
		Source->GetDesc(&Back);
		// (a frame of another size is not read)
		if ((int)Back.Width != W || (int)Back.Height != H || Back.SampleDesc.Count != 1)
			return false;
		if (Mapped[Set][i])
		{
			GMMD3D11->Context->Unmap(Tex[Set][i], 0);
			Mapped[Set][i] = false;
		}
		if (!Tex[Set][i] || TexW[Set][i] != Back.Width || TexH[Set][i] != Back.Height || TexFormat[Set][i] != Back.Format)
		{
			if (Tex[Set][i])
				Tex[Set][i]->Release();
			Tex[Set][i] = nullptr;
			D3D11_TEXTURE2D_DESC Desc = {};
			Desc.Width = Back.Width;
			Desc.Height = Back.Height;
			Desc.MipLevels = 1;
			Desc.ArraySize = 1;
			Desc.Format = Back.Format;
			Desc.SampleDesc.Count = 1;
			Desc.Usage = D3D11_USAGE_STAGING;
			Desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			if (FAILED(GMMD3D11->Device->CreateTexture2D(&Desc, nullptr, &Tex[Set][i])))
			{
				Tex[Set][i] = nullptr;
				return false;
			}
			TexW[Set][i] = Back.Width;
			TexH[Set][i] = Back.Height;
			TexFormat[Set][i] = Back.Format;
		}
		GMMD3D11->Context->CopyResource(Tex[Set][i], Source);
		return true;
	}

	int Map(int Set, int i, bool Wait, const void** Data, int* Pitch)
	{
		if (!Ok(Set, i) || !Tex[Set][i])
			return -1;
		if (!Mapped[Set][i])
		{
			D3D11_MAPPED_SUBRESOURCE M = {};
			const HRESULT R = GMMD3D11->Context->Map(Tex[Set][i], 0, D3D11_MAP_READ, Wait ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT, &M);
			if (R == DXGI_ERROR_WAS_STILL_DRAWING)
				return 0;
			if (FAILED(R) || !M.pData)
				return -1;
			Mapped[Set][i] = true;
			*Data = M.pData;
			*Pitch = (int)M.RowPitch;
			return 1;
		}
		// (mapped already: mapped again for its pointer)
		GMMD3D11->Context->Unmap(Tex[Set][i], 0);
		Mapped[Set][i] = false;
		return Map(Set, i, Wait, Data, Pitch);
	}

	void Unmap(int Set, int i)
	{
		if (Ok(Set, i) && Tex[Set][i] && Mapped[Set][i])
			GMMD3D11->Context->Unmap(Tex[Set][i], 0);
		if (Set >= 0 && Set < Sets && i >= 0 && i < Slots)
			Mapped[Set][i] = false;
	}

	bool Take(int Set, int i, uint8_t* Out, int W, int H)
	{
		if (!Ok(Set, i) || !Tex[Set][i] || (int)TexW[Set][i] != W || (int)TexH[Set][i] != H)
			return false;
		const void* Data = nullptr;
		int Pitch = 0;
		if (Map(Set, i, true, &Data, &Pitch) != 1)
			return false;
		const size_t Row = (size_t)W * 4;
		for (int y = 0; y < H; y++)
			memcpy(Out + (size_t)(H - 1 - y) * Row, (const uint8_t*)Data + (size_t)y * Pitch, Row);
		Unmap(Set, i);
		// B8G8R8A8 (not what MMD3D11 makes, but a swap chain can be): to RGBA
		if (TexFormat[Set][i] == DXGI_FORMAT_B8G8R8A8_UNORM)
			for (size_t p = 0; p < (size_t)W * H; p++)
			{
				const uint8_t B = Out[p * 4];
				Out[p * 4] = Out[p * 4 + 2];
				Out[p * 4 + 2] = B;
			}
		return true;
	}

	void Release(int Set)
	{
		for (int s = 0; s < Sets; s++)
		{
			if (Set >= 0 && s != Set)
				continue;
			for (int i = 0; i < Slots; i++)
			{
				if (Tex[s][i])
				{
					if (Mapped[s][i] && GMMD3D11 && GMMD3D11->Context)
						GMMD3D11->Context->Unmap(Tex[s][i], 0);
					Tex[s][i]->Release();
				}
				Tex[s][i] = nullptr;
				Mapped[s][i] = false;
				TexW[s][i] = TexH[s][i] = 0;
			}
		}
	}
}

// MMOpenGL's development switches (MM_Dev.cpp); none in MMD3D11.
INT MMDevInt(const wchar_t*, INT Default)
{
	return Default;
}
