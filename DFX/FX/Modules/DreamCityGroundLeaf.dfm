// A leaf lying on the ground round the view (Environment.md, Fallen leaves near), on the GPU. Each of Budget leaves is a
// slot of a square of them round the system's place, the view, as wide as Radius every way: the slot stands for a cell of a
// grid fixed in the world, so as the view moves its slots move on to other cells and a cell's leaf stays where it is, the
// same leaf each time it is drawn -- its place in the cell, its turn, its tilt, its brown and whether it is there at all are
// the cell's own. It lies where the ground's maps say leaves gather: GroundMap, a window of them, its first channel each pixel's
// height between MapBase and MapBase plus MapRange, its second how many gather there, 0 to 2. A cell's leaf is there where its
// own random is under Litter times how many gather and none of Snow covers it, so leaves come and go one by one as Litter and
// Snow change, as the ground's material draws them; hidden out of Radius, shrinking over the last Fade before it.
Module(Name="FX/Modules/DreamCityGroundLeaf", Root="Plugin.DreamCity")
{
    Settings = {
        Usage       = ParticleUpdate;
        Category    = "DreamCity|Leaves";
        Description = "Lays a slot's leaf on the ground round the system's place where the ground's maps say leaves gather, the same leaf at the same place of the world each time.";
    }

    Inputs = {
        Texture GroundMap;
        Vector2 MapOrigin = (0.0, 0.0) [ Description="The map's smallest corner, cm, the world's." ];
        float   MapSize   = 25600.0    [ Description="The map's side, cm." ];
        float   MapBase   = 0.0        [ Description="The height its first channel's 0 stands for, cm, the world's." ];
        float   MapRange  = 6553.5     [ Description="How much higher its first channel's 1 stands, cm." ];
        int     Budget    = 4000       [ Description="How many slots, the square of a side's." ];
        float   Radius    = 2000.0     [ Description="How far round the system's place leaves lie, cm." ];
        float   Fade      = 400.0      [ Description="Over how much of Radius's last they shrink away, cm." ];
        float   Litter    = 0.0        [ Description="How many of the fallen leaves lie, 0 to 1: the collection's Litter." ];
        float   Snow      = 0.0        [ Description="How much snow covers them, 0 to 1." ];
        float   Size      = 1.0        [ Description="A leaf's size, of the mesh's, at its largest." ];
        float   Rise      = 0.3        [ Description="How high over the ground it lies, cm." ];
    }

    Body = {
        int Particles.DreamCity.Slot;
        // The leaves lie on the GPU alone: a texture is read there only. On the CPU, where the module is only compiled, it
        // hides its leaf.
#if GPU_SIMULATION
        // The slot's cell: a square of Side by Side round the cell the system's place is in.
        float Side = max(floor(sqrt((float)max(Budget, 1))), 1.0);
        float Spacing = 2.0 * Radius / Side;
        float3 Centre = Engine.Owner.Position;
        float Index = (float)Particles.DreamCity.Slot;
        float2 Slot = float2(Index - Side * floor(Index / Side), floor(Index / Side));
        float2 Cell = floor(Centre.xy / Spacing) + Slot - floor(Side * 0.5);
        // The cell's own randoms.
        uint Hash = (uint)(int)(Cell.x + 1048576.0) * 1664525u + (uint)(int)(Cell.y + 1048576.0) * 1013904223u;
        Hash ^= Hash >> 16; Hash *= 2246822519u; Hash ^= Hash >> 13; Hash *= 3266489917u; Hash ^= Hash >> 16;
        float4 Own = float4(Hash & 255u, (Hash >> 8) & 255u, (Hash >> 16) & 255u, (Hash >> 24) & 255u) / 255.0;
        uint Again = Hash * 747796405u + 2891336453u;
        Again ^= Again >> 15; Again *= 2246822519u; Again ^= Again >> 13;
        float2 More = float2(Again & 1023u, (Again >> 10) & 1023u) / 1023.0;
        float2 Place = (Cell + 0.1 + 0.8 * Own.xy) * Spacing;

        // The four pixels round it: how many gather at each and how high it is; where none gather it is not ground.
        float Pixel = MapSize / 256.0;
        float2 At = (Place - MapOrigin) / Pixel - 0.5;
        float2 Low = floor(At);
        float2 Frac = At - Low;
        float4 A; float4 B; float4 C; float4 D;
        int X0 = clamp((int)Low.x, 0, 255); int Y0 = clamp((int)Low.y, 0, 255);
        int X1 = clamp((int)Low.x + 1, 0, 255); int Y1 = clamp((int)Low.y + 1, 0, 255);
        GroundMap.LoadTexture2D(X0, Y0, 0, A);
        GroundMap.LoadTexture2D(X1, Y0, 0, B);
        GroundMap.LoadTexture2D(X0, Y1, 0, C);
        GroundMap.LoadTexture2D(X1, Y1, 0, D);
        float4 Weights = float4((1.0 - Frac.x) * (1.0 - Frac.y), Frac.x * (1.0 - Frac.y), (1.0 - Frac.x) * Frac.y, Frac.x * Frac.y);
        float4 Gather = float4(A.g, B.g, C.g, D.g);
        float4 Height = MapBase + MapRange * float4(A.r, B.r, C.r, D.r);
        float Gathering = dot(Weights, Gather) * 2.0;
        float4 Ground = step(0.0001, Gather);
        float Grounds = dot(Ground, float4(1.0, 1.0, 1.0, 1.0));
        float4 Lowest = lerp(float4(1e9, 1e9, 1e9, 1e9), Height, Ground);
        float4 Highest = lerp(float4(-1e9, -1e9, -1e9, -1e9), Height, Ground);
        float Bottom = min(min(Lowest.x, Lowest.y), min(Lowest.z, Lowest.w));
        float Top = max(max(Highest.x, Highest.y), max(Highest.z, Highest.w));
        // Flat or a slope, between them; a kerb or a step, the lowest, where a gutter's leaves lie.
        float4 Weighed = Weights * Ground;
        float Smooth = dot(Weighed, Height) / max(dot(Weighed, float4(1.0, 1.0, 1.0, 1.0)), 0.0001);
        float Lies = Top - Bottom < 5.0 ? Smooth : Bottom;
        bool InMap = all(At >= -0.5) && all(At <= 255.5);

        // There where its random is under the leaves that lie, none under snow; out to Radius, shrinking over Fade.
        float Away = length(Place - Centre.xy);
        float Edge = saturate((Radius - Away) / max(Fade, 1.0));
        bool There = InMap && Grounds > 0.0 && Own.z < saturate(Litter) * Gathering * (1.0 - saturate(Snow));
        Particles.Position = float3(Place, (Grounds > 0.0 ? Lies : Centre.z) + Rise);
        Particles.Scale = float3(1.0, 1.0, 1.0) * (There ? Size * (0.45 + 0.55 * Own.w) * Edge : 0.0);
        // Turned any way, tilted a little as a fallen leaf lies curled.
        float Yaw = More.x * 6.2831853;
        float Tilt = (More.y - 0.5) * 0.35;
        float4 Turn = float4(0.0, 0.0, sin(Yaw * 0.5), cos(Yaw * 0.5));
        float4 Lean = float4(sin(Tilt * 0.5), 0.0, 0.0, cos(Tilt * 0.5));
        Particles.MeshOrientation = float4(Turn.w * Lean.xyz + Lean.w * Turn.xyz + cross(Turn.xyz, Lean.xyz), Turn.w * Lean.w - dot(Turn.xyz, Lean.xyz));
        // The street kit's browns, as the ground's leaves are drawn, a little lighter or darker.
        float Pick = frac(Own.w * 7.31 + Own.z * 3.17);
        float3 Brown = Pick < 0.25 ? float3(0.1595, 0.0887, 0.0513) : (Pick < 0.5 ? float3(0.2542, 0.1779, 0.0802) : (Pick < 0.75 ? float3(0.1119, 0.0762, 0.0452) : float3(0.2346, 0.1980, 0.1221)));
        Particles.Color = float4(Brown * (0.85 + 0.3 * More.y), 1.0);
#else
        Particles.Scale = float3(0.0, 0.0, 0.0);
#endif
    }
}
