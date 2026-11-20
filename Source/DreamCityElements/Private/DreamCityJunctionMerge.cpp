// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityJunctionMerge.h"

namespace DreamCityJunctionMergePrivate
{
	// A road leg's far end stands in for where the road goes, so a moved junction can re-aim its legs.
	constexpr double FreeLegReach = 5000.0;

	struct FGroup
	{
		TArray<int32> Members; // sites, ascending
		FVector2D Center = FVector2D::ZeroVector;
		FDreamCityId MinNode;
		bool bAlive = true;
	};

	struct FGroupLeg
	{
		FDreamCityJunctionLeg Leg;
		int32 Link = INDEX_NONE;
	};

	struct FCandidate
	{
		int32 Link = INDEX_NONE;
		int32 GroupA = INDEX_NONE;
		int32 GroupB = INDEX_NONE;
		double Needed = 0;
		double Length = 0;
		int32 Degree = 0;
		bool bAllowed = false;
		EDreamCityJunctionMergeRefusal Refusal = EDreamCityJunctionMergeRefusal::TooManyRoads;
		FDreamCityId LowNode;
		FDreamCityId HighNode;
	};

	double AngleOf(const FVector2D& V)
	{
		double Angle = FMath::Atan2(V.Y, V.X);
		if (Angle < 0)
		{
			Angle += UE_DOUBLE_TWO_PI;
		}
		return Angle;
	}

	class FPlanner
	{
	public:
		FPlanner(const TArray<FDreamCityJunctionSite>& InSites, const TArray<FDreamCityJunctionLink>& InLinks, const FDreamCityJunctionMergeSettings& InSettings)
			: Sites(InSites)
			, Links(InLinks)
			, Settings(InSettings)
		{
			GroupOf.SetNum(Sites.Num());
			for (int32 Site = 0; Site < Sites.Num(); ++Site)
			{
				FGroup& Group = Groups.AddDefaulted_GetRef();
				Group.Members.Add(Site);
				Group.Center = Sites[Site].Center;
				Group.MinNode = Sites[Site].Node;
				GroupOf[Site] = Site;
			}
			Stamps.Init(0, Groups.Num());
			SiteLinks.SetNum(Sites.Num());
			for (int32 Link = 0; Link < Links.Num(); ++Link)
			{
				if (Sites.IsValidIndex(Links[Link].SiteA) && Sites.IsValidIndex(Links[Link].SiteB))
				{
					SiteLinks[Links[Link].SiteA].Add(Link);
					SiteLinks[Links[Link].SiteB].Add(Link);
				}
			}
		}

		/** Where the road on a leg leads: the site at the far end of its link, or a point far along it. */
		FVector2D FarEnd(const int32 Site, const int32 LegIndex) const
		{
			const FDreamCityJunctionSite& From = Sites[Site];
			const int32 Link = From.LegLinks.IsValidIndex(LegIndex) ? From.LegLinks[LegIndex] : INDEX_NONE;
			if (Links.IsValidIndex(Link))
			{
				const int32 Other = Links[Link].SiteA == Site ? Links[Link].SiteB : Links[Link].SiteA;
				if (Sites.IsValidIndex(Other))
				{
					return Groups[GroupOf[Other]].Center;
				}
			}
			return From.Center + From.Legs[LegIndex].Direction.GetSafeNormal() * FreeLegReach;
		}

		/** Whether two roads of a set of sites taken as one junction run each in one straight stretch to one other junction: the
		 *  merge ends both at the two junctions, so one lies on the other. */
		bool TwoStraightToOne(const TArray<int32>& Members) const
		{
			TArray<int32> Reached;
			for (const int32 Site : Members)
			{
				const FDreamCityJunctionSite& From = Sites[Site];
				for (int32 LegIndex = 0; LegIndex < From.Legs.Num(); ++LegIndex)
				{
					const int32 Link = From.LegLinks.IsValidIndex(LegIndex) ? From.LegLinks[LegIndex] : INDEX_NONE;
					if (!Links.IsValidIndex(Link) || !From.LegStraight.IsValidIndex(LegIndex) || !From.LegStraight[LegIndex])
					{
						continue;
					}
					const int32 Other = Links[Link].SiteA == Site ? Links[Link].SiteB : Links[Link].SiteA;
					if (!Sites.IsValidIndex(Other) || Members.Contains(Other))
					{
						continue;
					}
					const int32 OtherGroup = GroupOf[Other];
					if (Reached.Contains(OtherGroup))
					{
						return true;
					}
					Reached.Add(OtherGroup);
				}
			}
			return false;
		}

		/** The legs of a set of sites taken as one junction at Center: every leg except those joining two members. */
		TArray<FGroupLeg> LegsOf(const TArray<int32>& Members, const FVector2D& Center) const
		{
			TArray<FGroupLeg> Result;
			for (const int32 Site : Members)
			{
				const FDreamCityJunctionSite& From = Sites[Site];
				for (int32 LegIndex = 0; LegIndex < From.Legs.Num(); ++LegIndex)
				{
					const int32 Link = From.LegLinks.IsValidIndex(LegIndex) ? From.LegLinks[LegIndex] : INDEX_NONE;
					if (Links.IsValidIndex(Link))
					{
						const int32 Other = Links[Link].SiteA == Site ? Links[Link].SiteB : Links[Link].SiteA;
						if (Members.Contains(Other))
						{
							continue;
						}
					}
					FGroupLeg& Leg = Result.AddDefaulted_GetRef();
					Leg.Leg = From.Legs[LegIndex];
					Leg.Link = Link;
					// A site that has not moved keeps its legs exactly as given; a moved one re-aims them.
					if (!Center.Equals(From.Center, 1e-6))
					{
						const FVector2D Aim = FarEnd(Site, LegIndex) - Center;
						if (!Aim.IsNearlyZero())
						{
							Leg.Leg.Direction = Aim.GetSafeNormal();
						}
					}
				}
			}
			return Result;
		}

		/** The merged junction stands where its most important sites stand. */
		FVector2D CenterOf(const TArray<int32>& Members) const
		{
			int32 BestRank = TNumericLimits<int32>::Lowest();
			for (const int32 Site : Members)
			{
				BestRank = FMath::Max(BestRank, Sites[Site].ClassRank);
			}
			FVector2D Sum = FVector2D::ZeroVector;
			int32 Count = 0;
			for (const int32 Site : Members)
			{
				if (Sites[Site].ClassRank == BestRank)
				{
					Sum += Sites[Site].Center;
					++Count;
				}
			}
			return Sum / FMath::Max(Count, 1);
		}

		/** What a group's face needs along each of its linked legs, plus that leg's crossing. */
		TMap<int32, double> NeedsAlongLinks(const int32 GroupIndex) const
		{
			const FGroup& Group = Groups[GroupIndex];
			const TArray<FGroupLeg> Legs = LegsOf(Group.Members, Group.Center);
			FDreamCityJunctionInput Input = Settings.Shaping;
			Input.Center = Group.Center;
			Input.Legs.Reset();
			for (const FGroupLeg& Leg : Legs)
			{
				FDreamCityJunctionLeg Copy = Leg.Leg;
				Copy.Available = TNumericLimits<double>::Max();
				Input.Legs.Add(Copy);
			}
			const FDreamCityJunction Shaped = ShapeJunction(Input);
			TMap<int32, double> Needs;
			for (int32 Index = 0; Index < Legs.Num(); ++Index)
			{
				if (Legs[Index].Link != INDEX_NONE)
				{
					Needs.Add(Legs[Index].Link, Shaped.Cuts[Index].Needed + Legs[Index].Leg.CrossingDepth);
				}
			}
			return Needs;
		}

		/** The road between the two groups, shortened or lengthened by how far each group's centre moved along it. */
		double LengthNow(const int32 Link) const
		{
			const FDreamCityJunctionLink& Road = Links[Link];
			const FVector2D AtA = Sites[Road.SiteA].Center;
			const FVector2D AtB = Sites[Road.SiteB].Center;
			const FVector2D Along = (AtB - AtA).GetSafeNormal();
			const double ShiftA = FVector2D::DotProduct(Groups[GroupOf[Road.SiteA]].Center - AtA, Along);
			const double ShiftB = FVector2D::DotProduct(Groups[GroupOf[Road.SiteB]].Center - AtB, -Along);
			return Road.Length - ShiftA - ShiftB;
		}

		void Evaluate(FCandidate& Candidate) const
		{
			const FGroup& A = Groups[Candidate.GroupA];
			const FGroup& B = Groups[Candidate.GroupB];
			Candidate.LowNode = A.MinNode < B.MinNode ? A.MinNode : B.MinNode;
			Candidate.HighNode = A.MinNode < B.MinNode ? B.MinNode : A.MinNode;

			TArray<int32> Members = A.Members;
			Members.Append(B.Members);
			Members.Sort();
			const FVector2D Center = CenterOf(Members);
			const TArray<FGroupLeg> Legs = LegsOf(Members, Center);
			Candidate.Degree = Legs.Num();

			if (FVector2D::Distance(A.Center, B.Center) > Settings.MaxMergeDistance)
			{
				Candidate.Refusal = EDreamCityJunctionMergeRefusal::TooFar;
				return;
			}
			if (Candidate.Degree > Settings.MaxDegree)
			{
				Candidate.Refusal = EDreamCityJunctionMergeRefusal::TooManyRoads;
				return;
			}
			TArray<double> Angles;
			for (const FGroupLeg& Leg : Legs)
			{
				Angles.Add(AngleOf(Leg.Leg.Direction));
			}
			Angles.Sort();
			for (int32 Index = 0; Index < Angles.Num(); ++Index)
			{
				double Gap = Index + 1 < Angles.Num() ? Angles[Index + 1] - Angles[Index] : Angles[0] + UE_DOUBLE_TWO_PI - Angles[Index];
				if (Angles.Num() > 1 && Gap < Settings.MinLegAngle)
				{
					Candidate.Refusal = EDreamCityJunctionMergeRefusal::RoadsTooClose;
					return;
				}
			}
			// Two roads each one straight stretch to one other junction, however they leave as they stand now: merged, they leave it
			// together, one on the other.
			if (TwoStraightToOne(Members))
			{
				Candidate.Refusal = EDreamCityJunctionMergeRefusal::RoadsTooClose;
				return;
			}
			Candidate.bAllowed = true;
		}

		void Merge(const int32 Into, const int32 From)
		{
			FGroup& Target = Groups[Into];
			FGroup& Source = Groups[From];
			Target.Members.Append(Source.Members);
			Target.Members.Sort();
			for (const int32 Site : Source.Members)
			{
				GroupOf[Site] = Into;
			}
			Target.MinNode = Source.MinNode < Target.MinNode ? Source.MinNode : Target.MinNode;
			Source.Members.Reset();
			Source.bAlive = false;
			Target.Center = CenterOf(Target.Members);
		}

		FDreamCityJunctionMergePlan Run()
		{
			TArray<FCandidate> Refused;
			// What each group's face needs along its links, kept from round to round until a merge changes the group or
			// moves a group its roads lead to.
			TMap<int32, TMap<int32, double>> Needs;
			const auto Forget = [this, &Needs](const int32 Group)
			{
				Needs.Remove(Group);
				++Stamps[Group];
			};
			// What each link came to, kept from round to round while what it was made of is as it was: its two groups, each as
			// it was stamped -- their members, their centres and the centres their roads lead to.
			struct FKept
			{
				int32 GroupA = INDEX_NONE;
				int32 GroupB = INDEX_NONE;
				uint32 StampA = 0;
				uint32 StampB = 0;
				bool bOverlaps = false;
				FCandidate Candidate;
			};
			TArray<FKept> Kept;
			Kept.SetNum(Links.Num());
			// Every round merges two groups or ends the plan, so there are never more rounds than sites: a city with
			// hundreds of near junctions has every one of them merged or reported.
			for (int32 Round = 0; Round < Sites.Num(); ++Round)
			{
				// Every overlap between two groups, at their current centres and shapes.
				TArray<FCandidate> Candidates;
				for (int32 Link = 0; Link < Links.Num(); ++Link)
				{
					const FDreamCityJunctionLink& Road = Links[Link];
					if (!Sites.IsValidIndex(Road.SiteA) || !Sites.IsValidIndex(Road.SiteB))
					{
						continue;
					}
					const int32 GroupA = GroupOf[Road.SiteA];
					const int32 GroupB = GroupOf[Road.SiteB];
					if (GroupA == GroupB)
					{
						continue;
					}
					FKept& Was = Kept[Link];
					if (Was.GroupA == GroupA && Was.GroupB == GroupB && Was.StampA == Stamps[GroupA] && Was.StampB == Stamps[GroupB])
					{
						if (Was.bOverlaps)
						{
							Candidates.Add(Was.Candidate);
						}
						continue;
					}
					for (const int32 Group : { GroupA, GroupB })
					{
						if (!Needs.Contains(Group))
						{
							Needs.Add(Group, NeedsAlongLinks(Group));
						}
					}
					FCandidate Candidate;
					Candidate.Link = Link;
					Candidate.GroupA = GroupA;
					Candidate.GroupB = GroupB;
					Candidate.Needed = Needs[GroupA].FindRef(Link) + Needs[GroupB].FindRef(Link);
					Candidate.Length = LengthNow(Link);
					Was.GroupA = GroupA;
					Was.GroupB = GroupB;
					Was.StampA = Stamps[GroupA];
					Was.StampB = Stamps[GroupB];
					Was.bOverlaps = Candidate.Needed > Candidate.Length + UE_KINDA_SMALL_NUMBER;
					if (!Was.bOverlaps)
					{
						continue;
					}
					Evaluate(Candidate);
					Was.Candidate = Candidate;
					Candidates.Add(Candidate);
				}
				if (Candidates.IsEmpty())
				{
					Refused.Reset();
					break;
				}

				// Fewest roads first, then the worst overlap, then identity order.
				Candidates.Sort([](const FCandidate& A, const FCandidate& B)
				{
					if (A.bAllowed != B.bAllowed)
					{
						return A.bAllowed;
					}
					if (A.Degree != B.Degree)
					{
						return A.Degree < B.Degree;
					}
					const double OverlapA = A.Needed - A.Length;
					const double OverlapB = B.Needed - B.Length;
					if (OverlapA != OverlapB)
					{
						return OverlapA > OverlapB;
					}
					if (A.LowNode != B.LowNode)
					{
						return A.LowNode < B.LowNode;
					}
					return A.HighNode < B.HighNode;
				});

				if (!Candidates[0].bAllowed)
				{
					Refused = Candidates;
					break;
				}
				// The group holding the smaller identity absorbs the other, so group numbering follows identity.
				const FCandidate& Best = Candidates[0];
				const bool bAFirst = Groups[Best.GroupA].MinNode < Groups[Best.GroupB].MinNode;
				const int32 Into = bAFirst ? Best.GroupA : Best.GroupB;
				const int32 From = bAFirst ? Best.GroupB : Best.GroupA;
				Merge(Into, From);

				// The merged group is shaped again, and so is every group with a road to it: a moved group aims its
				// roads at where they lead, which is now the merged group's centre.
				Forget(Into);
				Forget(From);
				for (const int32 Site : Groups[Into].Members)
				{
					for (const int32 Link : SiteLinks[Site])
					{
						const FDreamCityJunctionLink& Road = Links[Link];
						if (GroupOf[Road.SiteA] == Into)
						{
							Forget(GroupOf[Road.SiteB]);
						}
						if (GroupOf[Road.SiteB] == Into)
						{
							Forget(GroupOf[Road.SiteA]);
						}
					}
				}
			}

			FDreamCityJunctionMergePlan Plan;
			TArray<int32> Order;
			for (int32 Group = 0; Group < Groups.Num(); ++Group)
			{
				if (Groups[Group].bAlive)
				{
					Order.Add(Group);
				}
			}
			Order.Sort([this](const int32 A, const int32 B) { return Groups[A].Members[0] < Groups[B].Members[0]; });
			TMap<int32, int32> OutputIndex;
			for (const int32 Group : Order)
			{
				OutputIndex.Add(Group, Plan.Groups.Num());
				Plan.Groups.Add(Groups[Group].Members);
				Plan.Centers.Add(Groups[Group].Center);
			}
			for (const FCandidate& Candidate : Refused)
			{
				FDreamCityJunctionConflict& Conflict = Plan.Conflicts.AddDefaulted_GetRef();
				Conflict.GroupA = OutputIndex.FindRef(Candidate.GroupA);
				Conflict.GroupB = OutputIndex.FindRef(Candidate.GroupB);
				Conflict.Link = Candidate.Link;
				Conflict.Needed = Candidate.Needed;
				Conflict.Length = Candidate.Length;
				Conflict.Refusal = Candidate.Refusal;
			}
			Plan.Conflicts.Sort([](const FDreamCityJunctionConflict& A, const FDreamCityJunctionConflict& B)
			{
				return A.GroupA != B.GroupA ? A.GroupA < B.GroupA : A.GroupB < B.GroupB;
			});
			return Plan;
		}

	private:
		const TArray<FDreamCityJunctionSite>& Sites;
		const TArray<FDreamCityJunctionLink>& Links;
		const FDreamCityJunctionMergeSettings& Settings;
		TArray<FGroup> Groups;
		TArray<int32> GroupOf;

		/** Each group's stamp, changed whenever what its face needs may have: the group merged, or a group its roads lead to. */
		TArray<uint32> Stamps;

		/** For each site, the links that end at it. */
		TArray<TArray<int32>> SiteLinks;
	};
}

FDreamCityJunctionMergePlan PlanJunctionMerges(const TArray<FDreamCityJunctionSite>& Sites, const TArray<FDreamCityJunctionLink>& Links,
	const FDreamCityJunctionMergeSettings& Settings)
{
	DreamCityJunctionMergePrivate::FPlanner Planner(Sites, Links, Settings);
	return Planner.Run();
}
