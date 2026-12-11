//=============================================================================
// BM_LockBox - the box over the top of a locked tab (BM_Kit.AfterPaint):
// why the tab is locked, in red, and under it Change Video Renderer and
// Change Audio Driver when one of them is what is missing. Always on top
// of the tab's controls, so its buttons take the clicks.
//=============================================================================
class BM_LockBox extends UWindowDialogClientWindow;

var string Text;
var bool bVideo, bAudio;
var UWindowSmallButton VideoBtn, AudioBtn;
var string Lines[12];
var int NumLines;
var float LineH;

function Created()
{
	Super.Created();
	VideoBtn = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 6, 0, 130, 16));
	VideoBtn.SetText("Change Video Renderer");
	VideoBtn.SetFont(F_Normal);
	VideoBtn.bAcceptsFocus = False;
	VideoBtn.SetHelpText("Restarts the game, which then asks which renderer to use.");
	AudioBtn = UWindowSmallButton(CreateControl(class'UWindowSmallButton', 6, 0, 130, 16));
	AudioBtn.SetText("Change Audio Driver");
	AudioBtn.SetFont(F_Normal);
	AudioBtn.bAcceptsFocus = False;
	AudioBtn.SetHelpText("Restarts the game, which then asks which audio driver to use.");
}

// Text in lines that fit, the buttons under them, and the box as tall as that.
function BeforePaint(Canvas C, float X, float Y)
{
	local string Rest, Line, Word;
	local float TW, TH, BX, BY;
	local int Cut;

	Super.BeforePaint(C, X, Y);
	C.Font = Root.Fonts[F_Normal];
	TextSize(C, "Xy", TW, LineH);
	NumLines = 0;
	Rest = Text;
	while (Rest != "" && NumLines < 12)
	{
		Line = "";
		while (Rest != "")
		{
			Cut = InStr(Rest, " ");
			if (Cut < 0)
				Word = Rest;
			else
				Word = Left(Rest, Cut);
			TextSize(C, Line @ Word, TW, TH);
			if (Line != "" && TW > WinWidth - 12)
				break;
			if (Line == "")
				Line = Word;
			else
				Line = Line @ Word;
			if (Cut < 0)
				Rest = "";
			else
				Rest = Mid(Rest, Cut + 1);
		}
		Lines[NumLines++] = Line;
	}
	BX = 6;
	BY = 6 + NumLines * LineH + 4;
	PlaceButton(C, VideoBtn, bVideo, BX, BY);
	PlaceButton(C, AudioBtn, bAudio, BX, BY);
	WinHeight = 6 + NumLines * LineH + 6;
	if (bVideo || bAudio)
		WinHeight += 4 + 16;
}

function PlaceButton(Canvas C, UWindowSmallButton B, bool bShow, out float BX, float BY)
{
	local float TW, TH;

	if (!bShow)
	{
		if (B.bWindowVisible)
			B.HideWindow();
		return;
	}
	TextSize(C, B.Text, TW, TH);
	B.WinLeft = BX;
	B.WinTop = BY;
	B.WinWidth = TW + 16;
	B.WinHeight = 16;
	if (!B.bWindowVisible)
		B.ShowWindow();
	BX += B.WinWidth + 6;
}

function Paint(Canvas C, float X, float Y)
{
	local int i;

	C.DrawColor.R = 120;
	C.DrawColor.G = 20;
	C.DrawColor.B = 20;
	DrawStretchedTexture(C, 0, 0, WinWidth, WinHeight, Texture'UWindow.WhiteTexture');
	C.DrawColor.R = 255;
	C.DrawColor.G = 236;
	C.DrawColor.B = 236;
	DrawStretchedTexture(C, 1, 1, WinWidth - 2, WinHeight - 2, Texture'UWindow.WhiteTexture');
	C.Font = Root.Fonts[F_Normal];
	C.DrawColor.R = 184;
	C.DrawColor.G = 0;
	C.DrawColor.B = 0;
	for (i = 0; i < NumLines; i++)
		ClipText(C, 6, 6 + i * LineH, Lines[i]);
	C.DrawColor.R = 255;
	C.DrawColor.G = 255;
	C.DrawColor.B = 255;
}

function Notify(UWindowDialogControl C, byte E)
{
	Super.Notify(C, E);
	if (BM_Kit(ParentWindow) == None)
		return;
	if (E == DE_Click && C == VideoBtn)
		BM_Kit(ParentWindow).ChangeDriver("-changevideo");
	else if (E == DE_Click && C == AudioBtn)
		BM_Kit(ParentWindow).ChangeDriver("-changesound");
	else if (E == DE_MouseMove || E == DE_MouseEnter)
		BM_Kit(ParentWindow).ToolTip(C.HelpText);
}
