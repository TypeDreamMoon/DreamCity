// A whirlwind's hold on a stirred leaf (Environment.md, Fallen leaves near): for Whirl seconds from its start it turns the leaf
// round an upright axis through the system's place, Spin cm/s about it, drawn out from From to To cm off it as it goes, and
// lifts it to Height over its ground -- each leaf to a height of its own, six to ten tenths of it -- as it climbs no faster
// than Climb; then lets it go, flung out from the axis Fling cm/s, to fall and lie as DreamCityLeafFall has it, which holds
// off its falling the while (its HoldFor). With Whirl 0 it does nothing. After the wind's module, before the falling's.
Module(Name="FX/Modules/DreamCityLeafWhirl", Root="Plugin.DreamCity")
{
    Settings = {
        Usage       = ParticleUpdate;
        Category    = "DreamCity|Leaves";
        Description = "Turns a stirred leaf round an upright axis through the system's place and lifts it, for Whirl seconds, then flings it out to fall.";
    }

    Inputs = {
        float Whirl  = 0.0   [ Description="How long it holds the leaf, seconds from the system's start: 0, none." ];
        float Height = 300.0 [ Description="How high it lifts a leaf at most, cm over its ground." ];
        float Spin   = 250.0 [ Description="How fast the leaf goes round the axis, cm/s." ];
        float From   = 50.0  [ Description="How far off the axis it turns at first, cm." ];
        float To     = 150.0 [ Description="How far off the axis it turns at the end, cm." ];
        float Climb  = 300.0 [ Description="How fast it rises at most, cm/s." ];
        float Fling  = 250.0 [ Description="How fast it is flung out from the axis as it is let go, cm/s." ];
    }

    Body = {
        float Particles.Age;
        float Particles.DreamCity.Ground;
        // The leaf's own random, as its spawn set it, for a height of its own (its phase turns as it flutters).
        float Particles.MaterialRandom;
        // Read whole first, written whole once, by a choice: the CPU's compiler takes no write on one way of a branch alone.
        float Age = Particles.Age;
        float3 Velocity = Particles.Velocity;
        float3 Position = Particles.Position;
        float3 Centre = Engine.Owner.Position;
        bool Held = Whirl > 0.0 && Age < Whirl;
        bool Letting = Whirl > 0.0 && Age >= Whirl && Age - Engine.DeltaTime < Whirl;

        // Round the axis, drawn out as it goes, and up to its own height.
        float2 Off = Position.xy - Centre.xy;
        float Away = max(length(Off), 1.0);
        float2 Out = Off / Away;
        float2 Round = float2(-Out.y, Out.x);
        float Want = lerp(From, To, saturate(Age / max(Whirl, 0.01)));
        float2 Flat = Round * Spin + Out * ((Want - Away) * 2.0);
        float Top = Particles.DreamCity.Ground + Height * (0.6 + 0.4 * Particles.MaterialRandom);
        float Up = clamp((Top - Position.z) * 1.5, -Climb, Climb);
        float3 Turning = float3(Flat.x, Flat.y, Up);
        float3 Let = Velocity + float3(Out.x * Fling, Out.y * Fling, 0.0);

        Particles.Velocity = Held ? Turning : (Letting ? Let : Velocity);
    }
}
