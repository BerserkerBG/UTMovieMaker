//=============================================================================
// BM_WornItem - a line of BM_WornList: a texture, or whose the ones below it are.
//=============================================================================
class BM_WornItem extends UWindowListBoxItem;

var bool bHead;
var string Says;                // what names the texture (or whose they are)
var string Path, Where;         // the texture itself, and where it is on him
var texture Pic;
var bool bLooked;               // Pic has been looked for

defaultproperties
{
}
