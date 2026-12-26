//=============================================================================
// BM_CloseBox - an X like the one that closes a window, for something else to be
// taken away with. It looks as the menu skin has the window's own, whichever that
// is: the picture is taken from there.
//=============================================================================
class BM_CloseBox extends UWindowButton;

function BeforePaint(Canvas C, float X, float Y)
{
	local UWindowFramedWindow F;
	local UWindowButton B;

	Super.BeforePaint(C, X, Y);
	F = UWindowFramedWindow(GetParent(class'UWindowFramedWindow'));
	if (F == None || F.CloseBox == None)
		return;
	B = F.CloseBox;
	bUseRegion = B.bUseRegion;
	RegionScale = B.RegionScale;
	UpTexture = B.UpTexture;
	DownTexture = B.DownTexture;
	OverTexture = B.OverTexture;
	DisabledTexture = B.UpTexture;
	UpRegion = B.UpRegion;
	DownRegion = B.DownRegion;
	OverRegion = B.OverRegion;
	DisabledRegion = B.UpRegion;
	WinWidth = B.WinWidth;
	WinHeight = B.WinHeight;
}

defaultproperties
{
}
