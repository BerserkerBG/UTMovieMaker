// Shockwaves
// Rockets, flak balls, ripper blades that blow up and shock combos send a wave
// through the air that bends what is behind it and splits its colours, as thick
// glass does. It runs along walls and floors too.

//@title Shockwaves
//@list mmCovers = 0 items="World|Whole picture" label="Covers" help="World leaves the HUD as it is. Whole picture changes it too."
//@section The wave
//@slider POWER = 1.0    min=0 max=5 step=0.05     label="Bend"       help="How far the wave bends the picture."
//@slider RGB = 1.0      min=0 max=5 step=0.05     label="RGB split"  help="How far red, green and blue come apart."
//@slider BRIGHT = 0.10  min=0 max=1 step=0.01     label="Brightness" help="How bright the wave is."
//@slider LASTS = 0.55   min=0.1 max=4 step=0.05   label="Seconds"    help="How long a wave lasts, large or small."
//@slider REACH = 420    min=50 max=2000 step=10   label="Reach"      help="How far it runs. A player is 78 high."
//@slider WIDTH = 1.0    min=0.2 max=5 step=0.05   label="Thickness"  help="How thick the wave is."
//@check GUN = off                                 label="Weapon too" help="The wave bends the weapon in hand as well."
//@check MINE = off                                label="Only the watched player" help="Only the shots of the player you watch. In the free camera everybody's count."
//@section How strong, for each weapon
//@slider ROCKET = 1.0   min=0 max=6 step=0.1  label="Rocket, grenade" help="0 = none."
//@slider FLAK = 0.9     min=0 max=6 step=0.1  label="Flak ball"       help="0 = none."
//@slider RIPPER = 0.7   min=0 max=6 step=0.1  label="Ripper explosion" help="0 = none."
//@slider COMBO = 1.6    min=0 max=6 step=0.1  label="Shock combo"     help="0 = none."
//@slider NUKE = 4.0     min=0 max=6 step=0.1  label="Redeemer"        help="0 = none."
//@test rocket grenade flak ripper combo redeemer

// How strong a hit's wave is: see mmHitKind in the ReadMe.
float howStrong(int kind)
{
    if (kind == 1 || kind == 2) return ROCKET;
    if (kind == 3) return FLAK;
    if (kind == 6) return RIPPER;
    if (kind == 11) return COMBO;
    if (kind == 9) return NUKE;
    return 0.0;
}

// How far a wave has come. A strong one goes further in the same time. One that
// would run past the camera stays ahead of it, so it is in the picture until its
// time is over.
float howFar(float size, float k, float away)
{
    float reach = REACH * size, most = max(away * 0.92, 40.0);
    return reach / sqrt(sqrt(1.0 + pow(reach / most, 4.0))) * k * (2.0 - k);
}

// One wave: its middle as seen from the camera, how far it has come, how thick
// it is, and how much of it is left.
struct Wave { vec3 mid; float come, thick, left; };

// What a wave does to a thing seen along ray and that far away: how far it
// moves it on the picture, and in .z how much of the wave is there.
vec3 bent(Wave w, vec3 ray, float depth)
{
    // the wave is a ball that grows; how near does the line of sight come to its skin?
    vec3 way = normalize(ray), at = way * clamp(dot(w.mid, way), 0.0, depth * length(ray));
    float d = (length(at - w.mid) - w.come) / w.thick;
    d *= d > 0.0 ? 2.0 : 0.9;                    // sharp in front, a longer tail behind
    float much = exp(-d * d) * w.left;
    // which way is outwards there, on the picture?
    vec3 out3 = normalize(at - w.mid + 0.001);
    vec2 out2 = vec2(dot(out3, mmRight), dot(out3, mmUp)) - vec2(dot(ray, mmRight), dot(ray, mmUp)) * dot(out3, mmAhead);
    return vec3(out2 * much * w.thick * 0.7 * POWER / max(dot(at, mmAhead), 60.0) * 0.5 / mmView, much);
}

// What all the waves do to what is seen at uv.
vec3 moved(vec2 uv)
{
    vec3 ray = mmRay(uv), way = normalize(ray), all = vec3(0.0);
    float depth = mmDepth(uv);
    for (int i = 0; i < mmHits; i++)
    {
        float size = sqrt(howStrong(mmHitKind(i))), k = mmHitAge(i) / LASTS;
        if (size == 0.0 || k > 1.0 || (MINE && !mmHitWatched(i)))
            continue;
        vec3 mid = mmHitPos(i) - mmCamera;
        Wave w = Wave(mid, howFar(size, k, length(mid)), (40.0 + 80.0 * k) * size * WIDTH, (1.0 - k) * (1.0 + 0.5 * k));

        // How far the wave moves a thing depends on how far away that is, and
        // that jumps at the edge of a wall or a player. The picture would
        // tear there. So it is the average over a round spot that counts, as
        // wide as the wave moves things, and the edge bulges instead.
        float along = max(dot(w.mid, way), 0.0), past = length(w.mid - way * along);
        float ahead = max((along - sqrt(max(w.come * w.come - past * past, 0.0))) * dot(way, mmAhead), 60.0);
        vec2 spot = min(0.7 * POWER, 0.8) * w.left * w.thick / ahead * 0.5 / mmView;
        spot /= 1.0 + length(spot) * 6.0;

        // a wave that is nowhere near this line of sight
        float room = 1.3 * w.thick + 3.0 * length(spot * mmView) * length(w.mid);
        if (past > w.come + room || length(w.mid) < w.come - 2.0 * w.thick - room)
            continue;

        // the middle and six places around it are enough on an even wall ...
        vec3 here = bent(w, ray, depth) * 0.25;
        bool edge = false;
        for (int j = 0; j < 6; j++)
        {
            float a = float(j) * 1.0471976;
            vec2 p = vec2(cos(a), sin(a)) * 0.8165 * spot, q = vec2(cos(a + 0.5236), sin(a + 0.5236)) * spot;
            here += bent(w, mmRay(uv + p), mmDepth(uv + p)) * 0.125;
            // (where the wall goes on, what is nearer on one side is further on the other)
            edge = edge || abs(depth / mmDepth(uv + p) + depth / mmDepth(uv - p) - 2.0) > 0.05
                        || abs(depth / mmDepth(uv + q) + depth / mmDepth(uv - q) - 2.0) > 0.05;
        }
        // ... and where something ends, so many that no step is seen
        if (edge)
        {
            int n = int(clamp(spot.x * iResolution.x * 2.0, 8.0, 64.0));
            float gun = 0.0;
            here = vec3(0.0);
            for (int j = 0; j < n; j++)
            {
                float a = float(j) * 2.399963;
                vec2 p = uv + vec2(cos(a), sin(a)) * sqrt((float(j) + 0.5) / float(n)) * spot;
                here += bent(w, mmRay(p), mmDepth(p)) / float(n);
                if (!GUN && mmWeapon(p))
                    gun += 2.0 / float(n);
            }
            here *= max(1.0 - gun, 0.0);         // still, next to a weapon that is not to be bent
        }
        all += here;
    }
    return vec3(all.xy / (1.0 + length(all.xy) * 6.0), all.z);
}

// The picture there, mirrored beyond its edges.
vec3 picture(vec2 uv)
{
    return texture(iChannel0, 1.0 - abs(1.0 - abs(uv))).rgb;
}

void mainImage(out vec4 Color, in vec2 Pixel)
{
    vec2 uv = Pixel / iResolution.xy;
    Color = texture(iChannel0, uv);
    if (!GUN && mmWeapon(uv))
        return;
    vec3 m = moved(uv);
    if (m.z < 0.002)
        return;
    // (what is behind the weapon is not known: no further than its edge)
    for (int i = 0; i < 16 && !GUN && mmWeapon(uv - m.xy * 1.2); i++)
        m.xy *= 0.86;

    // from red to blue, each bent a little further than the one before; a grain of noise hides the steps
    float grain = mmHash(vec3(Pixel, 0.0));
    vec3 c = vec3(0.0), sum = vec3(0.0);
    for (int i = 0; i < 12; i++)
    {
        float t = (float(i) + grain) / 12.0;
        vec3 part = clamp(1.5 - abs(4.0 * t - vec3(1.0, 2.0, 3.0)), 0.0, 1.0);
        c += part * picture(uv - m.xy * (1.0 + (t - 0.5) * 0.5 * RGB));
        sum += part;
    }
    Color.rgb = c / sum * (1.0 + BRIGHT * min(m.z, 1.0));
}
