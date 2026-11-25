//=============================================================================
// BM_Colours - the plain colours UTMovieMaker paints with: Matte's players,
// bodies and guns, and X-ray's colour looks and ghost outline. Each is a
// small texture of that one colour (Textures\<Name>.pcx), put on a mesh as
// its environment map and drawn unlit, which makes the whole mesh that
// colour, evenly.
//
// The textures are UTMovieMaker.White, UTMovieMaker.Black and so on. Matte never
// makes them black (BM_MatteState.Spare spares UTMovieMaker's own textures),
// and Black is also what it makes black textures look like.
//
// A colour is a number, in this order (the order of the colour lists on the
// tabs, which on the Alpha Matte tab come after its other choices: see
// BM_MatteSettings):
//   0 White, 1 Black, 2 Yellow, 3 Red, 4 Orange, 5 Magenta, 6 Green,
//   7 Cyan, 8 Blue.
//=============================================================================
class BM_Colours extends Object;

#exec TEXTURE IMPORT NAME=White FILE=Textures\White.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Black FILE=Textures\Black.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Yellow FILE=Textures\Yellow.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Red FILE=Textures\Red.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Orange FILE=Textures\Orange.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Magenta FILE=Textures\Magenta.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Green FILE=Textures\Green.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Cyan FILE=Textures\Cyan.pcx MIPS=OFF
#exec TEXTURE IMPORT NAME=Blue FILE=Textures\Blue.pcx MIPS=OFF

const Count = 9;

// The words for a list on a tab, in colour order, split by "|".
static function string Words()
{
	return "White|Black|Yellow|Red|Orange|Magenta|Green|Cyan|Blue";
}

static function int Num()
{
	return Count;
}

static function Texture Tex(int c)
{
	switch (c)
	{
		case 1: return Texture'UTMovieMaker.Black';
		case 2: return Texture'UTMovieMaker.Yellow';
		case 3: return Texture'UTMovieMaker.Red';
		case 4: return Texture'UTMovieMaker.Orange';
		case 5: return Texture'UTMovieMaker.Magenta';
		case 6: return Texture'UTMovieMaker.Green';
		case 7: return Texture'UTMovieMaker.Cyan';
		case 8: return Texture'UTMovieMaker.Blue';
	}
	return Texture'UTMovieMaker.White';
}

// Whether T is one of these (something already painted this frame).
static function bool Ours(Texture T)
{
	local int c;

	if (T == None)
		return false;
	for (c = 0; c < Count; c++)
		if (T == Tex(c))
			return true;
	return false;
}

defaultproperties
{
}
