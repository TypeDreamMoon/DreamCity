// A whirlwind's hold on its leaves (Environment.md, Fallen leaves near): until Whirl seconds after its system starts -- the
// time the leaf was taken up at, as DreamCityLeafStir keeps it, and its age since -- it turns each leaf round an upright
// axis through the system's place drifting as Drift says, Spin cm/s about it, tight at first, From cm off it, drawn out to
// To cm as it goes -- a funnel, half that at the ground and a quarter more at Height, each leaf a tenth either way -- and
// lifts it to a height of its own over its ground, a quarter of Height to all of it, the column growing from half that to
// all of it as it goes, climbing no faster than Climb. The while it says the leaf is held (its Landed -1), so
// DreamCityLeafFall moves it by its velocity alone; then it lets it go (its Landed 0), flung out from the axis Fling cm/s,
// to fall and lie as that has it. With Whirl 0 it does nothing. After the wind's module, before the falling's.
Module(Name="FX/Modules/DreamCityLeafWhirl", Root="Plugin.DreamCity")
{
    Settings = {
        Usage       = ParticleUpdate;
        Category    = "DreamCity|Leaves";
        Description = "Turns a whirlwind's leaves round an upright axis drifting on the wind and lifts them, until Whirl seconds after its start, then flings them out to fall.";
    }

    Inputs = {
        float  Whirl  = 0.0             [ Description="Until how long after the system starts it holds its leaves, seconds: 0, none." ];
        float  Height = 300.0           [ Description="How high it lifts a leaf at most, cm over its ground." ];
        Vector Drift  = (0.0, 0.0, 0.0) [ Description="How its axis drifts, cm/s, the world's." ];
        float  Spin   = 400.0           [ Description="How fast a leaf goes round the axis, cm/s." ];
        float  From   = 30.0            [ Description="How far off the axis it turns at first, cm: half that at the ground, a quarter more at Height." ];
        float  To     = 120.0           [ Description="How far off the axis it turns at the end, cm: half that at the ground, a quarter more at Height." ];
        float  Climb  = 300.0           [ Description="How fast it rises at most, cm/s." ];
        float  Fling  = 250.0           [ Description="How fast it is flung out from the axis as it is let go, cm/s." ];
    }

    Body = {
        float Particles.Age;
        float Particles.DreamCity.Ground;
        float Particles.DreamCity.Landed;
        // When the leaf was taken up, of its system's time, as its spawn kept it.
        float Particles.DreamCity.Born;
        // The leaf's own random, as its spawn set it, for a height and a reach of its own (its phase turns as it flutters).
        float Particles.MaterialRandom;
        // Read whole first, written whole once, by a choice: the CPU's compiler takes no write on one way of a branch alone.
        float Dt = max(Engine.DeltaTime, 0.0001);
        float3 Velocity = Particles.Velocity;
        float3 Position = Particles.Position;
        float Landed = Particles.DreamCity.Landed;
        float Own = Particles.MaterialRandom;
        float Since = Particles.DreamCity.Born + Particles.Age;
        bool Held = Whirl > 0.0 && Since < Whirl;
        bool Letting = Whirl > 0.0 && Since >= Whirl && Since - Dt < Whirl;
        float3 Centre = Engine.Owner.Position + Drift * min(Since, Whirl);

        // Round the axis by the angle Spin turns it this step, out or in towards where it wants to be off the axis as the
        // whirlwind goes: where it goes next, less where it is, over the step, the axis' drift with it.
        float2 Off = Position.xy - Centre.xy;
        float Away = length(Off);
        float2 Out = Away > 0.5 ? Off / Away : float2(1.0, 0.0);
        float2 Round = float2(-Out.y, Out.x);
        float Turn = Spin / max(Away, 20.0) * Dt;
        // A funnel: tight at the ground, half From and To, wide at the top, a quarter more, each leaf a tenth either way.
        float Up01 = saturate((Position.z - Particles.DreamCity.Ground) / max(Height, 1.0));
        float Want = lerp(From, To, saturate(Since / max(Whirl, 0.01))) * (0.5 + 0.75 * Up01) * (0.9 + 0.2 * Own);
        float Next = Away + (Want - Away) * saturate(3.0 * Dt);
        float2 Ahead = (Out * cos(Turn) + Round * sin(Turn)) * Next;
        float2 Flat = (Ahead - Off) / Dt + Drift.xy;
        // The column growing as the whirlwind goes, from half its height to all of it.
        float Grown = 0.5 + 0.5 * saturate(Since / max(Whirl, 0.01));
        float Top = Particles.DreamCity.Ground + Height * (0.25 + 0.75 * Own) * Grown;
        float Up = clamp((Top - Position.z) * 1.5, -Climb, Climb);
        float3 Turning = float3(Flat.x, Flat.y, Up);
        float3 Let = Velocity + float3(Out.x * Fling, Out.y * Fling, 0.0);

        Particles.Velocity = Held ? Turning : (Letting ? Let : Velocity);
        Particles.DreamCity.Landed = Held ? -1.0 : max(Landed, 0.0);
    }
}
