// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySignalLamps.h"

#include "DreamCityData.h"

namespace DreamCitySignalLampsPrivate
{
	/** How far in front of its lens a lamp's middle stands, cm: the lamp is a centimetre thick, and clear of the lens. */
	constexpr double InFront = 0.6;
}

namespace DreamCity::Signals
{
	TArray<FDreamCitySignalHead> HeadsOf(const UDreamCityData& City, const FDreamCityVehicleSim& Sim)
	{
		const FDreamCityNetwork& Network = City.Network;
		TArray<FDreamCitySignalHead> Heads;
		for (const FDreamCityPoint& Point : City.Points)
		{
			if (!Point.HasTag(Signal) || !Point.Junction.IsValid())
			{
				continue;
			}
			const int32 Node = Network.FindNode(Point.Junction);
			const int32 SubEdge = Network.FindSubEdge(Point.Road);
			if (Node == INDEX_NONE || SubEdge == INDEX_NONE)
			{
				continue;
			}
			// The road's other end: the junction its traffic comes from.
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const int32 From = Edge.StartNode == Node ? Edge.EndNode : Edge.EndNode == Node ? Edge.StartNode : INDEX_NONE;
			EDreamCitySignal Shown = EDreamCitySignal::None;
			double For = 0.0;
			if (From == INDEX_NONE || !Sim.LightOf(Node, From, Shown, For))
			{
				continue;
			}
			FDreamCitySignalHead& Head = Heads.AddDefaulted_GetRef();
			Head.Node = Node;
			Head.Road = From;
			Head.Location = Point.Location;
			Head.Forward = (Point.Forward * FVector(1.0, 1.0, 0.0)).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
			Head.bUpright = Point.HasTag(Upright);
		}
		return Heads;
	}

	FTransform LampOf(const FDreamCitySignalHead& Head, const EDreamCitySignal Light, const double Spacing, const bool bKeepRight)
	{
		using namespace DreamCitySignalLampsPrivate;
		// Red first: at the top, or nearest the road's middle -- on the left of a driver facing the head, who looks along
		// -Forward, where traffic keeps right, on the right where it keeps left.
		const FVector DriversRight(Head.Forward.Y, -Head.Forward.X, 0.0);
		const FVector TowardsRed = Head.bUpright ? FVector::UpVector : bKeepRight ? -DriversRight : DriversRight;
		const double Along = Light == EDreamCitySignal::Red ? 1.0 : Light == EDreamCitySignal::Green ? -1.0 : 0.0;
		const FVector Location = Head.Location + Head.Forward * InFront + TowardsRed * (Along * Spacing);
		return FTransform(FRotationMatrix::MakeFromXZ(Head.Forward, FVector::UpVector).ToQuat(), Location);
	}
}
