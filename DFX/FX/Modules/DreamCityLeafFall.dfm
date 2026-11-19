// How a leaf falls and lies (Environment.md, Fallen leaves near): falling no faster than FallSpeed, swaying Sway cm to and
// fro as it flutters, tumbling about its own axis; once it is down to its ground, Rise over it, lying flat, turned as it
// fell, LieFor seconds and a random of its own up to LieMore more, shrinking away over the last FadeFor and sinking Sink into
// the ground as it does, the ground's own leaves left where it lay. It moves by its velocity itself -- the wind's module
// before it pushes that -- and by nothing else: no gravity module. The leaf's own attributes are DreamCityLeafSpawn's. While
// something else holds it up (its Landed -1, as a whirlwind's DreamCityLeafWhirl says each step) it moves by its velocity
// alone: no falling, no swaying, no landing.
// Its ground is where it was stirred or fell from until, coming down and held by nothing, it comes within Look of it: then it
// looks down a ray of the world's collision (Collision; the visibility channel, simple shapes) from Look over where it goes,
// no higher than Step over that ground, to Below under it, and the ground is what the ray meets first -- a kerb's top, a
// sidewalk's, a road's, as it is where the leaf goes -- or as it was where it meets nothing; again each time it has drifted
// Again from where it last looked -- or as far as it goes in Every seconds, going fast -- and as it is about to come down on
// the ground it knows of anywhere else, so it lies on the ground where it comes down; never going up, and never once it
// lies. How many rays it has looked down is its own (DreamCity.Looks).
Module(Name="FX/Modules/DreamCityLeafFall", Root="Plugin.DreamCity")
{
    Settings = {
        Usage       = ParticleUpdate;
        Category    = "DreamCity|Leaves";
        Description = "Moves a leaf down to its ground fluttering and tumbling, looking for the ground under it as it nears it, then lays it flat there, LieFor seconds and up to LieMore more, shrinking and sinking away.";
    }

    Inputs = {
        float FallSpeed = 100.0 [ Description="How fast a leaf falls in still air, cm/s." ];
        float Sway      = 25.0  [ Description="How far it sways to and fro as it falls, cm." ];
        float Flutter   = 2.2   [ Description="How fast it sways, radians a second." ];
        float Tumble    = 4.0   [ Description="How fast it turns about its own axis as it falls, radians a second." ];
        float LieFor    = 12.0  [ Description="How long it lies once it is down, seconds." ];
        float LieMore   = 0.0   [ Description="Up to how much longer, each leaf a random of its own, seconds." ];
        float FadeFor   = 3.0   [ Description="Over how many of them it shrinks away, seconds." ];
        float Sink      = 1.5   [ Description="How far into the ground it sinks as it shrinks, cm." ];
        float Rise      = 0.3   [ Description="How high over its ground it lies, cm." ];
        DI<CollisionQuery> Collision [ Description="The world's collision, a falling leaf looking down it for the ground under it." ];
        float Look      = 30.0  [ Description="How far over its ground a leaf coming down starts looking for the ground under it, and how far over itself the ray starts, cm: 0, never." ];
        float Step      = 30.0  [ Description="How far over its ground the ray starts at most, cm: the ground it finds a kerb's top at most, not a car's bonnet or a bench." ];
        float Below     = 100.0 [ Description="How far under its ground the ray goes, cm." ];
        float Again     = 25.0  [ Description="How far it drifts from where it last looked before it looks again, cm, at least; and again, as it is about to come down, wherever it does." ];
        float Every     = 0.1   [ Description="Or as far as it goes in so many seconds, going fast: a leaf skimming the ground in a gust looks no oftener." ];
    }

    Body = {
        // Its age as the particle's state counts it.
        float Particles.Age;
        float Particles.DreamCity.Ground;
        float Particles.DreamCity.Phase;
        Vector Particles.DreamCity.Axis;
        float Particles.DreamCity.Landed;
        float Particles.DreamCity.Size;
        float Particles.DreamCity.Looks;
        Vector Particles.DreamCity.LookedAt;
        // Every attribute read whole first and written whole once at the end, each by a choice and not a branch: the CPU's
        // compiler takes no write of an attribute on one way of a branch alone, nor of part of it.
        float Dt = Engine.DeltaTime;
        float3 Velocity = Particles.Velocity;
        float3 Position = Particles.Position;
        float4 Orientation = Particles.MeshOrientation;
        float Lifetime = Particles.Lifetime;
        float Age = Particles.Age;
        float Phase = Particles.DreamCity.Phase;
        float Landed = Particles.DreamCity.Landed;
        float Was = Particles.DreamCity.Ground;
        float Looks = Particles.DreamCity.Looks;
        float3 LookedAt = Particles.DreamCity.LookedAt;
        float3 Axis = Particles.DreamCity.Axis;
        bool Falling = Landed < 0.5;
        // Held up by something else (its Landed -1): moved by its velocity alone, no falling, no swaying, no landing.
        bool Held = Landed < -0.5;

        // Falling: no faster than FallSpeed, swaying as it flutters, tumbling about its axis.
        float3 Fell = Velocity;
        Fell.z += (-FallSpeed - Fell.z) * saturate(2.0 * Dt);
        Fell = Held ? Velocity : Fell;
        float Fluttered = Phase + Flutter * Dt;
        float3 Swaying = float3(cos(Fluttered), sin(Fluttered * 0.73), 0.0) * (Held ? 0.0 : Sway * Flutter);
        float3 Moved = Position + (Fell + Swaying) * Dt;
        float Angle = Fluttered * Tumble / max(Flutter, 0.01);
        float4 Tumbled = float4(Axis * sin(Angle * 0.5), cos(Angle * 0.5));

        // Coming down within Look of its ground, never looked, drifted Again from where it last did, or about to come down on
        // the ground it knows of somewhere else than where it last looked: down a ray for the ground under where it goes this
        // step, from Look over it but no higher than Step over that ground -- a kerb's top, not a car's bonnet or a bench --
        // to Below under it. Every other leaf, and one going up, skips its ray.
        bool Near = Falling && !Held && Look > 0.0 && Fell.z < 0.0 && Moved.z <= Was + Rise + Look;
        float Drifted = length(Moved.xy - LookedAt.xy);
        float Spacing = max(Again, length(Fell.xy) * Every);
        bool Asks = Near && (Looks < 0.5 || Drifted > Spacing || (Moved.z <= Was + Rise && Drifted > 1.0));
        int Visibility = 3;
        bool Met;
        bool Inside;
        float3 Hit;
        float3 Normal;
        float Friction;
        float Restitution;
        int Material;
        float3 From = float3(Moved.xy, min(Moved.z + Look, Was + Step));
        Collision.PerformCollisionQuerySyncCPU(From, float3(Moved.xy, Was - Below), Visibility, !Asks, false, Met, Inside, Hit, Normal, Friction, Restitution, Material);
        float Base = Asks && Met ? Hit.z : Was;
        float Ground = Base + Rise;

        // Down to its ground: flat, turned as it fell, its life from now on its lying.
        bool Lands = Falling && !Held && Moved.z <= Ground;
        float3 Lying = float3(Moved.xy, Ground);
        float4 Flat = float4(0.0, 0.0, sin(Fluttered * 0.5), cos(Fluttered * 0.5));
        bool Still = Falling && !Lands;

        // Lying: shrinking and sinking into the ground over its last FadeFor.
        float Shrink = Falling ? 1.0 : saturate((Lifetime - Age) / max(FadeFor, 0.01));
        float3 Sunk = float3(Position.xy, Ground - Sink * (1.0 - Shrink));

        Particles.Velocity = Still ? Fell : float3(0.0, 0.0, 0.0);
        Particles.Position = Still ? Moved : (Lands ? Lying : Sunk);
        Particles.MeshOrientation = Still ? Tumbled : (Lands ? Flat : Orientation);
        Particles.Lifetime = Lands ? Age + LieFor + rand(max(LieMore, 0.0)) : Lifetime;
        Particles.DreamCity.Phase = Falling ? Fluttered : Phase;
        Particles.DreamCity.Landed = Held ? Landed : (Falling && !Lands ? 0.0 : 1.0);
        Particles.DreamCity.Ground = Base;
        Particles.DreamCity.Looks = Asks ? Looks + 1.0 : Looks;
        Particles.DreamCity.LookedAt = Asks ? Moved : LookedAt;
        Particles.Scale = float3(1.0, 1.0, 1.0) * (Particles.DreamCity.Size * Shrink);
    }
}
