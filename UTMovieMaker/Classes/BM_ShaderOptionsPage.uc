//=============================================================================
// BM_ShaderOptionsPage - a custom shader's settings (BM_ShaderOptions), with scroll
// bars when the window is too small for all of them.
//
// It can be scrolled to a place that is there only once the settings have been laid
// out: where the page before this one was (Back), or the end (ToEnd). So that is done
// in the first few pictures the bar is up.
//=============================================================================
class BM_ShaderOptionsPage extends UWindowScrollingDialogClient;

var float Back, BackH;
var int BackLeft, ToEnd;        // pictures it is still tried in

function BeforePaint(Canvas C, float X, float Y)
{
	Super.BeforePaint(C, X, Y);
	if (ToEnd > 0)
	{
		ToEnd--;
		if (bShowVertSB)
			PutAt(VertSB.MaxPos, HorizSB.Pos);
	}
	else if (BackLeft > 0)
	{
		BackLeft--;
		PutAt(Back, BackH);
		if (VertSB.Pos == Back && HorizSB.Pos == BackH)
			BackLeft = 0;
	}
}

function PutAt(float V, float H)
{
	if (bShowVertSB)
		VertSB.Pos = V;
	if (bShowHorizSB)
		HorizSB.Pos = H;
	VertSB.CheckRange();
	HorizSB.CheckRange();
	ClientArea.WinTop = -VertSB.Pos;
	ClientArea.WinLeft = -HorizSB.Pos;
}

defaultproperties
{
	ClientClass=Class'BM_ShaderOptions'
}
