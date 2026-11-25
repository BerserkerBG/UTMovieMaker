//=============================================================================
// BM_Shots - what each of UT's weapons puts in the air, for X-ray's
// Projectiles rows: its projectiles, beams, trails and explosions. Found by
// going through Botpack's code from each weapon to every class it (and what
// it fires, and what that makes) spawns, and then cut down to those:
// - no wall hits: the bullet hits of the enforcer, minigun, sniper rifle,
//   impact hammer and chainsaw (with their sparks, smoke puffs and wall
//   chips), the sparks of flak chunks and the pulse gun's hit glow;
// - no shell cases;
// - no splashes in water;
// - no decals (scorch marks, bullet holes), which are painted on the walls.
// What a weapon explodes with stays: the shock rifle's rings, the flak
// slug's and the rocket's explosions, the bio rifle's and the ripper's
// bursts, the redeemer's blast. The enforcer, sniper rifle, impact hammer
// and chainsaw have nothing left, and are not in the list. The minigun has
// its tracers: the lines its bullets draw through the air.
//
// The smoke puff of a bullet hit is also what some rockets leave behind:
// it is one class, so it is in no list.
//
// Each class is matched as it is, not with the classes made from it. A
// mod's weapon is in none of these lists, but its projectiles are in All
// weapons, which takes every projectile there is but shell cases.
//
// Weapon 0 is All weapons (see BM_XRay.IsShot); 1 to 10 as in Words.
//=============================================================================
class BM_Shots extends Object;

const NumWeapons = 10;

// The words for the list on the X-ray tab, split by "|".
static function string Words()
{
	return "All weapons|Bio Rifle|Shock Rifle|Enhanced Shock Rifle|Pulse Gun|Ripper|Minigun|Flak Cannon|Rocket Launcher|Redeemer|Translocator";
}

static function int Num()
{
	return NumWeapons;
}

// Weapon W's classes (1 to NumWeapons), as Package.Class, split by spaces.
static function string Classes(int W)
{
	switch (W)
	{
		case 1: return "Botpack.UT_BioGel Botpack.BioGlob Botpack.BioSplash" @
				"Botpack.UT_GreenGelPuff UnrealShare.GreenBlob"; // Bio Rifle
		case 2: return "Botpack.ShockBeam Botpack.ShockProj Botpack.ShockExplo" @
				"Botpack.ShockrifleWave Botpack.UT_RingExplosion" @
				"Botpack.UT_RingExplosion3 Botpack.UT_RingExplosion4" @
				"Botpack.UT_RingExplosion5 Botpack.UT_ComboRing"; // Shock Rifle
		case 3: return "Botpack.SuperShockBeam Botpack.SuperShockExplo" @
				"Botpack.UT_SuperRing Botpack.UT_SuperRing2" @
				"Botpack.UT_SpriteBallChild Botpack.ShockBeam Botpack.ShockProj" @
				"Botpack.ShockExplo Botpack.ShockrifleWave Botpack.UT_RingExplosion" @
				"Botpack.UT_RingExplosion3 Botpack.UT_RingExplosion4" @
				"Botpack.UT_RingExplosion5 Botpack.UT_ComboRing"; // Enhanced Shock Rifle
		case 4: return "Botpack.PlasmaSphere Botpack.PBolt Botpack.StarterBolt" @
				"Botpack.PlasmaCap"; // Pulse Gun
		case 5: return "Botpack.Razor2 Botpack.Razor2Alt Botpack.RipperPulse"; // Ripper
		case 6: return "Botpack.MTracer"; // Minigun
		case 7: return "Botpack.UTChunk Botpack.UTChunk1 Botpack.UTchunk2 Botpack.UTChunk3" @
				"Botpack.UTChunk4 Botpack.ChunkTrail Botpack.flakslug" @
				"Botpack.UT_FlameExplosion"; // Flak Cannon
		case 8: return "Botpack.RocketMk2 Botpack.UT_SeekingRocket Botpack.UT_Grenade" @
				"Botpack.RocketTrail Botpack.UTSmokeTrail Botpack.LightSmokeTrail" @
				"Botpack.UT_SpriteBallExplosion Botpack.UT_SpriteBallChild" @
				"Botpack.UT_BlackSmoke"; // Rocket Launcher
		case 9: return "Botpack.WarShell Botpack.GuidedWarShell Botpack.RedeemerTrail" @
				"Botpack.UTSmokeTrail Botpack.LightSmokeTrail Botpack.ShockWave" @
				"Botpack.WarExplosion Botpack.WarExplosion2"; // Redeemer
		case 10: return "Botpack.TranslocatorTarget Botpack.TranslocGlow" @
				"Botpack.TranslocBlue Botpack.TranslocGold Botpack.TranslocGreen" @
				"Botpack.TranslocOutEffect UnrealShare.Electricity"; // Translocator
	}
	return "";
}

defaultproperties
{
}
