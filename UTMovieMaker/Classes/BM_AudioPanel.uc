//=============================================================================
// BM_AudioPanel - the Audio Settings tab: how the MMOpenAL audio driver
// mixes - headphones (HRTF, with one of its two data sets) or speakers, the
// volumes, the game's sounds, the music, and the rooms' reverb. Its settings
// are MMOpenAL's own (its section of UnrealTournament.ini), read and written
// with get and set; the announcer's volume is the game's own
// (Botpack.TournamentPlayer, in User.ini). The volumes, the Sounds
// section's rows but Sound channels, and the music's speaker angle are used
// by the driver as it plays, so they are heard at once; the rest a moment
// later, when the tab has MMOpenAL start the sound again with them
// (MOVIEAUDIO APPLY). While a take records the tab is locked: a take mixes
// with every sound channel the driver has, and its settings are saved as
// they were. With another audio driver in use the tab is locked, and says
// so at its top with Change (see BM_Kit.AddDriverNote).
//=============================================================================
class BM_AudioPanel extends BM_Kit;

const DEV = "MMOpenAL.MMOpenALSubsystem";
const PLAYER = "Botpack.TournamentPlayer";

// rows
const R_Width = 1;
const R_Reverb = 2;
const R_Sound = 3;
const R_Speech = 4;
const R_Music = 5;
const R_Doppler = 6;
const R_Channels = 7;
const R_PanSep = 8;
const R_Angle = 9;
const R_Announcer = 10;
const R_Ambience = 12;

// lists
const P_Mix = 1;
const P_Direction = 3;
const P_Smooth = 4;

var UWindowCheckbox CbEqualize, CbMuffle, CbMusicDirect, CbReverbOn, CbOldReverb;
var UWindowSmallButton BDefaults;
var bool bOurs;                 // the audio driver is MMOpenAL
var bool bRead;                 // its settings have been read
var bool bTaking;               // a take is recording
var int AskWait;                // frames until the driver is asked again
var int ApplyWait;              // frames until a change is applied (0: none waiting)

// MMOpenAL's settings, as read
var bool bHeadphones;           // StereoMode HRTF (else Panpot)
var bool bStrong;               // which HRTF data set (HRTFSet)
var float SoundVol, SpeechVol, MusicVol;   // SoundVolume, SpeechVolume, MusicVolume, 0-255
var float Announcer;            // the game's AnnouncerVolume, 0-4
var bool bEqualize;             // EqualizeSounds
var float Ambience;             // MapAmbience, percent, 0-100
var float Doppler;              // DopplerFactor / 0.01 (the driver's default)
var bool bMuffle;               // bSoundAttenuate
var float Channels;             // EffectsChannels
var bool bMusicDirect;
var float MusicWidth;           // MusicStereoMix, 0-100
var float Angle;                // MusicStereoAngle, degrees
var float PanSep;               // MusicPanSeparation, 0-100
var int Smooth;                 // MusicInterpolation: nearest, linear, spline
var bool bReverbOn;             // UseReverb
var bool bOldReverb;            // EmulateOldReverb
var float Reverb;               // ReverbIntensity (and OldReverbIntensity), 0-2

function Created()
{
	Super.Created();

	AddDriverNote("AudioDevice", DEV, "MMOpenAL audio driver", "-changesound");
	AddHead("Stereo");
	AddPick(P_Mix, "Mix for", "Headphones (HRTF)|Speakers (stereo)",
		"Headphones = 3D sound that follows where each sound is. Speakers = plain stereo panning.");
	AddPick(P_Direction, "Directional sound", "Normal|Strong",
		"Controls how much a sound to one side is quieter in the other ear.");

	AddHead("Volume");
	AddRow(R_Sound, "Sounds", 0.0, 255.0, 0.0, 255.0,
		"Control the game's sounds volume.");
	SetWhole(R_Sound, 1);
	AddRow(R_Speech, "Speech", 0.0, 255.0, 0.0, 255.0,
		"Volume of voices, like voice taunts and orders.");
	SetWhole(R_Speech, 1);
	AddRow(R_Announcer, "Announcer", 0.0, 4.0, 0.0, 4.0,
		"Volume of the announcer and game messages.");
	SetWhole(R_Announcer, 1);
	RowById(R_Announcer).Quantum = 1.0;
	AddRow(R_Music, "Music", 0.0, 255.0, 0.0, 255.0,
		"Control the game's music volume.");
	SetWhole(R_Music, 1);

	AddHead("Sounds");
	CbEqualize = AddCheck("Equalize sounds",
		"Equalize loud and quiet sounds. Overall loudness stays the same.");
	AddRow(R_Ambience, "Map ambience", 0.0, 100.0, 0.0, 100.0,
		"Control the volume of ambient sounds in levels.");
	SetWhole(R_Ambience, 1);
	AddRow(R_Doppler, "Doppler", 0.0, 10.0, 0.0, 10.0,
		"Controls how much the pitch of passing sounds bends.");
	CbMuffle = AddCheck("Muffle sounds behind walls and underwater",
		"Makes sounds out of sight quieter and duller, and all sounds duller underwater.");
	AddRow(R_Channels, "Sound channels", 8.0, 256.0, 8.0, 256.0,
		"Maximum number of sounds that can play at once.");
	SetWhole(R_Channels, 1);

	AddHead("Music");
	CbMusicDirect = AddCheck("True stereo music",
		"Plays the music's own stereo straight to your ears, for clearer and richer sound.");
	AddRow(R_Angle, "Speaker angle", 0.0, 90.0, 0.0, 90.0,
		"Angle of the music's two virtual speakers, left and right of straight ahead. Needs True stereo music off.");
	SetWhole(R_Angle, 1);
	AddRow(R_Width, "Stereo width", 0.0, 100.0, 0.0, 100.0,
		"Controls how far apart the music's instruments are panned.");
	SetWhole(R_Width, 1);
	AddRow(R_PanSep, "Pan separation", 0.0, 100.0, 0.0, 100.0,
		"Spreads out songs that don't pan their own channels.");
	SetWhole(R_PanSep, 1);
	AddPick(P_Smooth, "Smoothing", "None|Linear|Spline",
		"Controls how instruments are played back between samples. Spline = smoothest. None = rough, like old sound cards.");

	AddHead("Rooms");
	CbReverbOn = AddCheck("Reverb",
		"Turns on echo in rooms where the level defines one.");
	CbOldReverb = AddCheck("Old reverb for zones without a preset",
		"Creates an echo for zones that only have UT's old echo settings. Off = no echo there.");
	AddRow(R_Reverb, "Reverb (%)", 0.0, 200.0, 0.0, 200.0,
		"Controls how strong the echo is.");
	SetWhole(R_Reverb, 1);
	NextY += 6;
	BDefaults = AddButton("Reset to Defaults", "Reset to default settings on the current tab.");
	AddNote();
	Built();
}

//-----------------------------------------------------------------------------
// MMOpenAL's settings

function string GetDev(string Prop)
{
	if (GetPlayerOwner() == None)
		return "";
	return GetPlayerOwner().ConsoleCommand("get" @ DEV @ Prop);
}

function SetDev(string Prop, string V)
{
	if (GetPlayerOwner() != None)
		GetPlayerOwner().ConsoleCommand("set" @ DEV @ Prop @ V);
}

function bool IsTrue(string Prop)
{
	return GetDev(Prop) ~= "True";
}

// A list setting the game gives as its word (an enum's name) or its number.
function int GetDevPick(string Prop, string Words)
{
	local string S;
	local int i;

	S = GetDev(Prop);
	for (i = 0; Word(Words, i) != ""; i++)
		if (S ~= Word(Words, i))
			return i;
	return int(S);
}

function ReadDev()
{
	bHeadphones = GetDev("StereoMode") ~= "HRTF";
	bStrong = InStr(Caps(GetDev("HRTFSet")), "STRONG") >= 0;
	SoundVol = FClamp(float(GetDev("SoundVolume")), 0.0, 255.0);
	SpeechVol = FClamp(float(GetDev("SpeechVolume")), 0.0, 255.0);
	MusicVol = FClamp(float(GetDev("MusicVolume")), 0.0, 255.0);
	if (GetPlayerOwner() != None)
		Announcer = FClamp(float(GetPlayerOwner().ConsoleCommand("get" @ PLAYER @ "AnnouncerVolume")), 0.0, 4.0);
	bEqualize = IsTrue("EqualizeSounds");
	Ambience = FClamp(float(GetDev("MapAmbience")), 0.0, 100.0);
	Doppler = FClamp(float(GetDev("DopplerFactor")) / 0.01, 0.0, 10.0);
	bMuffle = IsTrue("bSoundAttenuate");
	Channels = FClamp(float(GetDev("EffectsChannels")), 8.0, 256.0);
	bMusicDirect = IsTrue("MusicDirect");
	MusicWidth = FClamp(float(GetDev("MusicStereoMix")), 0.0, 100.0);
	Angle = FClamp(float(GetDev("MusicStereoAngle")), 0.0, 90.0);
	PanSep = FClamp(float(GetDev("MusicPanSeparation")), 0.0, 100.0);
	Smooth = Clamp(GetDevPick("MusicInterpolation", "NEAREST|LINEAR|SPLINE"), 0, 2);
	bReverbOn = IsTrue("UseReverb");
	bOldReverb = IsTrue("EmulateOldReverb");
	Reverb = FClamp(float(GetDev("ReverbIntensity")), 0.0, 2.0);
	bRead = true;
}

// Everything written and saved; bRestart: heard once MMOpenAL starts the
// sound again with it (see ApplyWait), else at once. Speech always has its
// own volume, and the music plays (its volume can be 0).
function WriteDev(bool bRestart)
{
	local string Set;

	if (bHeadphones)
		SetDev("StereoMode", "HRTF");
	else
		SetDev("StereoMode", "Panpot");
	Set = "MovieMaker HRTF";
	if (bStrong)
		Set = Set @ "Strong";
	SetDev("HRTFSet", Set);
	SetDev("SoundVolume", string(int(SoundVol)));
	SetDev("SpeechVolume", string(int(SpeechVol)));
	SetDev("MusicVolume", string(int(MusicVol)));
	SetDev("UseSpeechVolume", "True");
	SetDev("UseDigitalMusic", "True");
	SetDev("EqualizeSounds", string(bEqualize));
	SetDev("MapAmbience", string(int(Ambience)));
	SetDev("DopplerFactor", string(Doppler * 0.01));
	SetDev("bSoundAttenuate", string(bMuffle));
	SetDev("EffectsChannels", string(int(Channels)));
	SetDev("MusicDirect", string(bMusicDirect));
	SetDev("MusicStereoMix", string(int(MusicWidth)));
	SetDev("MusicStereoAngle", string(int(Angle)));
	SetDev("MusicPanSeparation", string(int(PanSep)));
	SetDev("MusicInterpolation", string(Smooth));
	SetDev("UseReverb", string(bReverbOn));
	SetDev("EmulateOldReverb", string(bOldReverb));
	SetDev("ReverbIntensity", string(Reverb));
	SetDev("OldReverbIntensity", string(Reverb));
	if (GetPlayerOwner() != None)
	{
		GetPlayerOwner().ConsoleCommand("saveconfig" @ DEV);
		GetPlayerOwner().ConsoleCommand("set" @ PLAYER @ "AnnouncerVolume" @ int(Announcer));
		GetPlayerOwner().ConsoleCommand("saveconfig" @ PLAYER);
	}
	if (bRestart)
		ApplyWait = 20;
}

// A change from the tab: written, unless a take is recording.
function Changed(bool bRestart)
{
	if (bOurs && bRead && !bTaking)
		WriteDev(bRestart);
}

//-----------------------------------------------------------------------------
// The tab

function float Get(int Id)
{
	switch (Id)
	{
		case R_Width: return MusicWidth;
		case R_Reverb: return Reverb * 100.0;
		case R_Sound: return SoundVol;
		case R_Speech: return SpeechVol;
		case R_Music: return MusicVol;
		case R_Announcer: return Announcer;
		case R_Ambience: return Ambience;
		case R_Doppler: return Doppler;
		case R_Channels: return Channels;
		case R_PanSep: return PanSep;
		case R_Angle: return Angle;
	}
	return 0;
}

function Put(int Id, float V)
{
	local float W;

	if (bTaking)
		return;
	W = float(int(V + 0.5));
	switch (Id)
	{
		case R_Width: MusicWidth = FClamp(W, 0.0, 100.0); break;
		case R_Reverb: Reverb = FClamp(W / 100.0, 0.0, 2.0); break;
		case R_Sound: SoundVol = FClamp(W, 0.0, 255.0); break;
		case R_Speech: SpeechVol = FClamp(W, 0.0, 255.0); break;
		case R_Music: MusicVol = FClamp(W, 0.0, 255.0); break;
		case R_Announcer: Announcer = FClamp(W, 0.0, 4.0); break;
		case R_Ambience: Ambience = FClamp(W, 0.0, 100.0); break;
		case R_Doppler: Doppler = FClamp(V, 0.0, 10.0); break;
		case R_Channels: Channels = FClamp(W, 8.0, 256.0); break;
		case R_PanSep: PanSep = FClamp(W, 0.0, 100.0); break;
		case R_Angle: Angle = FClamp(W, 0.0, 90.0); break;
	}
	Changed(!(Id == R_Sound || Id == R_Speech || Id == R_Music || Id == R_Announcer || Id == R_Ambience || Id == R_Doppler || Id == R_Angle));
}

function int GetPick(int Id)
{
	switch (Id)
	{
		case P_Mix: return int(!bHeadphones);
		case P_Direction: return int(bStrong);
		case P_Smooth: return Smooth;
	}
	return 0;
}

function PutPick(int Id, int V)
{
	if (bTaking)
		return;
	switch (Id)
	{
		case P_Mix: bHeadphones = (V == 0); break;
		case P_Direction: bStrong = (V == 1); break;
		case P_Smooth: Smooth = Clamp(V, 0, 2); break;
	}
	Changed(true);
}

// (MMOpenAL's settings are saved by WriteDev.)
function Save()
{
}

function SyncMore()
{
	local string S;

	if (GetPlayerOwner() == None)
		return;
	if (AskWait <= 0)
	{
		S = GetPlayerOwner().ConsoleCommand("MOVIEAUDIO");
		bOurs = InStr(S, "MMOpenAL:") == 0;
		bTaking = bOurs && InStr(S, "recording") >= 0;
		AskWait = 30;
		// read once, and not during a take (it changes the sound channels)
		if (bOurs && !bRead && !bTaking)
			ReadDev();
	}
	else
		AskWait--;
	// a change waiting is applied once nothing has changed for a moment
	if (ApplyWait > 0 && !bTaking)
	{
		ApplyWait--;
		if (ApplyWait == 0)
			GetPlayerOwner().ConsoleCommand("MOVIEAUDIO APPLY");
	}
	SyncCheck(CbEqualize, bEqualize);
	SyncCheck(CbMuffle, bMuffle);
	SyncCheck(CbMusicDirect, bMusicDirect);
	SyncCheck(CbReverbOn, bReverbOn);
	SyncCheck(CbOldReverb, bOldReverb);
	// settings that only mean something with others
	LockPick(P_Direction, !bHeadphones);
	LockRow(R_Angle, bMusicDirect);
	LockRow(R_Reverb, !bReverbOn);
	bAllOff = !bOurs || bTaking || !bRead;
	OffWhy = "";
	if (!bOurs && !bTaking)
		OffWhy = class'MM_Core'.static.WhyLocked(GetPlayerOwner(), "Audio Settings", true, false);
	if (Note == None)
		return;
	if (bTaking)
		S = "A take is recording: these settings can be changed after it.";
	else
		S = "";
	Note.SetText(S);
	Note.SetTextColor(Red);
}

function Act(UWindowDialogControl C, byte E)
{
	if (bTaking || !bRead)
		return;
	if (E == DE_Click && C == BDefaults)
	{
		bHeadphones = true;
		bStrong = true;
		SoundVol = 128;
		SpeechVol = 128;
		MusicVol = 0;
		Announcer = 2;
		bEqualize = false;
		Ambience = 100;
		Doppler = 1.0;
		bMuffle = false;
		Channels = 64;
		bMusicDirect = true;
		MusicWidth = 70;
		Angle = 30;
		PanSep = 50;
		Smooth = 2;
		bReverbOn = true;
		bOldReverb = true;
		Reverb = 1.0;
		Changed(true);
		return;
	}
	if (E != DE_Change)
		return;
	if (C == CbEqualize)
	{
		bEqualize = CbEqualize.bChecked;
		Changed(false);
	}
	else if (C == CbMuffle)
	{
		bMuffle = CbMuffle.bChecked;
		Changed(false);
	}
	else if (C == CbMusicDirect)
	{
		bMusicDirect = CbMusicDirect.bChecked;
		Changed(true);
	}
	else if (C == CbReverbOn)
	{
		bReverbOn = CbReverbOn.bChecked;
		Changed(true);
	}
	else if (C == CbOldReverb)
	{
		bOldReverb = CbOldReverb.bChecked;
		Changed(true);
	}
}

function float RowDefault(int Id)
{
	switch (Id)
	{
		case R_Width: return 70;
		case R_Reverb: return 100;
		case R_Sound: return 128;
		case R_Speech: return 128;
		case R_Music: return 0;
		case R_Announcer: return 2;
		case R_Ambience: return 100;
		case R_Doppler: return 1;
		case R_Channels: return 64;
		case R_PanSep: return 50;
		case R_Angle: return 30;
	}
	return NoDefault;
}

function int PickDefault(int Id)
{
	if (Id == P_Smooth)
		return 2;
	if (Id == P_Direction)
		return 1;
	return 0;
}

defaultproperties
{
}
