// Cinematic
// A film look. Contrast, colours that part into cool shadows and warm lights,
// dark corners, grain, and black bars.

//@title Cinematic
//@list mmCovers = 1 items="World|Whole picture" label="Covers" help="World leaves the HUD as it is. Whole picture changes it too."
//@slider AMOUNT = 1.0    min=0 max=1 step=0.05     label="Amount"     help="How much of the whole look shows. 0 = nothing."
//@section Light
//@slider LIGHT = 1.0     min=0.5 max=2 step=0.05   label="Brightness"
//@slider CONTRAST = 0.45 min=0 max=1 step=0.05     label="Contrast"   help="Darker darks and brighter lights. 0 = none."
//@slider FADE = 0.0      min=0 max=1 step=0.05     label="Faded blacks" help="Black turns grey, as on old film. 0 = none."
//@section Colour
//@list LOOK = 0 items="Teal and orange|Warm|Cold|Green|Sunset" label="Look" help="The colours of the shadows and the lights."
//@slider TINT = 0.55     min=0 max=2 step=0.05     label="Tint"       help="How strong these colours are."
//@slider COLOUR = 0.92   min=0 max=2 step=0.02     label="Colour"     help="0 = black and white, 1 = as it is."
//@section Lens
//@slider CORNERS = 0.45  min=0 max=1 step=0.05     label="Dark corners" help="0 = none."
//@slider FRINGE = 0.0    min=0 max=1 step=0.05     label="Colour fringes" help="Red and blue split at the edges. 0 = none."
//@slider GLOW = 0.0      min=0 max=1 step=0.05     label="Soft glow"  help="Light spreads around what is bright. 0 = none."
//@section Film
//@slider GRAIN = 0.035   min=0 max=0.2 step=0.005  label="Grain"      help="0 = none."
//@slider SPECK = 1.0     min=1 max=4 step=0.5      label="Grain size" help="In pixels of the window."
//@list BARS = 0 items="None|1.85|2.00|2.39" label="Black bars" help="For a picture of this shape. 2.39 is the widest cinema has."

// How bright a colour looks.
float bright(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// The picture, with red and blue drawn apart towards the edges.
vec3 seen(vec2 uv)
{
    vec2 off = (uv - 0.5) * dot(uv - 0.5, uv - 0.5) * 0.03 * FRINGE;
    if (FRINGE == 0.0)
        return texture(iChannel0, uv).rgb;
    return vec3(texture(iChannel0, uv - off).r, texture(iChannel0, uv).g, texture(iChannel0, uv + off).b);
}

void mainImage(out vec4 Color, in vec2 Pixel)
{
    vec2 uv = Pixel / iResolution.xy, d = uv - 0.5;
    vec3 was = texture(iChannel0, uv).rgb, c = seen(uv);

    // what is bright around here, spread out
    if (GLOW > 0.0)
    {
        vec3 sum = vec3(0.0);
        float turn = mmHash(vec3(Pixel, 1.0)) * 6.2832;
        for (int i = 0; i < 24; i++)
        {
            float r = sqrt((float(i) + 0.5) / 24.0), a = float(i) * 2.399963 + turn;
            vec3 there = texture(iChannel0, uv + vec2(cos(a), sin(a)) * r * vec2(0.03 * iResolution.y / iResolution.x, 0.03)).rgb;
            sum += there * smoothstep(0.45, 1.0, bright(there));
        }
        c = 1.0 - (1.0 - c) * (1.0 - min(sum / 24.0 * GLOW * 1.6, 1.0));
    }

    // an S curve: darker darks, brighter brights
    c = clamp(c * LIGHT, 0.0, 1.0);
    c = mix(c, c * c * (3.0 - 2.0 * c), CONTRAST);

    // split toning
    vec3 dark = vec3(0.86, 1.02, 1.12), lit = vec3(1.10, 1.01, 0.86);
    if (LOOK == 1) { dark = vec3(1.04, 0.98, 0.88); lit = vec3(1.12, 1.03, 0.84); }
    if (LOOK == 2) { dark = vec3(0.84, 0.99, 1.18); lit = vec3(0.95, 1.02, 1.10); }
    if (LOOK == 3) { dark = vec3(0.86, 1.10, 0.90); lit = vec3(0.98, 1.08, 0.88); }
    if (LOOK == 4) { dark = vec3(1.02, 0.88, 1.16); lit = vec3(1.18, 0.98, 0.78); }
    float l = bright(c);
    c *= max(mix(vec3(1.0), mix(dark, lit, smoothstep(0.08, 0.72, l)), TINT), 0.0);
    c = mix(vec3(bright(c)), c, COLOUR);
    c = c * (1.0 - 0.12 * FADE) + 0.10 * FADE;

    c *= 1.0 - CORNERS * smoothstep(0.12, 0.62, dot(d, d) * 1.6);

    // grain, one speck for each pixel of the window, most in the middle tones
    vec2 g = floor(Pixel / (mmPixels * SPECK));
    float n = mmHash(vec3(g, floor(iTime * 24.0))) + mmHash(vec3(g + 57.0, floor(iTime * 24.0))) - 1.0;
    c += n * GRAIN * (1.0 - abs(l * 2.0 - 1.0) * 0.6);

    c = mix(was, c, AMOUNT);
    float shape = BARS == 1 ? 1.85 : BARS == 2 ? 2.0 : 2.39;
    if (BARS > 0 && abs(d.y) * 2.0 > iResolution.x / iResolution.y / shape)
        c = vec3(0.0);
    Color = vec4(c, 1.0);
}
