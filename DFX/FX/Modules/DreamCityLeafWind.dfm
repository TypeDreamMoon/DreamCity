// The wind on a falling leaf (Environment.md, Fallen leaves near): its velocity drawn towards the wind's across the ground,
// Strength of it, Drag of the way a second, and lifted by Lift of the wind's speed; gusting by Gust, each leaf a moment of
// its own. The wind is in cm/s, the world's -- what DreamCity::Wind::At gives, which is the collection's Wind, m/s, times
// 100, unless another plugin gives the world's wind there. A leaf's own falling and landing are another module's
// (DreamCityLeafFall), so whatever else blows a leaf can push it with this one alone.
Module(Name="FX/Modules/DreamCityLeafWind", Root="Plugin.DreamCity")
{
    Settings = {
        Usage       = ParticleUpdate;
        Category    = "DreamCity|Leaves";
        Description = "Pushes a falling leaf along the wind, cm/s: its velocity drawn towards Strength of the wind's across the ground, Drag of the way a second, lifted by Lift of its speed, gusting by Gust.";
    }

    Inputs = {
        Vector Wind     = (0.0, 0.0, 0.0) [ Description="The wind at the leaf, cm/s, in the world's space." ];
        float  Gust     = 0.0             [ Description="How gusty the wind is, 0 to 1: up to twice as strong in a gust." ];
        float  Drag     = 1.2             [ Description="How fast a leaf takes up the wind's speed: of the way, a second." ];
        float  Strength = 0.8             [ Description="How much of the wind's speed a leaf takes up." ];
        float  Lift     = 0.04            [ Description="How much of the wind's speed lifts a leaf." ];
    }

    Body = {
        // Each leaf in a gust a moment of its own, from where it is.
        float Gusting = 1.0 + saturate(Gust) * (0.5 + 0.5 * sin(Engine.Time * 1.9 + dot(Particles.Position.xy, float2(0.0031, 0.0047))));
        float Take = saturate(Drag * Engine.DeltaTime);
        float2 Along = Wind.xy * Strength * Gusting;
        // Read whole and written whole, once: the CPU's compiler takes no write of part of an attribute.
        float3 Velocity = Particles.Velocity;
        Velocity.xy += (Along - Velocity.xy) * Take;
        Velocity.z += length(Wind.xy) * Lift * Gusting * Take;
        Particles.Velocity = Velocity;
    }
}
