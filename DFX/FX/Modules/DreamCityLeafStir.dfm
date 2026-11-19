// A leaf stirred up from the ground (Environment.md, Fallen leaves near): from anywhere in a streak round the system's place
// along the way it is flung -- Spread along it, Across of that across it, so a gutter's leaves rise from the gutter alone --
// lying on Ground, flung as Direction says -- the way what stirred it went, cm/s, the world's -- and lifted, the harder the
// more; with no colour of its own (alpha 0) and a random of its own (Particles.MaterialRandom), so the leaves' material draws
// it as the ground's material draws its fallen leaves, in one of their browns as often as it draws each; half to twice Size of
// the mesh's, 6 to 24 cm as those are; turning about an axis of its own. Its falling and lying again are DreamCityLeafFall's,
// the wind's push DreamCityLeafWind's, as a falling leaf's are.
Module(Name="FX/Modules/DreamCityLeafStir", Root="Plugin.DreamCity")
{
    Settings = {
        Usage       = ParticleSpawn;
        Category    = "DreamCity|Leaves";
        Description = "Starts a leaf stirred up from the ground round the system's place: flung along Direction and lifted, in the ground's browns, 6 to 24 cm.";
    }

    Inputs = {
        Vector Direction = (0.0, 0.0, 0.0) [ Description="The way the leaves are flung and how fast, cm/s, the world's." ];
        float  Strength  = 1.0             [ Description="How hard they are stirred, 0 to 1: how high they rise." ];
        float  Ground    = 0.0             [ Description="The height of the ground they lie on, cm, the world's." ];
        float  Spread    = 80.0            [ Description="How far from the system's place they lie along the way they are flung, cm." ];
        float  Across    = 0.3             [ Description="How far across that way, a share of Spread: 1 for a disc." ];
        float  Lift      = 350.0           [ Description="How fast they rise when stirred hardest, cm/s." ];
        float  Size      = 1.0             [ Description="A leaf's size, of the mesh's: each is half to twice it. The leaves' material draws a leaf 0.96 of a square mesh long: 0.125 of the engine's 1 m plane for 12 cm." ];
        float  Lifetime  = 30.0            [ Description="How long it may be up at most, seconds: once it lies it has a life of its own." ];
    }

    Body = {
        float2 Way = length(Direction.xy) > 1.0 ? normalize(Direction.xy) : float2(1.0, 0.0);
        float Angle = rand(6.2831853);
        float Away = sqrt(rand(1.0));
        float2 Off = Way * (cos(Angle) * Away * Spread) + float2(-Way.y, Way.x) * (sin(Angle) * Away * Spread * Across);
        float3 Here = Engine.Owner.Position;
        Particles.Position = float3(Here.x + Off.x, Here.y + Off.y, Ground + 1.0);
        float Hard = saturate(Strength);
        Particles.Velocity = Direction * (0.3 + rand(0.7)) + float3(rand(2.0) - 1.0, rand(2.0) - 1.0, 0.0) * 40.0 + float3(0.0, 0.0, Lift * (0.4 + 0.6 * Hard) * (0.5 + rand(0.5)));
        // No colour of its own: the leaves' material draws it as the ground draws its fallen leaves, picking one of their browns
        // by the leaf's own random, as often as the ground does each.
        Particles.Color = float4(0.0, 0.0, 0.0, 0.0);
        float Particles.MaterialRandom = rand(1.0);
        Particles.Lifetime = Lifetime;
        float Yaw = rand(6.2831853);
        Particles.MeshOrientation = float4(0.0, 0.0, sin(Yaw * 0.5), cos(Yaw * 0.5));
        float Particles.DreamCity.Ground = Ground;
        float Particles.DreamCity.Phase = rand(6.2831853);
        Vector Particles.DreamCity.Axis = normalize(float3(rand(2.0) - 1.0, rand(2.0) - 1.0, rand(2.0) - 1.0) + float3(0.0, 0.0001, 0.0));
        float Particles.DreamCity.Landed = 0.0;
        float Particles.DreamCity.Size = (0.5 + rand(1.5)) * Size;
        Particles.Scale = float3(1.0, 1.0, 1.0) * Particles.DreamCity.Size;
    }
}
