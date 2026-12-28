#version 460
// GPU bench (src/runtime/nvn_bench.c, mesh_bench): what a translated mesh shader's workgroup of 32 threads
// is made of, one kind at a time.
layout (local_size_x = 32) in;
layout (std140, binding = 0) uniform Params { uint mode; uint turns; uint mask; uint step_; };
layout (std430, binding = 0) buffer Mem { uint m[]; };

void main()
{
    uint id = gl_WorkGroupID.x * 32u + gl_LocalInvocationID.x;
    uint x = id;
    if (mode == 1u) // reads, each address from the one before
    {
        x = (id * 977u) & mask;
        for (uint i = 0u; i < turns; i++)
        {
            x = m[x];
        }
    }
    else if (mode == 2u) // independent reads, step_ words between threads
    {
        uint s = 0u, at = id * step_;
        for (uint i = 0u; i < turns; i++)
        {
            s += m[(at + i * 8192u) & mask];
        }
        x = s;
    }
    else if (mode == 3u) // writes, step_ words between threads
    {
        uint at = id * step_;
        for (uint i = 0u; i < turns; i++)
        {
            m[mask + 1u + ((at + i * 8192u) & mask)] = i;
        }
    }
    else if (mode == 4u) // arithmetic only
    {
        float f = float(id), g = 1.0;
        for (uint i = 0u; i < turns; i++)
        {
            f = f * 0.999 + g;
            g = g * 1.001 + f;
            f = f * 0.998 - g;
            g = g * 1.002 - f;
        }
        x = floatBitsToUint(f + g);
    }
    if (x == 0xFFFFFFFFu)
    {
        m[0] = x;
    }
}
