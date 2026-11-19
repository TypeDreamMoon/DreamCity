// A falling leaf as it leaves its tree (Environment.md, Fallen leaves near): anywhere in the tree's crown, an ellipsoid as
// wide as Crown's width and a third of its height deep round six tenths of its height over the system's place, the tree's
// root; in the tree's leaves' colour a tenth lighter or darker (alpha 1: the leaves' material keeps it), with a random of its
// own for the leaves' material (Particles.MaterialRandom); at rest; turning about an axis of its own; half to twice Size of the
// mesh's -- 6 to 24 cm, as the leaves the ground's material draws are; to fall to Ground, cm, the world's, which it keeps
// whatever the system does after.
Module(Name="FX/Modules/DreamCityLeafSpawn", Root="Plugin.DreamCity")
{
    Settings = {
        Usage       = ParticleSpawn;
        Category    = "DreamCity|Leaves";
        Description = "Starts a leaf falling from a tree's crown over the system's place: anywhere in it, in the tree's leaves' colour, at rest, turning about an axis of its own, to fall to Ground.";
    }

    Inputs = {
        Vector2 Crown      = (400.0, 760.0)          [ Description="The crown's width and height over the tree's root, cm." ];
        float   Ground     = 0.0                     [ Description="The height of the ground it falls to, cm, the world's." ];
        Color   LeafColour = (0.08, 0.11, 0.05, 1.0) [ Description="The colour the tree's leaves fall in, linear." ];
        float   Size       = 1.0                     [ Description="A leaf's size, of the mesh's: each is half to twice it. The leaves' material draws a leaf 0.96 of a square mesh long: 0.125 of the engine's 1 m plane for 12 cm." ];
        float   Lifetime   = 60.0                    [ Description="How long it may fall at most, seconds: once it lies it has a life of its own." ];
    }

    Body = {
        // A point in the crown, as likely anywhere in it: a way and how far, the cube root of a random.
        float3 Way = normalize(float3(rand(2.0) - 1.0, rand(2.0) - 1.0, rand(2.0) - 1.0) + float3(0.0001, 0.0, 0.0));
        float Reach = pow(rand(1.0), 0.3333);
        float3 Centre = Engine.Owner.Position + float3(0.0, 0.0, Crown.y * 0.6);
        Particles.Position = Centre + Way * Reach * float3(Crown.x * 0.5, Crown.x * 0.5, Crown.y * 0.3);
        Particles.Velocity = float3(0.0, 0.0, 0.0);
        Particles.Color = float4(LeafColour.rgb * (0.9 + rand(0.2)), 1.0);
        float Particles.MaterialRandom = rand(1.0);
        Particles.Lifetime = Lifetime;
        Particles.MeshOrientation = float4(0.0, 0.0, 0.0, 1.0);
        float Particles.DreamCity.Ground = Ground;
        float Particles.DreamCity.Phase = rand(6.2831853);
        Vector Particles.DreamCity.Axis = normalize(float3(rand(2.0) - 1.0, rand(2.0) - 1.0, rand(2.0) - 1.0) + float3(0.0, 0.0001, 0.0));
        float Particles.DreamCity.Landed = 0.0;
        // No ray looked down yet for the ground under it (DreamCityLeafFall).
        float Particles.DreamCity.Looks = 0.0;
        Vector Particles.DreamCity.LookedAt = float3(0.0, 0.0, 0.0);
        float Particles.DreamCity.Size = (0.5 + rand(1.5)) * Size;
        Particles.Scale = float3(1.0, 1.0, 1.0) * Particles.DreamCity.Size;
    }
}
