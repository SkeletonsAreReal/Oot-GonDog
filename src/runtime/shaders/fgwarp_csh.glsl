#version 460
// Frame generation: a frame between two real ones, at misc.z of the way from
// the older to the newer one. Each pixel
// takes, of no motion and the motions of the blocks around it, the one under
// which the two frames agree best, and blends the two there. Where they do
// not agree under any (something came into view), it shows the nearer frame,
// so a cut never blends two scenes. With look.z all the motions tried count,
// each by how well it fits: the best one of each pixel by itself left specks
// along everything that moves over something else.

layout (local_size_x = 8, local_size_y = 8) in;
layout (binding = 0) uniform sampler2D older;
layout (binding = 1) uniform sampler2D newer;
layout (binding = 2) uniform sampler2D flow;
layout (binding = 0, rgba8) uniform writeonly image2D dst;
layout (std140, binding = 0) uniform Fg {
    vec4 size; // xy: the target's size in texels, zw: 1 / it
    vec4 misc; // xy: 1 / the flow's size, z: the way from older to newer
    ivec4 ends;
    vec4 look; // x, y: disagreement from which more motions are tried; z: over 0, blend them all
};

vec2 g_uv;
vec3 g_a, g_b;
float g_e;
vec3 g_s;
float g_w;
vec3 g_n;

void try_motion(vec2 v, float bias)
{
    vec2 ua = g_uv - v * misc.z, ub = g_uv + v * (1.0 - misc.z);
    vec3 a = textureLod(older, ua, 0.0).rgb;
    vec3 b = textureLod(newer, ub, 0.0).rgb;
    vec3 d = abs(a - b);
    float e = d.r + d.g + d.b + bias;
    // Outside one of the frames: the other one alone.
    if (any(notEqual(ua, clamp(ua, vec2(0.0), vec2(1.0))))) {
        a = b;
        e = bias + 0.1;
    } else if (any(notEqual(ub, clamp(ub, vec2(0.0), vec2(1.0))))) {
        b = a;
        e = bias + 0.1;
    }
    if (look.z > 0.0) {
        float k = exp(-e * look.z);
        g_s += k * mix(a, b, misc.z);
        g_n += k * (misc.z < 0.5 ? a : b);
        g_w += k;
    }
    if (e < g_e) {
        g_e = e;
        g_a = a;
        g_b = b;
    }
}

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(p, ivec2(size.xy)))) {
        return;
    }
    g_uv = (vec2(p) + 0.5) * size.zw;
    g_e = 1000.0;
    g_s = vec3(0.0);
    g_w = 0.0;
    g_n = vec3(0.0);
    try_motion(textureLod(flow, g_uv, 0.0).xy, 0.0);
    // Most pixels agree at once; only the others try more motions.
    if (g_e > look.x) {
        try_motion(vec2(0.0), 0.02);
        if (g_e > look.y) {
            for (int i = 0; i < ends.w * 2; i++) {
                vec2 o = i == 0 ? vec2(1.5, 0.5) : i == 1 ? vec2(-1.5, -0.5)
                       : i == 2 ? vec2(-0.5, 1.5) : vec2(0.5, -1.5);
                try_motion(textureLod(flow, g_uv + o * misc.xy, 0.0).xy, 0.03);
            }
        }
    }
    float off = smoothstep(0.15, 0.45, g_e);
    vec3 m = g_w > 1e-6 ? g_s / g_w : mix(g_a, g_b, misc.z);
    vec3 n = g_w > 1e-6 ? g_n / g_w : misc.z < 0.5 ? g_a : g_b;
    vec3 c = mix(m, n, off);
    imageStore(dst, p, vec4(c, 1.0));
}
