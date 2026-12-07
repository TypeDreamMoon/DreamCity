// Copyright DreamMoon. All Rights Reserved.

// The street kit: what stands along a modern city's streets -- a lamp post whose arm leans over the carriageway, a street
// tree in its grate, a bollard, a bench, a kerb stone, a vending machine and a traffic light, with the lamp the traffic
// lights in it. Every piece stands on the ground and is modelled in its slot's axes as a street profile's section has them
// -- X across the road, Y along it, Z up -- filling the box its slot gives, its origin at the slot's pivot: where a profile
// bends the piece onto a curved road, so a post turns about itself.

#include "DreamCityLettering.h"
#include "KitMeshes/DreamCityKitPieces.h"

namespace DreamCity::KitMeshes
{
	// Named, not anonymous: the library's other kits model pieces of the same names, and a unity build sees them all.
	namespace StreetMeshes
	{
		/** Sides corners round (X, Y), Radius out, the first on +X: a ring reaching exactly Radius along X and Y. */
		TArray<FVector2D> Ring(const double X, const double Y, const double Radius, const int32 Sides)
		{
			TArray<FVector2D> Corners;
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const double Angle = UE_DOUBLE_PI * 2.0 * Side / Sides;
				Corners.Add(FVector2D(X + Radius * FMath::Cos(Angle), Y + Radius * FMath::Sin(Angle)));
			}
			return Corners;
		}

		/** An upright eight-sided column round (X, Y), from Z0 to Z1. */
		void Column(FPieceBuilder& B, const double X, const double Y, const double Radius, const double Z0, const double Z1, const ESurface Surface)
		{
			B.Prism(Ring(X, Y, Radius, 8), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, Z0, Z1, Surface);
		}

		/**
		 * A lamp post, its pole at (20, 20) and its arm reaching along X: a square plinth, a pole in two steps, and at the
		 * top an arm out to a flat luminaire with its lens under it, 1.6 m from the pole.
		 */
		void Lamp(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(40, 40, 30), ESurface::Paint);
			Column(B, 20, 20, 12, 30, 80, ESurface::Paint);
			Column(B, 20, 20, 8, 80, 520, ESurface::Paint);
			Column(B, 20, 20, 6, 520, 864, ESurface::Paint);
			Column(B, 20, 20, 8, 864, 870, ESurface::Paint);
			B.Box(FVector(24, 16, 846), FVector(122, 24, 854), ESurface::Paint, 0);
			B.Box(FVector(118, 6, 838), FVector(180, 34, 858), ESurface::Paint, 0);
			B.Box(FVector(122, 10, 834), FVector(176, 30, 838), ESurface::Lens, 0);
		}

		/** A street tree round (200, 200): a grate at its foot, a trunk, and a crown of four eight-sided tiers. */
		void Tree(FPieceBuilder& B)
		{
			B.Box(FVector(130, 130, 0), FVector(270, 270, 2), ESurface::Metal);
			Column(B, 200, 200, 14, 0, 330, ESurface::Wood);
			Column(B, 200, 200, 150, 280, 360, ESurface::Leaves);
			Column(B, 200, 200, 200, 360, 600, ESurface::Leaves);
			Column(B, 200, 200, 160, 600, 700, ESurface::Leaves);
			Column(B, 200, 200, 90, 700, 760, ESurface::Leaves);
		}

		/**
		 * The street tree in winter (the kit's Tree, Winter): its grate and trunk, and bare boughs where its crown was -- four
		 * leaning out from the trunk's top each way, and from each a shorter one up -- within the box the tree in leaf fills.
		 */
		void TreeBare(FPieceBuilder& B)
		{
			B.Box(FVector(130, 130, 0), FVector(270, 270, 2), ESurface::Metal);
			Column(B, 200, 200, 14, 0, 420, ESurface::Wood);
			Column(B, 200, 200, 8, 420, 640, ESurface::Wood);
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const double Angle = UE_DOUBLE_PI * 0.5 * Side + UE_DOUBLE_PI * 0.25;
				const FVector2D Out(FMath::Cos(Angle), FMath::Sin(Angle));
				for (int32 Step = 0; Step < 5; ++Step)
				{
					// Each bough a run of short sections climbing as it reaches out, 6 cm thick to 4.
					const FVector2D At = FVector2D(200, 200) + Out * (14.0 + 22.0 * Step);
					const double Z = 330.0 + 30.0 * Step;
					const double Half = 4.0 - 0.4 * Step;
					B.Box(FVector(At.X - Half, At.Y - Half, Z), FVector(At.X + Half, At.Y + Half, Z + 34.0), ESurface::Wood, 0);
				}
				const FVector2D Tip = FVector2D(200, 200) + Out * 80.0;
				Column(B, Tip.X, Tip.Y, 3, 400, 560, ESurface::Wood);
			}
		}

		/** A heap of snow shovelled along a kerb (the kit's SnowPile): 40 cm across X, 120 cm down Y, 25 cm high, in three
		 *  tiers of rounded ends, each narrower than the last. */
		void SnowPile(FPieceBuilder& B)
		{
			const auto Tier = [&B](const double HalfWidth, const double HalfLength, const double Z0, const double Z1)
			{
				TArray<FVector2D> Corners;
				for (int32 Side = 0; Side < 12; ++Side)
				{
					const double Angle = UE_DOUBLE_PI * 2.0 * Side / 12;
					Corners.Add(FVector2D(20.0 + HalfWidth * FMath::Cos(Angle), 60.0 + HalfLength * FMath::Sin(Angle)));
				}
				B.Prism(Corners, FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, Z0, Z1, ESurface::Snow);
			};
			Tier(20.0, 60.0, 0.0, 10.0);
			Tier(15.0, 48.0, 10.0, 19.0);
			Tier(8.0, 32.0, 19.0, 25.0);
		}

		/** A bollard round (12, 12), a pale band near its top. */
		void Bollard(FPieceBuilder& B)
		{
			Column(B, 12, 12, 12, 0, 70, ESurface::Paint);
			Column(B, 12, 12, 12, 70, 78, ESurface::Trim);
			Column(B, 12, 12, 12, 78, 92, ESurface::Paint);
			Column(B, 12, 12, 8, 92, 100, ESurface::Paint);
		}

		/** An umbrella open, held up (the crowd's Umbrella): its grip's foot at (50, 50, 0), a thin shaft up from it, and a
		 *  cloth canopy of four eight-sided tiers a metre across, from 72 cm up to its tip at 100. */
		void Umbrella(FPieceBuilder& B)
		{
			Column(B, 50, 50, 1.8, 0, 12, ESurface::Paint);
			Column(B, 50, 50, 0.8, 12, 100, ESurface::Metal);
			Column(B, 50, 50, 50, 72, 76, ESurface::Noren);
			Column(B, 50, 50, 40, 76, 84, ESurface::Noren);
			Column(B, 50, 50, 26, 84, 91, ESurface::Noren);
			Column(B, 50, 50, 10, 91, 96, ESurface::Noren);
		}

		/** A bench along Y, facing +X: two painted frames, three seat slats and two back slats. */
		void Bench(FPieceBuilder& B)
		{
			for (const double Y0 : { 12.0, 162.0 })
			{
				B.Box(FVector(0, Y0, 0), FVector(6, Y0 + 6, 80), ESurface::Paint);
				B.Box(FVector(60, Y0, 0), FVector(64, Y0 + 6, 38), ESurface::Paint);
				B.Box(FVector(6, Y0, 38), FVector(70, Y0 + 6, 42), ESurface::Paint, 0);
			}
			for (const double X0 : { 12.0, 32.0, 52.0 })
			{
				B.Box(FVector(X0, 0, 42), FVector(X0 + 18, 180, 46), ESurface::Wood, 0);
			}
			for (const double Z0 : { 50.0, 66.0 })
			{
				B.Box(FVector(6, 0, Z0), FVector(10, 180, Z0 + 10), ESurface::Wood, 0);
			}
		}

		/**
		 * A traffic light: a post at (20, 20) on a plinth, an arm from its top reaching 4 m along X over the carriageway, and
		 * hung under the arm's end a head across it, three lenses in a row with a visor over each, their middle 3.4 m out from
		 * the post and 5.4 m up -- FacingY -1 on the head's -Y face, for traffic coming along +Y, or +1 on its +Y face. The
		 * lenses are dark, their fronts 12 cm from the post along Y; the traffic draws the one lit over them, where the profile
		 * that stands it marks the middle lens with point("signal") (Traffic.md, The lamps).
		 */
		void Signal(FPieceBuilder& B, const double FacingY)
		{
			B.Box(FVector(0, 0, 0), FVector(40, 40, 20), ESurface::Paint);
			Column(B, 20, 20, 10, 20, 600, ESurface::Paint);
			Column(B, 20, 20, 11, 600, 606, ESurface::Paint);
			B.Box(FVector(28, 15, 562), FVector(420, 25, 572), ESurface::Paint, 0);
			// The head: 120 cm across, 40 high, 20 deep, about the arm's line; its visors reach to the box's side.
			B.Box(FVector(300, 10, 520), FVector(420, 30, 560), ESurface::Paint, 0);
			B.Box(FVector(356, 15, 560), FVector(364, 25, 562), ESurface::Paint, 0);
			const double Face = FacingY < 0 ? 10.0 : 30.0;
			for (const double X : { 328.0, 360.0, 392.0 })
			{
				const double Out = FacingY < 0 ? Face - 2.0 : Face + 2.0;
				B.Prism(Ring(X, 540, 12, 8), FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, FMath::Min(Face, Out), FMath::Max(Face, Out), ESurface::SignalLens);
				const double Visor = FacingY < 0 ? Face - 10.0 : Face + 10.0;
				B.Box(FVector(X - 14, FMath::Min(Face, Visor), 553), FVector(X + 14, FMath::Max(Face, Visor), 556), ESurface::Paint, 0);
			}
		}

		void SignalStart(FPieceBuilder& B)
		{
			Signal(B, -1.0);
		}

		void SignalEnd(FPieceBuilder& B)
		{
			Signal(B, 1.0);
		}

		/** A traffic light's lamp lit, drawn by the traffic over a lens: a disc 24 cm across facing +X, 1 cm thick, its
		 *  pivot in its middle. */
		void SignalLamp(FPieceBuilder& B)
		{
			B.Prism(Ring(12, 12, 12, 12), FVector::YAxisVector, FVector::ZAxisVector, FVector::XAxisVector, 0.0, 1.0, ESurface::Lens);
		}

		/**
		 * A vending machine, its back on the street line (X = 0) and its front towards the road (+X): a cabinet, and on its
		 * front a lit sign at the top, a display window of what it sells, a row of buttons, a coin panel and the slot it drops
		 * them into.
		 */
		void Vending(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(72, 100, 183), ESurface::Ceramic);
			B.Box(FVector(72, 8, 170), FVector(75, 92, 178), ESurface::Lens, 0);
			B.Box(FVector(72, 8, 92), FVector(75, 92, 166), ESurface::Showcase, 0);
			B.Box(FVector(72, 10, 80), FVector(74, 90, 88), ESurface::Trim, 0);
			B.Box(FVector(72, 76, 42), FVector(75, 92, 76), ESurface::Aluminium, 0);
			B.Box(FVector(72, 10, 14), FVector(77, 66, 38), ESurface::Shadow, 0);
		}

		/**
		 * A street name plate on its pole: a slender pole at (4, 46) and on its top a plate along Y, 90 cm long, 24 cm high
		 * and 2 cm thick about the pole's axis, its faces at X 3 and 5, a painted strip along its top and its foot -- the
		 * profile that stands it marks each face's middle, 2.64 m up, with point("name"), and the bake writes the road's
		 * title there (DreamCity::Lettering).
		 */
		void NamePlate(FPieceBuilder& B)
		{
			Column(B, 4, 46, 4, 0, 254, ESurface::Paint);
			B.Box(FVector(3, 1, 252), FVector(5, 91, 276), ESurface::SignPlate);
			B.Box(FVector(2, 0, 251), FVector(6, 92, 252), ESurface::Paint);
			B.Box(FVector(2, 0, 276), FVector(6, 92, 277), ESurface::Paint);
		}

		/**
		 * A traffic sign on a post: the post at (Half, 5) -- FacingY -1, its plate's face towards -Y, for traffic coming along
		 * +Y by a corner's start -- or at (Half, 4), FacingY +1, by a corner's end; the plate, Plate's corners in the X-Z plane
		 * about (Half, Middle), 2 cm thick in red, its face 3 mm behind the front of the piece, Y = 0 or 9 -- at it, blank; and on the front,
		 * Inner in white where it has corners, and Word in white letters, Height its em, as wide as Width at most, read from in
		 * front.
		 */
		void Sign(FPieceBuilder& B, const double Half, const double Middle, const TConstArrayView<FVector2D> Plate, const TConstArrayView<FVector2D> Inner,
			const TCHAR* Word, const double Height, const double Width, const double FacingY)
		{
			const double PostY = FacingY < 0 ? 5.0 : 4.0;
			Column(B, Half, PostY, 4, 0, Middle, ESurface::Paint);
			const double Front = FacingY < 0 ? 0.0 : 9.0;
			// Behind what is drawn on its front; a blank plate's face is the front.
			const double Face = Front - FacingY * (Inner.Num() >= 3 || Word ? 0.3 : 0.0);
			TArray<FVector2D> Around;
			for (const FVector2D& Corner : Plate)
			{
				Around.Add(FVector2D(Half + Corner.X, Middle + Corner.Y));
			}
			B.Prism(Around, FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, FMath::Min(Face, Face - FacingY * 2.0), FMath::Max(Face, Face - FacingY * 2.0), ESurface::SignRed);
			const FVector Out(0.0, FacingY, 0.0);
			if (Inner.Num() >= 3)
			{
				TArray<FVector> Middled;
				for (const FVector2D& Corner : Inner)
				{
					Middled.Add(FVector(Half + Corner.X, Front, Middle + Corner.Y));
				}
				B.Polygon(Middled, Out, ESurface::SignWhite);
			}
			// Read from in front: facing -Y the reader's right is -X, facing +Y it is +X.
			TArray<FVector2D> Letters;
			if (Word && DreamCity::Lettering::Shape(Word, DreamCity::Lettering::DefaultFont(), Height, Width, Letters))
			{
				for (int32 Index = 0; Index + 2 < Letters.Num(); Index += 3)
				{
					const FVector Corners[] = {
						FVector(Half + FacingY * Letters[Index].X, Front, Middle + Letters[Index].Y),
						FVector(Half + FacingY * Letters[Index + 1].X, Front, Middle + Letters[Index + 1].Y),
						FVector(Half + FacingY * Letters[Index + 2].X, Front, Middle + Letters[Index + 2].Y),
					};
					B.Polygon(Corners, Out, ESurface::SignWhite);
				}
			}
		}

		/** A stop sign: an octagon 60 cm across its flats, its middle 2.25 m up, blank: the profile that stands it marks its
		 *  face's middle with point("word"), and the bake writes the city's stop word there (DreamCity::Lettering). */
		void StopSign(FPieceBuilder& B, const double FacingY)
		{
			TArray<FVector2D> Octagon;
			const double Radius = 30.0 / FMath::Cos(UE_DOUBLE_PI / 8.0);
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const double Angle = UE_DOUBLE_PI / 8.0 + UE_DOUBLE_PI / 4.0 * Corner;
				Octagon.Add(FVector2D(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle)));
			}
			Sign(B, 30.0, 225.0, Octagon, {}, nullptr, 0.0, 0.0, FacingY);
		}

		void StopSignStart(FPieceBuilder& B)
		{
			StopSign(B, -1.0);
		}

		void StopSignEnd(FPieceBuilder& B)
		{
			StopSign(B, 1.0);
		}

		/** A give-way sign: a triangle point down, 60 cm along each side, its top 2.4 m up, red round a white middle. */
		void GiveWaySign(FPieceBuilder& B, const double FacingY)
		{
			const double Radius = 60.0 / FMath::Sqrt(3.0);
			const double Middle = 240.0 - Radius * 0.5;
			TArray<FVector2D> Triangle;
			TArray<FVector2D> Inside;
			for (const double Degrees : { 270.0, 30.0, 150.0 })
			{
				const FVector2D Way(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees)));
				Triangle.Add(Way * Radius);
				Inside.Add(Way * Radius * 0.55);
			}
			Sign(B, 30.0, Middle, Triangle, Inside, nullptr, 0.0, 0.0, FacingY);
		}

		void GiveWayStart(FPieceBuilder& B)
		{
			GiveWaySign(B, -1.0);
		}

		void GiveWayEnd(FPieceBuilder& B)
		{
			GiveWaySign(B, 1.0);
		}

		/**
		 * A bus or tram stop's sign: on a foot 50 by 60 cm, a pole at (25, 30), and on its top a round plate 50 cm across about
		 * the pole's axis along Y, 2 cm thick, its faces at Y 29 and 31 and its middle 2.45 m up -- the profile that stands it
		 * marks each face's middle with point("title"), and the bake writes the line's title there (DreamCity::Lettering) --
		 * and below it a timetable's case across the pole: its two faces, 36 cm wide and 79 cm high, their middles 3.5 cm either
		 * side of the pole's axis along Y and 1.375 m up, where a profile marks them with point("timetable") and the bake writes
		 * the line's stops.
		 */
		void BusSign(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(50, 60, 3), ESurface::Stone);
			Column(B, 25, 30, 4, 3, 220, ESurface::Paint);
			B.Prism(Ring(25, 245, 25, 24), FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, 29.0, 31.0, ESurface::SignPlate);
			B.Box(FVector(5, 27, 95), FVector(45, 33, 180), ESurface::Paint, 0);
			B.Box(FVector(7, 26.5, 98), FVector(43, 27, 177), ESurface::Timetable, 0);
			B.Box(FVector(7, 33, 98), FVector(43, 33.5, 177), ESurface::Timetable, 0);
		}

		/**
		 * A shelter at a stop, its back on the street line (X = 0) and open to the road (+X): four posts, a roof over all of it,
		 * glass along its back and two-thirds of the way out at its first end, and a bench along the back facing the road; a lit
		 * advertisement in a frame along the last third of its back, facing the road and the street line, and another across its
		 * last end, facing out along the street and in.
		 */
		void BusShelter(FPieceBuilder& B)
		{
			for (const double X0 : { 0.0, 140.0 })
			{
				for (const double Y0 : { 0.0, 390.0 })
				{
					B.Box(FVector(X0, Y0, 0), FVector(X0 + 10, Y0 + 10, 240), ESurface::Paint);
				}
			}
			B.Box(FVector(0, 0, 240), FVector(150, 400, 260), ESurface::Paint, 0);
			B.Box(FVector(3, 10, 20), FVector(5, 262, 230), ESurface::Pane, 0);
			B.Box(FVector(10, 3, 20), FVector(100, 5, 230), ESurface::Pane, 0);
			// The advertisements: a frame, and a screen a little proud of it on each face.
			B.Box(FVector(1, 262, 20), FVector(7, 390, 230), ESurface::Aluminium, 0);
			B.Box(FVector(0.5, 268, 26), FVector(1, 384, 224), ESurface::Lightbox, 0);
			B.Box(FVector(7, 268, 26), FVector(7.5, 384, 224), ESurface::Lightbox, 0);
			B.Box(FVector(10, 392, 20), FVector(104, 398, 230), ESurface::Aluminium, 0);
			B.Box(FVector(16, 391.5, 26), FVector(98, 392, 224), ESurface::Lightbox, 0);
			B.Box(FVector(16, 398, 26), FVector(98, 398.5, 224), ESurface::Lightbox, 0);
			B.Box(FVector(15, 60, 42), FVector(55, 340, 46), ESurface::Wood, 0);
			for (const double Y0 : { 70.0, 324.0 })
			{
				B.Box(FVector(20, Y0, 0), FVector(50, Y0 + 6, 42), ESurface::Paint);
			}
		}

		/**
		 * A poster column for a shop street: a dark plinth, a square shaft 112 cm across and a cap, 3 m high, and on each of its
		 * four faces a poster's frame 2 cm proud of it, 108 cm wide and 165 cm high from 60 cm up -- a 4-sheet poster, 101.6 cm by
		 * 152.4 cm, shows in its middle, where a street's profile marks the face point("ad"), 58 cm out from the middle and
		 * 142.5 cm up.
		 */
		void AdColumn(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(120, 120, 20), ESurface::Paint);
			B.Box(FVector(4, 4, 20), FVector(116, 116, 280), ESurface::Paint);
			B.Box(FVector(0, 0, 280), FVector(120, 120, 300), ESurface::Paint);
			B.Box(FVector(116, 6, 60), FVector(118, 114, 225), ESurface::Aluminium, 0);
			B.Box(FVector(2, 6, 60), FVector(4, 114, 225), ESurface::Aluminium, 0);
			B.Box(FVector(6, 116, 60), FVector(114, 118, 225), ESurface::Aluminium, 0);
			B.Box(FVector(6, 2, 60), FVector(114, 4, 225), ESurface::Aluminium, 0);
		}

		/** The sides of a round shape narrowing or widening from Radius0 at Z0 to Radius1 at Z1 round (X, Y), with no ends. */
		void Frustum(FPieceBuilder& B, const double X, const double Y, const double Radius0, const double Radius1, const double Z0, const double Z1, const int32 Sides, const ESurface Surface)
		{
			const TArray<FVector2D> Low = Ring(X, Y, Radius0, Sides);
			const TArray<FVector2D> High = Ring(X, Y, Radius1, Sides);
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const int32 Next = (Side + 1) % Sides;
				const FVector Corners[] = { FVector(Low[Side], Z0), FVector(Low[Next], Z0), FVector(High[Next], Z1), FVector(High[Side], Z1) };
				const FVector2D Middle = (Low[Side] + Low[Next]) / 2.0;
				B.Polygon(Corners, FVector(Middle.X - X, Middle.Y - Y, 0.0).GetSafeNormal(), Surface);
			}
		}

		/** A drum of Sides round (X, Y), Radius out, from Z0 to Z1, both ends capped. */
		void Drum(FPieceBuilder& B, const double X, const double Y, const double Radius, const double Z0, const double Z1, const int32 Sides, const ESurface Surface)
		{
			B.Prism(Ring(X, Y, Radius, Sides), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, Z0, Z1, Surface);
		}

		/**
		 * A round column of light for a shop street or a plaza, 160 cm across and 4 m high: a dark plinth 25 cm high, a shaft
		 * 140 cm across wrapped all round in a screen from 35 cm to 3.45 m, a satin ring 2 cm proud at either end of it, and a
		 * cap as wide as the plinth.
		 */
		void AdCylinder(FPieceBuilder& B)
		{
			Drum(B, 80, 80, 80, 0, 25, 24, ESurface::Paint);
			Drum(B, 80, 80, 72, 25, 35, 24, ESurface::Aluminium);
			Drum(B, 80, 80, 70, 35, 345, 24, ESurface::LedWrap);
			Drum(B, 80, 80, 72, 345, 355, 24, ESurface::Aluminium);
			Drum(B, 80, 80, 80, 355, 400, 24, ESurface::Paint);
		}

		/**
		 * A news kiosk for a square, 240 cm wide, 160 cm deep and 2.6 m high, its counter on its front (-Y): a dark body to 1 m
		 * with a lit poster across its front, a wooden counter over it, glass sides and a back between two posts, a roof
		 * 12 cm thick at 2.36 m with its sign lit along its front edge, and a name board standing on it.
		 */
		void Kiosk(FPieceBuilder& B)
		{
			B.Box(FVector(10, 20, 0), FVector(230, 160, 100), ESurface::Paint, 0);
			B.Box(FVector(20, 19.5, 15), FVector(220, 20, 90), ESurface::Lightbox, 0);
			B.Box(FVector(0, 0, 100), FVector(240, 40, 106), ESurface::Wood, 0);
			for (const double X0 : { 10.0, 224.0 })
			{
				B.Box(FVector(X0, 20, 106), FVector(X0 + 6, 26, 236), ESurface::Paint, 0);
			}
			B.Box(FVector(10, 150, 106), FVector(230, 160, 236), ESurface::Paint, 0);
			B.Box(FVector(10, 26, 106), FVector(12, 150, 236), ESurface::Pane, 0);
			B.Box(FVector(228, 26, 106), FVector(230, 150, 236), ESurface::Pane, 0);
			B.Box(FVector(0, 1, 236), FVector(240, 160, 248), ESurface::Paint, 0);
			B.Box(FVector(4, 0, 237), FVector(236, 1, 247), ESurface::Lightbox, 0);
			B.Box(FVector(60, 74, 248), FVector(180, 86, 260), ESurface::Paint, 0);
		}

		/** A slab of Thickness standing straight up over the quad Corners, bottom first, in order round it: a roof fallen askew. */
		void Askew(FPieceBuilder& B, const FVector (&Corners)[4], const double Thickness, const ESurface Surface)
		{
			const FVector Up(0, 0, Thickness);
			const FVector Middle = (Corners[0] + Corners[1] + Corners[2] + Corners[3]) / 4.0 + Up / 2.0;
			const FVector Top[] = { Corners[0] + Up, Corners[1] + Up, Corners[2] + Up, Corners[3] + Up };
			const FVector Facing = FVector::CrossProduct(Corners[1] - Corners[0], Corners[2] - Corners[0]).GetSafeNormal();
			const FVector Lifted = Facing.Z >= 0.0 ? Facing : -Facing;
			B.Polygon(Top, Lifted, Surface);
			B.Polygon(Corners, -Lifted, Surface);
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const int32 Next = (Side + 1) % 4;
				const FVector Edge[] = { Corners[Side], Corners[Next], Top[Next], Top[Side] };
				const FVector Mid = (Corners[Side] + Corners[Next]) / 2.0 + Up / 2.0;
				B.Polygon(Edge, (Mid - Middle).GetSafeNormal2D(), Surface);
			}
		}

		/** The kiosk wrecked: its front stove in and its counter half gone, its glass out, a post snapped, its roof fallen onto
		 *  the stump from 2.6 m at one end to 1.7 m at the other, and its sign on the ground before it. As big as the kiosk. */
		void KioskWrecked(FPieceBuilder& B)
		{
			B.Box(FVector(10, 40, 0), FVector(230, 160, 100), ESurface::Paint, 0);
			B.Box(FVector(0, 0, 100), FVector(120, 40, 106), ESurface::Wood, 0);
			B.Box(FVector(10, 20, 106), FVector(16, 26, 248), ESurface::Paint, 0);
			B.Box(FVector(224, 20, 106), FVector(230, 26, 160), ESurface::Paint, 0);
			B.Box(FVector(10, 150, 106), FVector(230, 160, 236), ESurface::Paint, 0);
			const FVector Roof[] = { FVector(0, 1, 248), FVector(240, 1, 160), FVector(240, 160, 160), FVector(0, 160, 248) };
			Askew(B, Roof, 12.0, ESurface::Paint);
			B.Box(FVector(30, 2, 0), FVector(240, 14, 10), ESurface::Lightbox, 0);
		}


		/** What is left of the kiosk where it stood once it is broken (Kiosk's react Broken): its body, stove in at its front, its
		 *  back wall and the stump of a post. */
		void KioskBroken(FPieceBuilder& B)
		{
			B.Box(FVector(10, 40, 0), FVector(230, 160, 100), ESurface::Paint, 0);
			B.Box(FVector(10, 150, 100), FVector(230, 160, 200), ESurface::Paint, 0);
			B.Box(FVector(10, 20, 100), FVector(16, 26, 150), ESurface::Paint, 0);
		}

		/** The six pieces the kiosk breaks into, each where it stood in it: its roof; its two glass sides; its counter; its sign;
		 *  and the name board off its roof. */
		void KioskPiece1(FPieceBuilder& B)
		{
			B.Box(FVector(0, 1, 236), FVector(240, 160, 248), ESurface::Paint, 0);
		}

		void KioskPiece2(FPieceBuilder& B)
		{
			B.Box(FVector(10, 26, 106), FVector(12, 150, 236), ESurface::Pane, 0);
		}

		void KioskPiece3(FPieceBuilder& B)
		{
			B.Box(FVector(228, 26, 106), FVector(230, 150, 236), ESurface::Pane, 0);
		}

		void KioskPiece4(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 100), FVector(240, 40, 106), ESurface::Wood, 0);
		}

		void KioskPiece5(FPieceBuilder& B)
		{
			B.Box(FVector(4, 0, 237), FVector(236, 1, 247), ESurface::Lightbox, 0);
		}

		void KioskPiece6(FPieceBuilder& B)
		{
			B.Box(FVector(60, 74, 248), FVector(180, 86, 260), ESurface::Paint, 0);
		}

		/**
		 * A leaf of a wide sliding gate, modelled as a wall's piece is -- X along it, Y up, Z through it -- 6 m wide, 4 m high and
		 * 20 cm thick, stretched to the half of its gateway it shuts: a dark steel frame, a rail along its middle, and bars every
		 * 30 cm between, 4 cm square.
		 */
		void GateLeaf(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(600, 20, 20), ESurface::Paint, 0);
			B.Box(FVector(0, 380, 0), FVector(600, 400, 20), ESurface::Paint, 0);
			B.Box(FVector(0, 190, 2), FVector(600, 204, 18), ESurface::Paint, 0);
			B.Box(FVector(0, 20, 0), FVector(14, 380, 20), ESurface::Paint, 0);
			B.Box(FVector(586, 20, 0), FVector(600, 380, 20), ESurface::Paint, 0);
			for (double X = 44.0; X < 580.0; X += 30.0)
			{
				B.Box(FVector(X - 2, 20, 8), FVector(X + 2, 380, 12), ESurface::Metal, 0);
			}
		}

		/** A hologram's projector on the ground, 120 cm across and 31 cm high: a dark drum, a satin rim, and its lens, a pale disc
		 *  70 cm across standing a centimetre proud of the top. */
		void HoloBase(FPieceBuilder& B)
		{
			Drum(B, 60, 60, 60, 0, 26, 16, ESurface::Paint);
			Drum(B, 60, 60, 60, 26, 30, 16, ESurface::Aluminium);
			Drum(B, 60, 60, 35, 30, 31, 16, ESurface::Lens);
		}

		/**
		 * A hologram's light over its projector (HoloBase), 240 cm across and 4 m high, nothing but light: a beam widening from
		 * the projector's middle, 70 cm across, to 180 cm at 1.5 m; a halo 2.4 m across round its top; and over it two panes
		 * crossed at its middle, 2.4 m wide, from 1.5 m to 4 m.
		 */
		void Hologram(FPieceBuilder& B)
		{
			Frustum(B, 120, 120, 35, 90, 0, 150, 16, ESurface::Hologram);
			Frustum(B, 120, 120, 120, 120, 150, 158, 24, ESurface::Hologram);
			const FVector AlongX[] = { FVector(0, 120, 150), FVector(240, 120, 150), FVector(240, 120, 400), FVector(0, 120, 400) };
			B.Polygon(AlongX, FVector(0, -1, 0), ESurface::Hologram);
			const FVector AlongY[] = { FVector(120, 0, 150), FVector(120, 240, 150), FVector(120, 240, 400), FVector(120, 0, 400) };
			B.Polygon(AlongY, FVector(1, 0, 0), ESurface::Hologram);
		}

		/** A decal on the ground: a flat square a metre across, a centimetre up, facing up and nothing else; its decal material
		 *  draws the stain, the patch or the puddle on what lies under it, and nothing at its edges. */
		void Stain(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(100, 100, 1), ESurface::Stain, Faces::Left | Faces::Right | Faces::Bottom | Faces::Top | Faces::Back);
		}

		/** A manhole round (40, 40), flush with the road but for 2 cm: a ring of frame 80 cm across, and in it a cover 68 cm
		 *  across, a raised ring and bars across it in a cross. */
		void Manhole(FPieceBuilder& B)
		{
			B.Prism(Ring(40, 40, 40, 24), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 0.0, 1.2, ESurface::Metal);
			B.Prism(Ring(40, 40, 34, 24), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 1.2, 1.5, ESurface::Shadow);
			B.Prism(Ring(40, 40, 33, 24), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 1.5, 1.8, ESurface::Metal);
			B.Prism(Ring(40, 40, 22, 24), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 1.8, 2.0, ESurface::Metal);
			B.Prism(Ring(40, 40, 18, 24), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 1.8, 2.0, ESurface::Metal);
			B.Box(FVector(39, 9, 1.8), FVector(41, 71, 2.0), ESurface::Metal, Faces::Back);
			B.Box(FVector(9, 39, 1.8), FVector(71, 41, 2.0), ESurface::Metal, Faces::Back);
		}

		/** A gully's grate by the kerb, 45 cm across and 75 cm along, 2 cm proud: a frame, and bars along it over the dark
		 *  of the gully under. */
		void Drain(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(45, 75, 0.5), ESurface::Shadow);
			B.Box(FVector(0, 0, 0.5), FVector(45, 4, 2), ESurface::Metal);
			B.Box(FVector(0, 71, 0.5), FVector(45, 75, 2), ESurface::Metal);
			B.Box(FVector(0, 4, 0.5), FVector(4, 71, 2), ESurface::Metal);
			B.Box(FVector(41, 4, 0.5), FVector(45, 71, 2), ESurface::Metal);
			for (double X = 7.0; X < 40.0; X += 4.0)
			{
				B.Box(FVector(X, 4, 0.5), FVector(X + 1.5, 71, 1.8), ESurface::Metal, Faces::Back);
			}
		}

		/** A cover in a sidewalk, 60 cm across and 80 cm along, 1.5 cm proud: a frame 3 cm wide, filled with stone as the
		 *  paving round it is, so laid on the pavers' courses it reads as part of them. */
		void Cover(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(60, 3, 1.5), ESurface::Metal);
			B.Box(FVector(0, 77, 0), FVector(60, 80, 1.5), ESurface::Metal);
			B.Box(FVector(0, 3, 0), FVector(3, 77, 1.5), ESurface::Metal);
			B.Box(FVector(57, 3, 0), FVector(60, 77, 1.5), ESurface::Metal);
			B.Box(FVector(3, 3, 0), FVector(57, 77, 1.2), ESurface::Stone);
		}

		/** A fallen leaf, 12 cm long along X and 8 across: two halves meeting along its midrib, which rises 1.5 cm, card a kit's
		 *  colours tint. */
		void Leaf(FPieceBuilder& B)
		{
			const FVector Tip(0, 4, 0.4);
			const FVector Stem(12, 4, 0.4);
			const FVector Rib(6, 4, 1.5);
			for (const double Side : { 0.0, 8.0 })
			{
				const FVector Edge(6, Side, 0.0);
				const FVector Up = Side > 4.0 ? FVector(0.2, 0.5, 1.0) : FVector(0.2, -0.5, 1.0);
				B.Polygon({ Tip, Edge, Rib }, Up, ESurface::Litter);
				B.Polygon({ Rib, Edge, Stem }, Up, ESurface::Litter);
			}
		}

		/** A sheet of paper dropped on the ground, 16 cm by 21, folded once across its middle so that it stands 2 cm at the fold. */
		void Paper(FPieceBuilder& B)
		{
			const FVector Corners[] = { FVector(0, 0, 0), FVector(16, 0, 0.2), FVector(16, 10.5, 2), FVector(0, 10.5, 1.6), FVector(16, 21, 0), FVector(0, 21, 0.3) };
			B.Polygon({ Corners[0], Corners[1], Corners[2], Corners[3] }, FVector(0, -0.2, 1), ESurface::Litter);
			B.Polygon({ Corners[3], Corners[2], Corners[4], Corners[5] }, FVector(0, 0.2, 1), ESurface::Litter);
		}

		/** A cigarette's end lying along X, 3.2 cm long and 8 mm across: the paper, and its filter in amber. */
		void Butt(FPieceBuilder& B)
		{
			B.Prism(Ring(0.4, 0.4, 0.4, 8), FVector::YAxisVector, FVector::ZAxisVector, FVector::XAxisVector, 0.0, 1.0, ESurface::Litter);
			B.Prism(Ring(0.4, 0.4, 0.4, 8), FVector::YAxisVector, FVector::ZAxisVector, FVector::XAxisVector, 1.0, 3.2, ESurface::Hazard);
		}

		/** A kerb stone along Y, its top edges chamfered. */
		void Kerb(FPieceBuilder& B)
		{
			const FVector2D Profile[] = { FVector2D(0, 0), FVector2D(30, 0), FVector2D(30, 9), FVector2D(27, 12), FVector2D(3, 12), FVector2D(0, 9) };
			B.Prism(Profile, FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, 0.0, 100.0, ESurface::Stone);
		}

		/** A guard rail's span along Y, 1 m, between the posts that stand at its ends -- a profile stands those apart, so an
		 *  opening ends at a post, a metre from it at most: a sill on the ground, a rail along its top, 90 cm up, and upright
		 *  bars between. */
		void Rail(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(10, 100, 5), ESurface::Paint, 0);
			B.Box(FVector(0, 0, 84), FVector(10, 100, 90), ESurface::Paint, 0);
			for (double Y = 12.5; Y < 100.0; Y += 12.5)
			{
				B.Box(FVector(4, Y - 0.75, 5), FVector(6, Y + 0.75, 84), ESurface::Paint, 0);
			}
		}

		/** A direction sign's post from (0, 0), 7.3 m high, a cap on it; the arm it holds out along X over the carriageway, 6 m;
		 *  and the plate that hangs from the arm, 4.4 m along X and 2.4 m high, a guide sign's blue framed in white. */
		void DirectionPost(FPieceBuilder& B)
		{
			B.Box(FVector(2, 2, 0), FVector(18, 18, 724), ESurface::Paint);
			B.Box(FVector(0, 0, 724), FVector(20, 20, 730), ESurface::Trim, 0);
		}

		void DirectionArm(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(600, 18, 18), ESurface::Paint, 0);
		}

		void DirectionPlate(FPieceBuilder& B)
		{
			B.Box(FVector(0, 1, 0), FVector(440, 12, 240), ESurface::Paint, 0);
			B.Box(FVector(4, 0, 4), FVector(436, 1, 236), ESurface::GuideBlue, 0);
			for (const double Z : { 0.0, 236.0 })
			{
				B.Box(FVector(0, 0, Z), FVector(440, 1, Z + 4), ESurface::SignWhite, 0);
			}
			for (const double X : { 0.0, 436.0 })
			{
				B.Box(FVector(X, 0, 4), FVector(X + 4, 1, 236), ESurface::SignWhite, 0);
			}
		}

		/** A guard rail's post round (5, 5), a pale cap on it. */
		void RailPost(FPieceBuilder& B)
		{
			B.Box(FVector(1, 1, 0), FVector(9, 9, 92), ESurface::Paint);
			B.Box(FVector(0, 0, 92), FVector(10, 10, 95), ESurface::Trim, 0);
		}

		/**
		 * A column of light round (15, 15), 3.4 m high: a dark plinth 30 cm square and 50 cm high, a shaft 16 cm square glowing
		 * on every face from it to 3.2 m, and a dark cap over it.
		 */
		void LightColumn(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(30, 30, 50), ESurface::Paint);
			B.Box(FVector(7, 7, 50), FVector(23, 23, 320), ESurface::LightStrip, 0);
			B.Box(FVector(5, 5, 320), FVector(25, 25, 340), ESurface::Paint);
		}

		/** A litter bin round (25, 25): a drum on a short foot, a rim round its mouth and a dark lid in it. */
		void Bin(FPieceBuilder& B)
		{
			Column(B, 25, 25, 10, 0, 8, ESurface::Metal);
			Column(B, 25, 25, 22, 8, 82, ESurface::Paint);
			Column(B, 25, 25, 25, 82, 86, ESurface::Trim);
			Column(B, 25, 25, 20, 86, 90, ESurface::Shadow);
		}

		/** Litter on the ground, scattered over a metre square, out to its corners: sheets of paper, a few cans lying on their
		 *  sides and a crushed carton, none more than 6 cm high. */
		void Litter(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(22, 16, 0.5), ESurface::SignWhite, 0);
			B.Box(FVector(78, 84, 0), FVector(100, 100, 0.5), ESurface::SignWhite, 0);
			B.Box(FVector(40, 8, 0), FVector(52, 24, 0.5), ESurface::SignPlate, 0);
			B.Prism(Ring(30, 3, 3, 8), FVector::YAxisVector, FVector::ZAxisVector, FVector::XAxisVector, 60.0, 72.0, ESurface::Aluminium);
			B.Prism(Ring(24, 3, 3, 8), FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, 70.0, 82.0, ESurface::SignRed);
			B.Box(FVector(46, 40, 0), FVector(60, 52, 5), ESurface::Trim, 0);
		}

		/**
		 * A crash cushion at a gore's nose, along Y, its face to the traffic at Y = 0 and its back against the nose at Y = 450:
		 * two steel skids, six amber bays between dark diaphragms, and at its face a dark panel with amber stripes across it,
		 * leaning the way traffic is to pass it on either side.
		 */
		void Cushion(FPieceBuilder& B)
		{
			for (const double X0 : { 6.0, 66.0 })
			{
				B.Box(FVector(X0, 0, 0), FVector(X0 + 8, 450, 6), ESurface::Metal);
			}
			for (int32 Bay = 0; Bay < 6; ++Bay)
			{
				const double Y0 = 34.0 + Bay * 69.0;
				B.Box(FVector(0, Y0, 0), FVector(80, Y0 + 4, 85), ESurface::Paint);
				B.Box(FVector(4, Y0 + 4, 6), FVector(76, Y0 + 69, 80), ESurface::Hazard);
			}
			// Its back plate, against the nose.
			B.Box(FVector(0, 446, 0), FVector(80, 450, 85), ESurface::Paint);
			B.Box(FVector(4, 1, 6), FVector(76, 34, 80), ESurface::Shadow);
			// The stripes on the face, each a band leaning out from the middle, clipped to the panel.
			for (const double Hand : { -1.0, 1.0 })
			{
				for (const double Start : { 10.0, 34.0, 58.0 })
				{
					const double Z0 = Start;
					const double Z1 = Start + 12.0;
					const double X0 = 40.0;
					const double X1 = Hand > 0 ? 76.0 : 4.0;
					const double Rise = (X1 - X0) * Hand * 0.6;
					const FVector Band[] = { FVector(X0, 0, Z0), FVector(X1, 0, FMath::Min(Z0 + Rise, 80.0)), FVector(X1, 0, FMath::Min(Z1 + Rise, 80.0)), FVector(X0, 0, Z1) };
					B.Polygon(Band, FVector(0, -1, 0), ESurface::Hazard);
				}
			}
		}

		/** A short post round (8, 8) that keeps vehicles off a corner's sidewalk: dark, a foot a little wider, and amber and dark
		 *  bands in turn over its upper part. */
		void HazardPost(FPieceBuilder& B)
		{
			Column(B, 8, 8, 8, 0, 4, ESurface::Paint);
			Column(B, 8, 8, 6.5, 4, 44, ESurface::Paint);
			Column(B, 8, 8, 6.6, 44, 52, ESurface::Hazard);
			Column(B, 8, 8, 6.5, 52, 58, ESurface::Paint);
			Column(B, 8, 8, 6.6, 58, 66, ESurface::Hazard);
			Column(B, 8, 8, 6.5, 66, 74, ESurface::Paint);
			Column(B, 8, 8, 5, 74, 80, ESurface::Paint);
		}

		/** A post that marks a gore's middle round (10, 10): a dark foot, a white flexible stem and two amber bands near its top. */
		void Delineator(FPieceBuilder& B)
		{
			Column(B, 10, 10, 10, 0, 3, ESurface::Paint);
			Column(B, 10, 10, 4, 3, 58, ESurface::SignWhite);
			Column(B, 10, 10, 4.3, 58, 64, ESurface::Hazard);
			Column(B, 10, 10, 4, 64, 68, ESurface::SignWhite);
			Column(B, 10, 10, 4.3, 68, 74, ESurface::Hazard);
			Column(B, 10, 10, 4, 74, 80, ESurface::SignWhite);
		}

		/** An escalator's side along Y, a metre of it, its inside at X = 0: an aluminium skirt by the steps, a glass panel above
		 *  it -- pale, and dark at night -- and a dark handrail along its top, 1 m up. */
		void Balustrade(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(8, 100, 12), ESurface::Aluminium, 0);
			B.Box(FVector(3, 0, 12), FVector(5, 100, 92), ESurface::Pane, 0);
			B.Box(FVector(1, 0, 92), FVector(7, 100, 100), ESurface::Shadow, 0);
		}

		/**
		 * What is left of a guard rail's span broken (Kits.md, react: Break): its sill, the stubs of its bars bent off 15 cm
		 * up; and the three lengths of its top rail it breaks into, each with the bars under it -- modelled where they were,
		 * so together they are the span as it stood.
		 */
		void RailBroken(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(10, 100, 5), ESurface::Paint, 0);
			for (double Y = 12.5; Y < 100.0; Y += 12.5)
			{
				B.Box(FVector(4, Y - 0.75, 5), FVector(6, Y + 0.75, 20), ESurface::Paint, 0);
			}
		}

		void RailPiece(FPieceBuilder& B, const double Y0, const double Y1)
		{
			B.Box(FVector(0, Y0, 84), FVector(10, Y1, 90), ESurface::Paint, 0);
			for (double Y = 12.5; Y < 100.0; Y += 12.5)
			{
				if (Y > Y0 && Y < Y1)
				{
					B.Box(FVector(4, Y - 0.75, 20), FVector(6, Y + 0.75, 84), ESurface::Paint, 0);
				}
			}
		}

		void RailPiece1(FPieceBuilder& B)
		{
			RailPiece(B, 0.0, 100.0 / 3.0);
		}

		void RailPiece2(FPieceBuilder& B)
		{
			RailPiece(B, 100.0 / 3.0, 200.0 / 3.0);
		}

		void RailPiece3(FPieceBuilder& B)
		{
			RailPiece(B, 200.0 / 3.0, 100.0);
		}

		/** A stop's shelter with its glass broken out of it: posts, roof, advertisements and bench as they were; and the four
		 *  panes it breaks into -- its back's in three, its end's whole -- each where it stood. */
		void BusShelterBroken(FPieceBuilder& B)
		{
			for (const double X0 : { 0.0, 140.0 })
			{
				for (const double Y0 : { 0.0, 390.0 })
				{
					B.Box(FVector(X0, Y0, 0), FVector(X0 + 10, Y0 + 10, 240), ESurface::Paint);
				}
			}
			B.Box(FVector(0, 0, 240), FVector(150, 400, 260), ESurface::Paint, 0);
			B.Box(FVector(1, 262, 20), FVector(7, 390, 230), ESurface::Aluminium, 0);
			B.Box(FVector(0.5, 268, 26), FVector(1, 384, 224), ESurface::Lightbox, 0);
			B.Box(FVector(7, 268, 26), FVector(7.5, 384, 224), ESurface::Lightbox, 0);
			B.Box(FVector(10, 392, 20), FVector(104, 398, 230), ESurface::Aluminium, 0);
			B.Box(FVector(16, 391.5, 26), FVector(98, 392, 224), ESurface::Lightbox, 0);
			B.Box(FVector(16, 398, 26), FVector(98, 398.5, 224), ESurface::Lightbox, 0);
			B.Box(FVector(15, 60, 42), FVector(55, 340, 46), ESurface::Wood, 0);
			for (const double Y0 : { 70.0, 324.0 })
			{
				B.Box(FVector(20, Y0, 0), FVector(50, Y0 + 6, 42), ESurface::Paint);
			}
		}

		void BusShelterGlass1(FPieceBuilder& B)
		{
			B.Box(FVector(3, 10, 20), FVector(5, 94, 230), ESurface::Pane, 0);
		}

		void BusShelterGlass2(FPieceBuilder& B)
		{
			B.Box(FVector(3, 94, 20), FVector(5, 178, 230), ESurface::Pane, 0);
		}

		void BusShelterGlass3(FPieceBuilder& B)
		{
			B.Box(FVector(3, 178, 20), FVector(5, 262, 230), ESurface::Pane, 0);
		}

		void BusShelterGlass4(FPieceBuilder& B)
		{
			B.Box(FVector(10, 3, 20), FVector(100, 5, 230), ESurface::Pane, 0);
		}

		/** A bench broken in two across its middle: each half its frame, and its slats to the break -- nothing of it left
		 *  standing. */
		void BenchHalf(FPieceBuilder& B, const double Y0, const double Y1, const double Frame)
		{
			B.Box(FVector(0, Frame, 0), FVector(6, Frame + 6, 80), ESurface::Paint, 0);
			B.Box(FVector(60, Frame, 0), FVector(64, Frame + 6, 38), ESurface::Paint, 0);
			B.Box(FVector(6, Frame, 38), FVector(70, Frame + 6, 42), ESurface::Paint, 0);
			for (const double X0 : { 12.0, 32.0, 52.0 })
			{
				B.Box(FVector(X0, Y0, 42), FVector(X0 + 18, Y1, 46), ESurface::Wood, 0);
			}
			for (const double Z0 : { 50.0, 66.0 })
			{
				B.Box(FVector(6, Y0, Z0), FVector(10, Y1, Z0 + 10), ESurface::Wood, 0);
			}
		}

		void BenchHalf1(FPieceBuilder& B)
		{
			BenchHalf(B, 0.0, 90.0, 12.0);
		}

		void BenchHalf2(FPieceBuilder& B)
		{
			BenchHalf(B, 90.0, 180.0, 162.0);
		}

		/** A piece standing on the ground: its Z, out of the section, is up. */
		FKitPiece StreetPiece(const TCHAR* Slot, const FVector& Size, const FVector& Pivot, void (*Build)(FPieceBuilder&))
		{
			FKitPiece Out;
			Out.Kit = TEXT("Street");
			Out.Slot = Slot;
			Out.Size = Size;
			Out.Pivot = Pivot;
			Out.Up = FVector::YAxisVector;
			Out.Build = Build;
			return Out;
		}

		/** A decal lying on the ground, as a piece standing on it is modelled. */
		FKitPiece DecalPiece(const TCHAR* Slot, const FVector& Size, const FVector& Pivot, void (*Build)(FPieceBuilder&))
		{
			FKitPiece Out = StreetPiece(Slot, Size, Pivot, Build);
			Out.bDecal = true;
			return Out;
		}

		/** Light alone standing on the ground, as a piece standing on it is modelled. */
		FKitPiece LightPiece(const TCHAR* Slot, const FVector& Size, const FVector& Pivot, void (*Build)(FPieceBuilder&))
		{
			FKitPiece Out = StreetPiece(Slot, Size, Pivot, Build);
			Out.bLightOnly = true;
			return Out;
		}

		/** A piece standing in a wall's face, modelled as a wall's piece is: X along it, Y up, Z through it. */
		FKitPiece FacePiece(const TCHAR* Slot, const FVector& Size, const FVector& Pivot, void (*Build)(FPieceBuilder&))
		{
			FKitPiece Out = StreetPiece(Slot, Size, Pivot, Build);
			Out.Up = FVector::ZAxisVector;
			return Out;
		}
	}

	TArray<FKitPiece> StreetPieces()
	{
		using StreetMeshes::DecalPiece;
		using StreetMeshes::FacePiece;
		using StreetMeshes::LightPiece;
		using StreetMeshes::StreetPiece;
		return {
			StreetPiece(TEXT("Lamp"), FVector(180, 40, 870), FVector(20, 20, 0), &StreetMeshes::Lamp),
			StreetPiece(TEXT("Tree"), FVector(400, 400, 760), FVector(200, 200, 0), &StreetMeshes::Tree),
			StreetPiece(TEXT("TreeBare"), FVector(400, 400, 760), FVector(200, 200, 0), &StreetMeshes::TreeBare),
			StreetPiece(TEXT("SnowPile"), FVector(40, 120, 25), FVector(20, 60, 0), &StreetMeshes::SnowPile),
			StreetPiece(TEXT("Bollard"), FVector(24, 24, 100), FVector(12, 12, 0), &StreetMeshes::Bollard),
			StreetPiece(TEXT("Bench"), FVector(70, 180, 80), FVector(35, 90, 0), &StreetMeshes::Bench),
			StreetPiece(TEXT("Bench_Half1"), FVector(70, 180, 80), FVector(35, 90, 0), &StreetMeshes::BenchHalf1),
			StreetPiece(TEXT("Bench_Half2"), FVector(70, 180, 80), FVector(35, 90, 0), &StreetMeshes::BenchHalf2),
			StreetPiece(TEXT("Kerb"), FVector(30, 100, 12), FVector(15, 0, 0), &StreetMeshes::Kerb),
			StreetPiece(TEXT("SignalStart"), FVector(420, 40, 606), FVector(20, 20, 0), &StreetMeshes::SignalStart),
			StreetPiece(TEXT("SignalEnd"), FVector(420, 40, 606), FVector(20, 20, 0), &StreetMeshes::SignalEnd),
			StreetPiece(TEXT("SignalLamp"), FVector(1, 24, 24), FVector(0.5, 12, 12), &StreetMeshes::SignalLamp),
			StreetPiece(TEXT("Vending"), FVector(77, 100, 183), FVector(38.5, 50, 0), &StreetMeshes::Vending),
			StreetPiece(TEXT("NamePlate"), FVector(8, 92, 277), FVector(4, 46, 0), &StreetMeshes::NamePlate),
			DecalPiece(TEXT("Stain"), FVector(100, 100, 1), FVector(50, 50, 0), &StreetMeshes::Stain),
			StreetPiece(TEXT("StopStart"), FVector(60, 9, 255), FVector(30, 5, 0), &StreetMeshes::StopSignStart),
			StreetPiece(TEXT("StopEnd"), FVector(60, 9, 255), FVector(30, 4, 0), &StreetMeshes::StopSignEnd),
			StreetPiece(TEXT("YieldStart"), FVector(60, 9, 240), FVector(30, 5, 0), &StreetMeshes::GiveWayStart),
			StreetPiece(TEXT("YieldEnd"), FVector(60, 9, 240), FVector(30, 4, 0), &StreetMeshes::GiveWayEnd),
			StreetPiece(TEXT("BusSign"), FVector(50, 60, 270), FVector(25, 30, 0), &StreetMeshes::BusSign),
			StreetPiece(TEXT("BusShelter"), FVector(150, 400, 260), FVector(75, 200, 0), &StreetMeshes::BusShelter),
			StreetPiece(TEXT("BusShelter_Broken"), FVector(150, 400, 260), FVector(75, 200, 0), &StreetMeshes::BusShelterBroken),
			StreetPiece(TEXT("BusShelter_Glass1"), FVector(150, 400, 260), FVector(75, 200, 0), &StreetMeshes::BusShelterGlass1),
			StreetPiece(TEXT("BusShelter_Glass2"), FVector(150, 400, 260), FVector(75, 200, 0), &StreetMeshes::BusShelterGlass2),
			StreetPiece(TEXT("BusShelter_Glass3"), FVector(150, 400, 260), FVector(75, 200, 0), &StreetMeshes::BusShelterGlass3),
			StreetPiece(TEXT("BusShelter_Glass4"), FVector(150, 400, 260), FVector(75, 200, 0), &StreetMeshes::BusShelterGlass4),
			StreetPiece(TEXT("AdColumn"), FVector(120, 120, 300), FVector(60, 60, 0), &StreetMeshes::AdColumn),
			StreetPiece(TEXT("AdCylinder"), FVector(160, 160, 400), FVector(80, 80, 0), &StreetMeshes::AdCylinder),
			StreetPiece(TEXT("Kiosk"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::Kiosk),
			StreetPiece(TEXT("Kiosk_Wrecked"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskWrecked),
			StreetPiece(TEXT("Kiosk_Broken"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskBroken),
			StreetPiece(TEXT("Kiosk_Piece1"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskPiece1),
			StreetPiece(TEXT("Kiosk_Piece2"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskPiece2),
			StreetPiece(TEXT("Kiosk_Piece3"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskPiece3),
			StreetPiece(TEXT("Kiosk_Piece4"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskPiece4),
			StreetPiece(TEXT("Kiosk_Piece5"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskPiece5),
			StreetPiece(TEXT("Kiosk_Piece6"), FVector(240, 160, 260), FVector(120, 80, 0), &StreetMeshes::KioskPiece6),
			FacePiece(TEXT("GateLeaf"), FVector(600, 400, 20), FVector(0, 0, 10), &StreetMeshes::GateLeaf),
			StreetPiece(TEXT("HoloBase"), FVector(120, 120, 31), FVector(60, 60, 0), &StreetMeshes::HoloBase),
			LightPiece(TEXT("Hologram"), FVector(240, 240, 400), FVector(120, 120, 0), &StreetMeshes::Hologram),
			StreetPiece(TEXT("Rail"), FVector(10, 100, 90), FVector(5, 0, 0), &StreetMeshes::Rail),
			StreetPiece(TEXT("Rail_Broken"), FVector(10, 100, 90), FVector(5, 0, 0), &StreetMeshes::RailBroken),
			StreetPiece(TEXT("Rail_Piece1"), FVector(10, 100, 90), FVector(5, 0, 0), &StreetMeshes::RailPiece1),
			StreetPiece(TEXT("Rail_Piece2"), FVector(10, 100, 90), FVector(5, 0, 0), &StreetMeshes::RailPiece2),
			StreetPiece(TEXT("Rail_Piece3"), FVector(10, 100, 90), FVector(5, 0, 0), &StreetMeshes::RailPiece3),
			StreetPiece(TEXT("RailPost"), FVector(10, 10, 95), FVector(5, 5, 0), &StreetMeshes::RailPost),
			StreetPiece(TEXT("Bin"), FVector(50, 50, 90), FVector(25, 25, 0), &StreetMeshes::Bin),
			StreetPiece(TEXT("Litter"), FVector(100, 100, 6), FVector(50, 50, 0), &StreetMeshes::Litter),
			StreetPiece(TEXT("Cushion"), FVector(80, 450, 85), FVector(40, 0, 0), &StreetMeshes::Cushion),
			StreetPiece(TEXT("Delineator"), FVector(20, 20, 80), FVector(10, 10, 0), &StreetMeshes::Delineator),
			StreetPiece(TEXT("Balustrade"), FVector(8, 100, 100), FVector(0, 0, 0), &StreetMeshes::Balustrade),
			StreetPiece(TEXT("DirectionPost"), FVector(20, 20, 730), FVector(0, 0, 0), &StreetMeshes::DirectionPost),
			StreetPiece(TEXT("DirectionArm"), FVector(600, 18, 18), FVector(0, 0, 0), &StreetMeshes::DirectionArm),
			StreetPiece(TEXT("DirectionPlate"), FVector(440, 12, 240), FVector(0, 0, 0), &StreetMeshes::DirectionPlate),
			StreetPiece(TEXT("LightColumn"), FVector(30, 30, 340), FVector(15, 15, 0), &StreetMeshes::LightColumn),
			StreetPiece(TEXT("HazardPost"), FVector(16, 16, 80), FVector(8, 8, 0), &StreetMeshes::HazardPost),
			StreetPiece(TEXT("Manhole"), FVector(80, 80, 2), FVector(40, 40, 0), &StreetMeshes::Manhole),
			StreetPiece(TEXT("Drain"), FVector(45, 75, 2), FVector(22.5, 37.5, 0), &StreetMeshes::Drain),
			StreetPiece(TEXT("Cover"), FVector(60, 80, 1.5), FVector(30, 40, 0), &StreetMeshes::Cover),
			StreetPiece(TEXT("Leaf"), FVector(12, 8, 1.5), FVector(6, 4, 0), &StreetMeshes::Leaf),
			StreetPiece(TEXT("Paper"), FVector(16, 21, 2), FVector(8, 10.5, 0), &StreetMeshes::Paper),
			StreetPiece(TEXT("Butt"), FVector(3.2, 0.8, 0.8), FVector(1.6, 0.4, 0), &StreetMeshes::Butt),
			StreetPiece(TEXT("Umbrella"), FVector(100, 100, 100), FVector(50, 50, 0), &StreetMeshes::Umbrella),
		};
	}
}
