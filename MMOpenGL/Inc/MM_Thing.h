/*=============================================================================
	MM_Thing.h: something of the engine's that is held on to from one picture to
	the next, by the replacements of custom shaders (MM_Swaps.cpp, MM_Meshes.cpp).

	What is in memory is cleared away with its level. So each picture it is seen to
	that it is still there, by its place in the engine's list of all there is.
=============================================================================*/
#pragma once

struct FMMThing
{
	struct FPlace : public FObjectIterator
	{
		FPlace(INT i) { Index = i; }
	};
	UObject* O;
	INT      Index;
	FName    Name;
	FMMThing() : O(nullptr), Index(INDEX_NONE), Name(NAME_None) {}
	void Set(UObject* New)
	{
		O = New;
		Index = New ? New->GetIndex() : INDEX_NONE;
		Name = New ? New->GetFName() : FName(NAME_None);
	}
	UBOOL Gone() const
	{
		if ( !O )
			return 0;
		FPlace P(Index);
		return *P != O || O->GetFName() != Name;
	}
};
