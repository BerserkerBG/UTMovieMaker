//=============================================================================
// BM_Echo - one echo of the recorder: a mesh that BM_Repeater puts where he was
// a moment ago, as he looked then. It does nothing by itself, touches
// nothing and is in nobody's way; it exists on this machine only. (With a
// gun in its hand an echo is a BM_Body instead.)
//=============================================================================
class BM_Echo extends Actor;

defaultproperties
{
	bHidden=True
	RemoteRole=ROLE_None
	DrawType=DT_Mesh
	bGameRelevant=True
	bCollideActors=False
	bCollideWorld=False
	bBlockActors=False
	bBlockPlayers=False
	bProjTarget=False
}
