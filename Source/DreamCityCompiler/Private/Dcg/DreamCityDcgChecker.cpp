// Copyright DreamMoon. All Rights Reserved.

// The .dcg front end's last pass: resolves names, checks dimensions (a length is not an angle), binds operator
// arguments and symbol sizes, and emits the grammar IR. Names are case-sensitive; two symbols that differ only in
// case are an error, since the IR names them with FNames, which do not tell them apart. A street profile is checked as
// a grammar is, but starts from Section, reads road.* instead of lot.* and edge.*, and builds no roofs or polygons.

#include "DreamCityDcgCompiler.h"

#include "Dcg/DreamCityDcgSyntax.h"
#include "Text/DreamCityTextExpr.h"
#include "Text/DreamCityTextStatements.h"
#include "DreamCityFit.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityBrands.h"
#include "DreamCityKit.h"
#include "DreamCityLettering.h"

namespace DreamCity::Dcg
{
	namespace Codes = DreamCity::GrammarCodes;

	namespace
	{
		using namespace DreamCity::Text;

		const TCHAR* const CategoryNames[] = { TEXT("Front"), TEXT("Side"), TEXT("Back"), TEXT("Party"), TEXT("Top"), TEXT("Bottom"), TEXT("Ridge"), TEXT("Hip"), TEXT("Valley") };
		constexpr int32 NumCategories = 9;
		static_assert(UE_ARRAY_COUNT(CategoryNames) == NumCategories, "one name per EDreamCityFaceCategory");

		int32 CategoryIndex(const FStringView Name)
		{
			for (int32 Index = 0; Index < NumCategories; ++Index)
			{
				if (Name.Equals(CategoryNames[Index], ESearchCase::CaseSensitive))
				{
					return Index;
				}
			}
			return INDEX_NONE;
		}

		class FChecker final : public FExprCompiler
		{
		public:
			FChecker(const FAstFile& InFile, const FAstGrammar& InAst, const FDreamCityKit* InKit, const FLineTable& InLines, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FExprCompiler(InFile, TextCodeTable(), InDiagnostics)
				, File(InFile)
				, GrammarAst(InAst)
				, Kit(InKit)
				, Lines(InLines)
			{
			}

			void Run(FDreamCityGrammarIR& Out)
			{
				IR = &Out;
				ExprOut = &Out.Expressions;
				Out.Name = FName(GrammarAst.Name);
				Out.bProfile = GrammarAst.bProfile;
				Header();

				for (const FAstConst& Const : GrammarAst.Consts)
				{
					if (FindConst(Const.Name) != INDEX_NONE)
					{
						Error(Codes::DuplicateName, Const.Pos, FString::Printf(TEXT("const %s is defined twice"), *Const.Name));
						continue;
					}
					FAllowed Allowed;
					Allowed.bKit = true;
					Allowed.Consts = ConstNames.Num();
					Allowed.Where = TEXT("in a const, which may use numbers, kit sizes and earlier consts only");
					EDim Dim = EDim::Error;
					FDreamCityGrammarConst& Compiled = Out.Consts.AddDefaulted_GetRef();
					Compiled.Name = FName(Const.Name);
					Compiled.Value = CompileExpr(Const.Value, Allowed, Dim);
					ConstNames.Add(Const.Name);
					ConstDims.Add(Dim);
				}

				for (const FAstRule& Rule : GrammarAst.Rules)
				{
					DeclareSymbol(Rule.Symbol, Rule.Pos);
				}
				for (const FAstRule& Rule : GrammarAst.Rules)
				{
					CompileRule(Rule);
				}

				CheckDoorLots();
				CheckReachability();
				ResolveAutoSizes();
				CheckSplitSizes();

				// A yard grammar starts each piece of ground as the symbol of its kind, and has no Lot.
				if (Out.bYard)
				{
					if (!DreamCity::YardStarts::All().ContainsByPredicate([this](const FName& Kind) { return FindSymbol(Kind.ToString()) != INDEX_NONE; }))
					{
						Error(Codes::NoStartSymbol, GrammarAst.Pos, FString::Printf(TEXT("yard grammar %s has a rule for no kind of ground: it starts each as FrontYard, SideYard, BackYard, CornerYard, Courtyard, Spare, Door, Drive or GapYard"),
							*GrammarAst.Name));
					}
					return;
				}
				// A room grammar starts its room as Room.
				if (Out.bRoom)
				{
					Out.Start = FindSymbol(TEXT("Room"));
					if (Out.Start == INDEX_NONE)
					{
						Error(Codes::RoomNoStart, GrammarAst.Pos, FString::Printf(TEXT("room grammar %s has no rule for Room, the symbol a room starts as"), *GrammarAst.Name));
					}
					return;
				}
				Out.Start = FindSymbol(Out.bProfile ? TEXT("Section") : TEXT("Lot"));
				if (Out.Start == INDEX_NONE)
				{
					Error(Codes::NoStartSymbol, GrammarAst.Pos, Out.bProfile
						? FString::Printf(TEXT("profile %s has no rule for Section, the symbol every piece of road starts as"), *GrammarAst.Name)
						: FString::Printf(TEXT("grammar %s has no rule for Lot, the symbol every lot starts as"), *GrammarAst.Name));
				}
			}

			/** Where the header names the Kit; unset when it names none. */
			FSourcePos KitPos;

		private:
			const FAstFile& File;
			const FAstGrammar& GrammarAst;
			const FDreamCityKit* Kit;
			const FLineTable& Lines;
			FDreamCityGrammarIR* IR = nullptr;

			TArray<FString> ConstNames;
			TArray<EDim> ConstDims;
			TArray<FString> SymbolNames;

			/** The rule being compiled, whose groups the names it reads are looked for in. */
			const FAstRule* CurrentRule = nullptr;

			struct FSymbolInfo
			{
				bool bSizeDeclared = false;
				FSourcePos SizePos;
			};
			TArray<FSymbolInfo> SymbolInfo;

			struct FPendingSplit
			{
				int32 Rule = INDEX_NONE;
				TArray<FSourcePos> SymbolPos;
			};
			TArray<FPendingSplit> PendingSplits;

			/** Where a street profile's rules read lot.*, by the symbol of the rule: allowed only on a door's ground (CheckDoorLots). */
			struct FDoorLotRead
			{
				int32 Symbol = INDEX_NONE;
				FSourcePos Pos;
			};
			TArray<FDoorLotRead> DoorLotReads;

			// -------------------------------------------------------------- names

			int32 FindConst(const FString& Name) const
			{
				for (int32 Index = 0; Index < ConstNames.Num(); ++Index)
				{
					if (ConstNames[Index].Equals(Name, ESearchCase::CaseSensitive))
					{
						return Index;
					}
				}
				return INDEX_NONE;
			}

			/**
			 * The symbol a name the rule being compiled reads stands for: looked for in its own symbol's group first -- the
			 * rule of L00 reads Cell as L00.Cell where a group L00 holds a rule of Cell -- then in each group it is written in,
			 * inner first, then at the grammar's top.
			 */
			int32 ResolveSymbol(const FString& Name) const
			{
				if (CurrentRule)
				{
					TArray<FString> Groups = { CurrentRule->Symbol };
					for (FString Group = CurrentRule->Group; !Group.IsEmpty();)
					{
						Groups.Add(Group);
						int32 Dot = INDEX_NONE;
						Group = Group.FindLastChar(TEXT('.'), Dot) ? Group.Left(Dot) : FString();
					}
					for (const FString& Group : Groups)
					{
						const int32 Found = FindSymbol(Group + TEXT(".") + Name);
						if (Found != INDEX_NONE)
						{
							return Found;
						}
					}
				}
				return FindSymbol(Name);
			}

			int32 FindSymbol(const FString& Name) const
			{
				for (int32 Index = 0; Index < SymbolNames.Num(); ++Index)
				{
					if (SymbolNames[Index].Equals(Name, ESearchCase::CaseSensitive))
					{
						return Index;
					}
				}
				return INDEX_NONE;
			}

			void DeclareSymbol(const FString& Name, const FSourcePos& Pos)
			{
				if (FindSymbol(Name) != INDEX_NONE)
				{
					return;
				}
				for (const FString& Existing : SymbolNames)
				{
					if (Existing.Equals(Name, ESearchCase::IgnoreCase))
					{
						Error(Codes::DuplicateName, Pos, FString::Printf(TEXT("%s differs from %s only in case; symbols must differ in more than that"), *Name, *Existing));
						break;
					}
				}
				if (!Name.IsEmpty() && !FChar::IsUpper(Name[0]))
				{
					Warning(Codes::SymbolCase, Pos, FString::Printf(TEXT("rule symbols are PascalCase; %s starts in lower case"), *Name));
				}
				FDreamCityGrammarSymbol& Symbol = IR->Symbols.AddDefaulted_GetRef();
				Symbol.Name = FName(Name);
				Symbol.Line = Pos.Line;
				Symbol.Column = Pos.Column;
				SymbolNames.Add(Name);
				SymbolInfo.AddDefaulted();
			}

			// -------------------------------------------------------------- expressions

			virtual int32 CompileName(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim) override
			{
				const int32 Const = FindConst(Expr.Text);
				if (Const != INDEX_NONE)
				{
					if (Const >= Allowed.Consts)
					{
						Error(Codes::NotConstant, Expr.Pos, FString::Printf(TEXT("const %s cannot be used %s"), *Expr.Text, Allowed.Where));
						return INDEX_NONE;
					}
					Dim = ConstDims[Const];
					const int32 Node = Emit(EDreamCityExprOp::Const);
					IR->Expressions[Node].Index = Const;
					return Node;
				}
				if (FindSymbol(Expr.Text) != INDEX_NONE)
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s is a rule symbol, not a value"), *Expr.Text));
				}
				else if (Expr.Text.Equals(TEXT("vista"), ESearchCase::CaseSensitive))
				{
					// How long a straight run of street looks at the middle of the scope's box, where near.* reads.
					if (!Allow(Allowed.bRoad || Allowed.bCorner || Allowed.bGore || Allowed.bLot, Expr.Pos, TEXT("vista"), Allowed))
					{
						return INDEX_NONE;
					}
					Dim = EDim::Length;
					return Emit(EDreamCityExprOp::Vista);
				}
				else if (Expr.Text == TEXT("lot") || Expr.Text == TEXT("scope") || Expr.Text == TEXT("edge") || Expr.Text == TEXT("Kit") || Expr.Text == TEXT("road") || Expr.Text == TEXT("corner")
					|| Expr.Text == TEXT("gore") || Expr.Text == TEXT("field") || Expr.Text == TEXT("yard") || Expr.Text == TEXT("room") || Expr.Text == TEXT("dist") || Expr.Text == TEXT("season"))
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s needs a member, as in lot.height, road.width, corner.legs, gore.length, yard.depth, dist.Front, season.Autumn or scope.size.x"), *Expr.Text));
				}
				else
				{
					Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("unknown name %s"), *Expr.Text));
				}
				return INDEX_NONE;
			}

			virtual const TCHAR* MemberRoots() const override
			{
				return IR && IR->bCorner ? TEXT("corner, field, season, near, dist, scope and Kit") : IR && IR->bGore ? TEXT("gore, field, season, near, dist, scope and Kit")
					: IR && IR->bProfile ? TEXT("road, field, season, near, dist, scope and Kit") : IR && IR->bYard ? TEXT("yard, lot, field, season, near, dist, scope, edge and Kit")
					: IR && IR->bRoom ? TEXT("room, lot, field, season, near, dist, scope, edge and Kit")
					: TEXT("lot, field, season, near, dist, scope, edge and Kit");
			}

			virtual int32 CompileMember(const TConstArrayView<FString> Parts, const FSourcePos& Pos, const FAllowed& Allowed, EDim& Dim) override
			{
				const FString& Root = Parts[0];
				const FString Joined = FString::Join(Parts, TEXT("."));

				if (Root.Equals(TEXT("lot"), ESearchCase::CaseSensitive))
				{
					// A street profile's rule reads the lot of the door whose ground it stands on, which only the whole profile
					// can say it does (CheckDoorLots).
					const bool bOnDoorGround = !Allowed.bLot && Allowed.bRoad && CurrentRule;
					if (!bOnDoorGround && !Allow(Allowed.bLot, Pos, TEXT("lot.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() != 2)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a lot value is lot.<name>"), *Joined));
						return INDEX_NONE;
					}
					if (bOnDoorGround)
					{
						DoorLotReads.Add({ FindSymbol(CurrentRule->Symbol), Pos });
					}
					const FString& Name = Parts[1];
					Dim = LotValueDim(Name);
					const int32 Node = Emit(EDreamCityExprOp::LotValue);
					IR->Expressions[Node].Name = FName(Name);
					return Node;
				}

				if (Root.Equals(TEXT("road"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bRoad, Pos, TEXT("road.*"), Allowed))
					{
						return INDEX_NONE;
					}
					using namespace DreamCity::RoadValues;
					const FName Lengths[] = { Width, Sidewalk, Median, Length, Parking, U };
					const FName Counts[] = { Lanes, Forward, Backward, Layer, Titled, Grade, Doors, ShopDoors, HomeDoors, Drives, Advertising };
					const auto Has = [&Parts](const TConstArrayView<FName> Names)
					{
						return Names.ContainsByPredicate([&Parts](const FName& Each) { return Each.ToString().Equals(Parts[1], ESearchCase::CaseSensitive); });
					};
					if (Parts.Num() != 2 || !(Has(Lengths) || Has(Counts)))
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a road has width, sidewalk, lanes, forward, backward, median, length, layer, titled, parking, grade, u, doors, shop_doors, home_doors, drives and advertising"), *Joined));
						return INDEX_NONE;
					}
					Dim = Has(Lengths) ? EDim::Length : EDim::Scalar;
					const int32 Node = Emit(EDreamCityExprOp::RoadValue);
					IR->Expressions[Node].Name = FName(Parts[1]);
					return Node;
				}

				// The city's fields: in a profile where the scope lies along the road -- field.Name at the middle of its box,
				// field.Name.max and field.Name.min the most and least along its Y -- and in a grammar as its lot has them, all
				// three alike. Which fields there are is the city's to say, not the grammar's.
				if (Root.Equals(TEXT("field"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bLot || Allowed.bRoad || Allowed.bCorner || Allowed.bGore, Pos, TEXT("field.*"), Allowed))
					{
						return INDEX_NONE;
					}
					const bool bWhere = Parts.Num() == 3 && (Parts[2].Equals(TEXT("max"), ESearchCase::CaseSensitive) || Parts[2].Equals(TEXT("min"), ESearchCase::CaseSensitive));
					if (Parts.Num() != 2 && !bWhere)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a field is read as field.<Name>, or field.<Name>.max or .min along the scope"), *Joined));
						return INDEX_NONE;
					}
					Dim = EDim::Scalar;
					const int32 Node = Emit(EDreamCityExprOp::Field);
					IR->Expressions[Node].Name = FName(Parts[1]);
					IR->Expressions[Node].Index = !bWhere ? 0 : Parts[2].Equals(TEXT("max"), ESearchCase::CaseSensitive) ? 1 : 2;
					return Node;
				}

				// The season the city is dressed for: season.Autumn 1 in autumn and 0 in any other season, or none. The city's to
				// say, the same everywhere in it.
				if (Root.Equals(TEXT("season"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bLot || Allowed.bRoad || Allowed.bCorner || Allowed.bGore, Pos, TEXT("season.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() != 2 || !DreamCity::Seasons::IsSeason(Parts[1]))
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a season is season.Spring, season.Summer, season.Autumn or season.Winter"), *Joined));
						return INDEX_NONE;
					}
					Dim = EDim::Scalar;
					const int32 Node = Emit(EDreamCityExprOp::Season);
					IR->Expressions[Node].Name = DreamCity::Seasons::FieldOf(FName(Parts[1]));
					return Node;
				}

				// How far the scope lies from the city's ways out, crossings, stops, junctions and stations: near.<what> at the
				// middle of its box, in plan -- in a profile laid on the road, in a grammar where it stands.
				if (Root.Equals(TEXT("near"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bRoad || Allowed.bCorner || Allowed.bGore || Allowed.bLot, Pos, TEXT("near.*"), Allowed))
					{
						return INDEX_NONE;
					}
					// In the order EDreamCityNear has them.
					const TCHAR* const Things[] = { TEXT("door"), TEXT("drive"), TEXT("crossing"), TEXT("stop"), TEXT("junction"), TEXT("station") };
					int32 Thing = INDEX_NONE;
					for (int32 Index = 0; Parts.Num() == 2 && Index < UE_ARRAY_COUNT(Things); ++Index)
					{
						Thing = Parts[1].Equals(Things[Index], ESearchCase::CaseSensitive) ? Index : Thing;
					}
					if (Thing == INDEX_NONE)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: near.<what> is how far it is to the nearest %s"), *Joined, *JoinWords(Things)));
						return INDEX_NONE;
					}
					Dim = EDim::Length;
					const int32 Node = Emit(EDreamCityExprOp::Near);
					IR->Expressions[Node].Index = Thing;
					return Node;
				}

				// A corner's values, read as a road's are: from the section's values, by name.
				if (Root.Equals(TEXT("corner"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bCorner, Pos, TEXT("corner.*"), Allowed))
					{
						return INDEX_NONE;
					}
					using namespace DreamCity::CornerValues;
					const FName Lengths[] = { Length, Sidewalk, FirstLength, LastLength };
					const FName Angles[] = { Angle };
					const FName Counts[] = { Legs, Number, Signals, FirstRank, LastRank, FirstIn, LastIn, FirstTitled, LastTitled, FirstControl, LastControl, FirstDirections, LastDirections, Posts };
					const auto Has = [&Parts](const TConstArrayView<FName> Names)
					{
						return Names.ContainsByPredicate([&Parts](const FName& Each) { return Each.ToString().Equals(Parts[1], ESearchCase::CaseSensitive); });
					};
					if (Parts.Num() != 2 || !(Has(Lengths) || Has(Angles) || Has(Counts)))
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a corner has length, sidewalk, legs, number, signals, angle, first_rank, last_rank, first_in, last_in, first_titled, last_titled, first_control, last_control, first_directions, last_directions, first_length, last_length and posts"), *Joined));
						return INDEX_NONE;
					}
					Dim = Has(Lengths) ? EDim::Length : Has(Angles) ? EDim::Angle : EDim::Scalar;
					const int32 Node = Emit(EDreamCityExprOp::RoadValue);
					IR->Expressions[Node].Name = FName(Parts[1]);
					return Node;
				}

				// A yard's values, read as a corner's are: from the values its expansion is given.
				if (Root.Equals(TEXT("yard"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bYard, Pos, TEXT("yard.*"), Allowed))
					{
						return INDEX_NONE;
					}
					using namespace DreamCity::YardValues;
					const FName Lengths[] = { Depth, Length };
					const FName Areas[] = { Area };
					const FName Counts[] = { Doors, Street, Connected };
					const auto Has = [&Parts](const TConstArrayView<FName> Names)
					{
						return Names.ContainsByPredicate([&Parts](const FName& Each) { return Each.ToString().Equals(Parts[1], ESearchCase::CaseSensitive); });
					};
					if (Parts.Num() != 2 || !(Has(Lengths) || Has(Areas) || Has(Counts)))
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a yard has area, depth, length, doors, street and connected"), *Joined));
						return INDEX_NONE;
					}
					Dim = Has(Lengths) ? EDim::Length : Has(Areas) ? EDim::Area : EDim::Scalar;
					const int32 Node = Emit(EDreamCityExprOp::RoadValue);
					IR->Expressions[Node].Name = FName(Parts[1]);
					return Node;
				}

				// A room's values, read as a yard's are, in a grammar that furnishes one.
				if (Root.Equals(TEXT("room"), ESearchCase::CaseSensitive))
				{
					if (!Allowed.bRoom)
					{
						Error(Codes::RoomValueOutside, Pos, FString::Printf(TEXT("%s: room.* is a room grammar's, Room = true"), *Joined));
						return INDEX_NONE;
					}
					using namespace DreamCity::RoomValues;
					const FName Lengths[] = { Height, Width, Depth, DoorX, DoorWidth, Back };
					const FName Counts[] = { Doors };
					const auto Has = [&Parts](const TConstArrayView<FName> Names)
					{
						return Names.ContainsByPredicate([&Parts](const FName& Each) { return Each.ToString().Equals(Parts[1], ESearchCase::CaseSensitive); });
					};
					if (Parts.Num() != 2 || !(Has(Lengths) || Has(Counts)))
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a room has height, width, depth, door_x, door_width, doors and back"), *Joined));
						return INDEX_NONE;
					}
					Dim = Has(Lengths) ? EDim::Length : EDim::Scalar;
					const int32 Node = Emit(EDreamCityExprOp::RoadValue);
					IR->Expressions[Node].Name = FName(Parts[1]);
					return Node;
				}

				// A gore's values, read as a corner's are.
				if (Root.Equals(TEXT("gore"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bGore, Pos, TEXT("gore.*"), Allowed))
					{
						return INDEX_NONE;
					}
					using namespace DreamCity::GoreValues;
					const FName Lengths[] = { Length, Width };
					const FName Angles[] = { Angle };
					const FName Counts[] = { Faced, Layer };
					const auto Has = [&Parts](const TConstArrayView<FName> Names)
					{
						return Names.ContainsByPredicate([&Parts](const FName& Each) { return Each.ToString().Equals(Parts[1], ESearchCase::CaseSensitive); });
					};
					if (Parts.Num() != 2 || !(Has(Lengths) || Has(Angles) || Has(Counts)))
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a gore has length, width, angle, faced and layer"), *Joined));
						return INDEX_NONE;
					}
					Dim = Has(Lengths) ? EDim::Length : Has(Angles) ? EDim::Angle : EDim::Scalar;
					const int32 Node = Emit(EDreamCityExprOp::RoadValue);
					IR->Expressions[Node].Name = FName(Parts[1]);
					return Node;
				}

				if (Root.Equals(TEXT("scope"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bScope, Pos, TEXT("scope.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() == 3 && Parts[1].Equals(TEXT("size"), ESearchCase::CaseSensitive))
					{
						const int32 Axis = Parts[2].Equals(TEXT("x"), ESearchCase::CaseSensitive) ? 0 : Parts[2].Equals(TEXT("y"), ESearchCase::CaseSensitive) ? 1 : Parts[2].Equals(TEXT("z"), ESearchCase::CaseSensitive) ? 2 : INDEX_NONE;
						if (Axis != INDEX_NONE)
						{
							Dim = EDim::Length;
							const int32 Node = Emit(EDreamCityExprOp::ScopeSize);
							IR->Expressions[Node].Index = Axis;
							return Node;
						}
					}
					if (Parts.Num() == 2)
					{
						const FString& Name = Parts[1];
						EDreamCityExprOp Op = EDreamCityExprOp::Constant;
						if (Name.Equals(TEXT("index"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeIndex;
							Dim = EDim::Scalar;
						}
						else if (Name.Equals(TEXT("count"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeCount;
							Dim = EDim::Scalar;
						}
						else if (Name.Equals(TEXT("level"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeLevel;
							Dim = EDim::Scalar;
						}
						else if (Name.Equals(TEXT("first"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeFirst;
							Dim = EDim::Bool;
						}
						else if (Name.Equals(TEXT("last"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeLast;
							Dim = EDim::Bool;
						}
						else if (Name.Equals(TEXT("elevation"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeElevation;
							Dim = EDim::Length;
						}
						else if (Name.Equals(TEXT("inradius"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeInradius;
							Dim = EDim::Length;
						}
						else if (Name.Equals(TEXT("bend_in"), ESearchCase::CaseSensitive))
						{
							Op = EDreamCityExprOp::ScopeBendIn;
							Dim = EDim::Angle;
						}
						if (Op != EDreamCityExprOp::Constant)
						{
							return Emit(Op);
						}
					}
					Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a scope has size.x, size.y, size.z, index, count, level, first, last, elevation, inradius and bend_in"), *Joined));
					return INDEX_NONE;
				}

				if (Root.Equals(TEXT("edge"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bLot, Pos, TEXT("edge.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() != 2)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: an edge test is edge.<Category> or edge.<tag>, or edge.start_turn or edge.end_turn"), *Joined));
						return INDEX_NONE;
					}
					// How far the outline turns where the face begins or ends.
					if (Parts[1].Equals(TEXT("start_turn"), ESearchCase::CaseSensitive) || Parts[1].Equals(TEXT("end_turn"), ESearchCase::CaseSensitive))
					{
						Dim = EDim::Angle;
						const int32 Node = Emit(EDreamCityExprOp::EdgeTurn);
						IR->Expressions[Node].Index = Parts[1].StartsWith(TEXT("start")) ? 0 : 1;
						return Node;
					}
					Dim = EDim::Bool;
					const int32 Category = CategoryIndex(Parts[1]);
					if (Category != INDEX_NONE)
					{
						const int32 Node = Emit(EDreamCityExprOp::EdgeCategory);
						IR->Expressions[Node].Index = Category;
						return Node;
					}
					const int32 Node = Emit(EDreamCityExprOp::EdgeTag);
					IR->Expressions[Node].Name = FName(Parts[1]);
					return Node;
				}

				// How far the middle of the scope's box is from what lies by it: in a grammar the lot's edges of a category or
				// with a tag, along a road its kerbs or its street lines.
				if (Root.Equals(TEXT("dist"), ESearchCase::CaseSensitive))
				{
					const bool bAlong = Allowed.bRoad || Allowed.bCorner || Allowed.bGore;
					if (!Allow(Allowed.bScope && (Allowed.bLot || bAlong), Pos, TEXT("dist.*"), Allowed))
					{
						return INDEX_NONE;
					}
					const TCHAR* const Usage = bAlong ? TEXT("along a road a distance is dist.kerb or dist.line")
						: TEXT("a distance is to the lot's edges of a category or with a tag, as in dist.Front, dist.Party or dist.wall");
					const int32 Category = Parts.Num() == 2 ? CategoryIndex(Parts[1]) : INDEX_NONE;
					// The faces a lot's edges are of; the rest are no edge's.
					const bool bEdgeCategory = Category >= 0 && Category <= static_cast<int32>(EDreamCityFaceCategory::Party);
					const bool bWord = Parts.Num() == 2 && (bAlong ? Parts[1].Equals(DreamCity::ScopeDistances::Kerb.ToString(), ESearchCase::CaseSensitive)
						|| Parts[1].Equals(DreamCity::ScopeDistances::Line.ToString(), ESearchCase::CaseSensitive) : Category == INDEX_NONE || bEdgeCategory);
					if (!bWord)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: %s"), *Joined, Usage));
						return INDEX_NONE;
					}
					Dim = EDim::Length;
					const int32 Node = Emit(EDreamCityExprOp::ScopeDistance);
					IR->Expressions[Node].Index = bAlong ? INDEX_NONE : Category;
					IR->Expressions[Node].Name = bAlong || Category == INDEX_NONE ? FName(Parts[1]) : NAME_None;
					return Node;
				}

				if (Root.Equals(TEXT("Kit"), ESearchCase::CaseSensitive))
				{
					if (!Allow(Allowed.bKit, Pos, TEXT("Kit.*"), Allowed))
					{
						return INDEX_NONE;
					}
					if (Parts.Num() == 4 && Parts[2].Equals(TEXT("Size"), ESearchCase::CaseSensitive))
					{
						const int32 Axis = Parts[3].Equals(TEXT("x"), ESearchCase::CaseSensitive) ? 0 : Parts[3].Equals(TEXT("y"), ESearchCase::CaseSensitive) ? 1 : Parts[3].Equals(TEXT("z"), ESearchCase::CaseSensitive) ? 2 : INDEX_NONE;
						if (Axis != INDEX_NONE)
						{
							CheckKitSlot(Parts[1], Pos, false);
							Dim = EDim::Length;
							const int32 Node = Emit(EDreamCityExprOp::KitSize);
							IR->Expressions[Node].Name = FName(Parts[1]);
							IR->Expressions[Node].Index = Axis;
							return Node;
						}
					}
					if (Parts.Num() == 2)
					{
						Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s names a kit piece; its size is %s.Size.x, .y or .z"), *Joined, *Joined));
						return INDEX_NONE;
					}
					Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a kit size is Kit.<Slot>.Size.x, .y or .z"), *Joined));
					return INDEX_NONE;
				}

				Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: only %s have members"), *Joined, MemberRoots()));
				return INDEX_NONE;
			}

			void CheckKitSlot(const FString& Slot, const FSourcePos& Pos, const bool bAllowCategory)
			{
				if (!Kit)
				{
					return;
				}
				const FName Name(Slot);
				if (Kit->FindSlot(Name) == INDEX_NONE && (!bAllowCategory || Kit->FindCategory(Name) == INDEX_NONE))
				{
					Error(Codes::UnknownKitSlot, Pos, FString::Printf(TEXT("kit %s has no %s %s"), *Kit->Name, bAllowCategory ? TEXT("slot or category") : TEXT("slot"), *Slot));
				}
			}

			virtual int32 CompileOtherCall(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim) override
			{
				const FString& Name = Call.Name;
				if (Name == TEXT("noise") || Name == TEXT("dist") || Name == TEXT("inside") || Name == TEXT("east") || Name == TEXT("west"))
				{
					Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("%s() is a layout function and is not available in grammars"), *Name));
					return INDEX_NONE;
				}
				Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("unknown function %s()"), *Name));
				return INDEX_NONE;
			}

			// -------------------------------------------------------------- arguments

			/** X, Y and Z given one by one, or as one tuple in the first place. */
			bool ReadVector(const FAstCall& Call, TArray<const FAstArg*>& Bound, TArray<int32>& OutAsts)
			{
				OutAsts.Init(INDEX_NONE, 3);
				if (Bound[0] && !Bound[0]->bBraced && !Bound[1] && !Bound[2] && File.Exprs.IsValidIndex(Bound[0]->Expr) && ExprAt(Bound[0]->Expr).Kind == EAstExpr::Tuple)
				{
					const FAstExpr& Tuple = ExprAt(Bound[0]->Expr);
					if (Tuple.Children.Num() != 3)
					{
						Error(Codes::WrongArgument, Tuple.Pos, FString::Printf(TEXT("%s takes (x, y, z)"), *Call.Name));
						return false;
					}
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						OutAsts[Axis] = Tuple.Children[Axis];
					}
					return true;
				}
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					if (Bound[Axis])
					{
						if (Bound[Axis]->bBraced)
						{
							Error(Codes::WrongArgument, Bound[Axis]->Pos, FString::Printf(TEXT("%s takes values, not braces"), *Call.Name));
							return false;
						}
						OutAsts[Axis] = Bound[Axis]->Expr;
					}
				}
				return true;
			}

			// -------------------------------------------------------------- the header

			void Header()
			{
				if (GrammarAst.Header == INDEX_NONE)
				{
					return;
				}
				if (IR->bProfile)
				{
					ProfileHeader();
					return;
				}
				const FAstCall& Call = File.Calls[GrammarAst.Header];
				TArray<const FAstArg*> Bound;
				Bind(Call, { TEXT("Kit"), TEXT("Modulus"), TEXT("Palette"), TEXT("MinFrontage"), TEXT("Yard"), TEXT("Room") }, Bound);
				if (Bound[0])
				{
					ReadString(Bound[0], TEXT("Kit"), IR->Kit);
					KitPos = Bound[0]->Pos;
				}
				if (Bound[2])
				{
					ReadString(Bound[2], TEXT("Palette"), IR->Palette);
				}
				FAllowed Plain;
				Plain.Where = TEXT("in the grammar's header, which takes plain values");
				for (const int32 Slot : { 1, 3, 4, 5 })
				{
					if (!Bound[Slot])
					{
						continue;
					}
					const int32 Node = ReadValue(Bound[Slot], Plain, Slot >= 4 ? EDim::Bool : EDim::Length, Slot == 1 ? TEXT("Modulus") : Slot == 3 ? TEXT("MinFrontage") : Slot == 4 ? TEXT("Yard") : TEXT("Room"));
					double Value = 0;
					if (Node != INDEX_NONE && !FoldConstant(Node, Value))
					{
						Error(Codes::NotConstant, Bound[Slot]->Pos, TEXT("the grammar's header takes plain values"));
					}
					if (Slot == 4)
					{
						IR->bYard = Value != 0;
					}
					else if (Slot == 5)
					{
						IR->bRoom = Value != 0;
					}
					else
					{
						(Slot == 1 ? IR->Modulus : IR->MinFrontage) = Value;
					}
				}
				// A yard is not a lot a building stands on at its front.
				if (IR->bYard && Bound[3])
				{
					Error(Codes::WrongArgument, Bound[3]->Pos, TEXT("a yard grammar dresses the ground round buildings, and has no MinFrontage"));
				}
				// A room is no lot, nor a yard.
				if (IR->bRoom && (IR->bYard || Bound[3]))
				{
					Error(Codes::WrongArgument, Bound[5]->Pos, TEXT("a room grammar furnishes a shop's room: it is no yard grammar, and has no MinFrontage"));
				}
			}

			/** profile Name(Kit = "...", Align = Center | Left | Right, MinWidth = <length>, Reverse = <bool>, Corner = <bool>, Gore = <bool>). */
			void ProfileHeader()
			{
				const FAstCall& Call = File.Calls[GrammarAst.Header];
				TArray<const FAstArg*> Bound;
				Bind(Call, { TEXT("Kit"), TEXT("Align"), TEXT("MinWidth"), TEXT("Reverse"), TEXT("Corner"), TEXT("Gore") }, Bound);
				if (Bound[0])
				{
					ReadString(Bound[0], TEXT("Kit"), IR->Kit);
					KitPos = Bound[0]->Pos;
				}
				if (Bound[1])
				{
					const int32 Align = ReadWord(Bound[1], { TEXT("Center"), TEXT("Left"), TEXT("Right") }, TEXT("a profile's Align"));
					IR->Align = static_cast<EDreamCityProfileAlign>(FMath::Max(Align, 0));
				}
				FAllowed Plain;
				Plain.Where = TEXT("in the profile's header, which takes plain values");
				for (const int32 Slot : { 2, 3, 4, 5 })
				{
					if (!Bound[Slot])
					{
						continue;
					}
					const int32 Node = ReadValue(Bound[Slot], Plain, Slot == 2 ? EDim::Length : EDim::Bool, Slot == 2 ? TEXT("MinWidth") : Slot == 3 ? TEXT("Reverse")
						: Slot == 4 ? TEXT("Corner") : TEXT("Gore"));
					double Value = 0;
					if (Node != INDEX_NONE && !FoldConstant(Node, Value))
					{
						Error(Codes::NotConstant, Bound[Slot]->Pos, TEXT("the profile's header takes plain values"));
					}
					if (Slot == 2)
					{
						IR->MinWidth = Value;
					}
					else if (Slot == 3)
					{
						IR->bReverse = Value != 0;
					}
					else if (Slot == 4)
					{
						IR->bCorner = Value != 0;
					}
					else
					{
						IR->bGore = Value != 0;
					}
				}
				// A corner runs one way only, from the first road's cut round to the next road's; a gore out to its nose.
				if (IR->bCorner && IR->bReverse)
				{
					Error(Codes::WrongArgument, Bound[3]->Pos, TEXT("a corner profile runs round its junction from one road to the next, and cannot be reversed"));
				}
				if (IR->bGore && IR->bReverse)
				{
					Error(Codes::WrongArgument, Bound[3]->Pos, TEXT("a gore profile runs out along its gore to its nose, and cannot be reversed"));
				}
				if (IR->bCorner && IR->bGore)
				{
					Error(Codes::WrongArgument, Bound[5]->Pos, TEXT("a profile dresses a junction's corners or the gores where roads part, not both"));
				}
			}

			// -------------------------------------------------------------- rules

			FAllowed InRule() const
			{
				FAllowed Allowed;
				Allowed.bScope = true;
				Allowed.bLot = !IR->bProfile;
				Allowed.bRoad = IR->bProfile && !IR->bCorner && !IR->bGore;
				Allowed.bCorner = IR->bCorner;
				Allowed.bGore = IR->bGore;
				Allowed.bYard = IR->bYard;
				Allowed.bRoom = IR->bRoom;
				Allowed.bRandom = true;
				Allowed.bKit = true;
				Allowed.Consts = MAX_int32;
				Allowed.Where = IR->bCorner ? TEXT("in a corner profile, which dresses a junction's corner and reads corner.* instead")
					: IR->bGore ? TEXT("in a gore profile, which dresses a gore where roads part and reads gore.* instead")
					: IR->bProfile ? TEXT("in a profile, which dresses a road and reads road.* instead")
					: IR->bYard ? TEXT("in a yard grammar, which dresses the ground round buildings and reads yard.* and lot.*")
					: IR->bRoom ? TEXT("in a room grammar, which furnishes a shop's room and reads room.* and its shop's lot.*")
					: TEXT("in a grammar: road.* is a street profile's, corner.* a corner profile's, gore.* a gore profile's, yard.* a yard grammar's, room.* a room grammar's");
				return Allowed;
			}

			void CompileRule(const FAstRule& Ast)
			{
				CurrentRule = &Ast;
				ON_SCOPE_EXIT
				{
					CurrentRule = nullptr;
				};
				const int32 SymbolIndex = FindSymbol(Ast.Symbol);
				const int32 RuleIndex = IR->Rules.AddDefaulted();
				IR->Symbols[SymbolIndex].Rules.Add(RuleIndex);
				{
					FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
					Rule.Symbol = SymbolIndex;
					Rule.Line = Ast.Pos.Line;
					Rule.Column = Ast.Pos.Column;
					Rule.TailLine = Ast.TailPos.Line;
					Rule.TailColumn = Ast.TailPos.Column;
				}
				const FAllowed Allowed = InRule();

				for (const FAstAttr& Attr : Ast.Attrs)
				{
					FSymbolInfo& Info = SymbolInfo[SymbolIndex];
					if (Attr.Name.Equals(TEXT("Size"), ESearchCase::CaseSensitive))
					{
						if (Info.bSizeDeclared)
						{
							Error(Codes::ConflictingSize, Attr.Pos, FString::Printf(TEXT("%s's Size is already given at line %d; give it once"), *Ast.Symbol, Info.SizePos.Line));
							continue;
						}
						Info.bSizeDeclared = true;
						Info.SizePos = Attr.Pos;
						if (Attr.bAuto)
						{
							IR->Symbols[SymbolIndex].bSizeAuto = true;
						}
						else if (Attr.Value == INDEX_NONE)
						{
							Error(Codes::MissingArgument, Attr.Pos, TEXT("Size needs a value: a length, or auto"));
						}
						else
						{
							IR->Symbols[SymbolIndex].Size = CompileAs(Attr.Value, Allowed, EDim::Length, TEXT("Size"));
						}
					}
					else if (Attr.Name.Equals(TEXT("Scalable"), ESearchCase::CaseSensitive))
					{
						bool bScalable = true;
						if (Attr.Value != INDEX_NONE)
						{
							const int32 Node = CompileAs(Attr.Value, FAllowed(), EDim::Bool, TEXT("Scalable"));
							double Value = 0;
							if (Node != INDEX_NONE && !FoldConstant(Node, Value))
							{
								Error(Codes::NotConstant, Attr.Pos, TEXT("Scalable is true or false"));
							}
							bScalable = Value != 0;
						}
						IR->Symbols[SymbolIndex].bScalable |= bScalable;
						IR->Symbols[SymbolIndex].bScalableGiven = true;
					}
					else
					{
						Error(Codes::UnknownArgument, Attr.Pos, FString::Printf(TEXT("a rule's attributes are Size and Scalable, not %s"), *Attr.Name));
					}
				}

				if (Ast.Condition != INDEX_NONE)
				{
					const int32 Condition = CompileAs(Ast.Condition, Allowed, EDim::Bool, TEXT("a when condition"));
					IR->Rules[RuleIndex].Condition = Condition;
				}

				for (const int32 Call : Ast.Ops)
				{
					FDreamCityGrammarOp Op;
					if (CompileOp(File.Calls[Call], Op))
					{
						IR->Rules[RuleIndex].Ops.Add(MoveTemp(Op));
					}
				}

				switch (Ast.Tail)
				{
				case EAstTail::None:
					IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::None;
					break;
				case EAstTail::Nil:
					IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Nil;
					break;
				case EAstTail::Successors:
					CompileSuccessors(Ast, RuleIndex);
					break;
				case EAstTail::Weighted:
					CompileWeighted(Ast, RuleIndex);
					break;
				case EAstTail::Comp:
					CompileComp(Ast, RuleIndex);
					break;
				case EAstTail::Split:
					CompileSplit(Ast, RuleIndex);
					break;
				case EAstTail::Scatter:
					CompileScatter(Ast, RuleIndex);
					break;
				case EAstTail::Occupy:
					CompileOccupy(Ast, RuleIndex);
					break;
				case EAstTail::Lining:
					CompileLining(Ast, RuleIndex);
					break;
				case EAstTail::Terminal:
					CompileTerminal(Ast, RuleIndex);
					break;
				}
			}

			bool CompileOp(const FAstCall& Call, FDreamCityGrammarOp& Op)
			{
				Op.Line = Call.Pos.Line;
				Op.Column = Call.Pos.Column;
				const FAllowed Allowed = InRule();
				TArray<const FAstArg*> Bound;
				const FString& Name = Call.Name;

				if (Name == TEXT("setback"))
				{
					Op.Kind = EDreamCityOpKind::Setback;
					if (!Bind(Call, { TEXT("Street"), TEXT("Sides"), TEXT("Rear") }, Bound))
					{
						return false;
					}
					for (int32 Slot = 0; Slot < 3; ++Slot)
					{
						Op.Args.Add(ReadValue(Bound[Slot], Allowed, EDim::Length, Slot == 0 ? TEXT("Street") : Slot == 1 ? TEXT("Sides") : TEXT("Rear")));
					}
					return true;
				}
				// keep(Door, Aisle): a room's ground kept clear before its doors and from its main door to its middle.
				if (Name == TEXT("keep"))
				{
					Op.Kind = EDreamCityOpKind::Keep;
					if (!Bind(Call, { TEXT("Door"), TEXT("Aisle") }, Bound))
					{
						return false;
					}
					if (!IR->bRoom)
					{
						Error(Codes::RoomOnlyOutside, Call.Pos, TEXT("keep keeps a room's ground clear before its doors: it is for a grammar that furnishes a room, Room = true"));
						return false;
					}
					for (int32 Slot = 0; Slot < 2; ++Slot)
					{
						const FAstArg* Given = Bound[Slot];
						const TCHAR* const What = Slot == 0 ? TEXT("Door") : TEXT("Aisle");
						const int32 Node = Given ? ReadValue(Given, Allowed, EDim::Length, What) : INDEX_NONE;
						// A plain value out of what keep keeps: said, and what keep keeps unsaid kept instead.
						double Cm = 0.0;
						if (Node != INDEX_NONE && FoldConstant(Node, Cm) && (Cm < 0.0 || Cm > DreamCity::GrammarIR::KeepMost))
						{
							Error(Codes::KeepOutOfRange, Given->Pos, FString::Printf(TEXT("keep's %s is how much it keeps clear, a length from nothing up to 5m"), What));
							Op.Args.Add(INDEX_NONE);
							continue;
						}
						Op.Args.Add(Node);
					}
					return true;
				}
				if (Name == TEXT("extrude") || Name == TEXT("offset") || Name == TEXT("taper") || Name == TEXT("fillet"))
				{
					const bool bTaper = Name == TEXT("taper");
					Op.Kind = Name == TEXT("extrude") ? EDreamCityOpKind::Extrude : Name == TEXT("offset") ? EDreamCityOpKind::Offset
						: Name == TEXT("fillet") ? EDreamCityOpKind::Fillet : EDreamCityOpKind::Taper;
					const TCHAR* Param = Name == TEXT("extrude") ? TEXT("Height") : Name == TEXT("offset") ? TEXT("Distance") : Name == TEXT("fillet") ? TEXT("Radius") : TEXT("Top");
					if (!Bind(Call, { Param }, Bound))
					{
						return false;
					}
					if (!Bound[0])
					{
						Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("%s needs %s"), *Name, bTaper ? TEXT("a factor, as in taper(Top = 0.7)") : TEXT("a length")));
						return false;
					}
					Op.Args.Add(ReadValue(Bound[0], Allowed, bTaper ? EDim::Scalar : EDim::Length, Param));
					return Op.Args[0] != INDEX_NONE;
				}
				if (Name == TEXT("translate") || Name == TEXT("size"))
				{
					const bool bSize = Name == TEXT("size");
					Op.Kind = bSize ? EDreamCityOpKind::Size : EDreamCityOpKind::Translate;
					TArray<int32> Asts;
					if (!Bind(Call, { TEXT("X"), TEXT("Y"), TEXT("Z") }, Bound) || !ReadVector(Call, Bound, Asts))
					{
						return false;
					}
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						if (Asts[Axis] == INDEX_NONE)
						{
							Op.Args.Add(INDEX_NONE);
							continue;
						}
						EDim Dim = EDim::Error;
						const int32 Node = CompileExpr(Asts[Axis], Allowed, Dim);
						Op.Args.Add(Node);
						// size() takes a length or a factor per axis; translate() only lengths.
						if (bSize && Dim == EDim::Scalar)
						{
							Op.Flags |= 1 << Axis;
						}
						else if (Node != INDEX_NONE && Dim != EDim::Length && Dim != EDim::Any && Dim != EDim::Error)
						{
							DimensionError(ExprAt(Asts[Axis]).Pos, FString::Printf(TEXT("%s's components are %s, not %s"), *Name, bSize ? TEXT("lengths or factors") : TEXT("lengths"), DimName(Dim)));
						}
					}
					return true;
				}
				if (Name == TEXT("rotate"))
				{
					Op.Kind = EDreamCityOpKind::Rotate;
					if (!Bind(Call, { TEXT("Axis"), TEXT("Angle") }, Bound))
					{
						return false;
					}
					if (!Bound[0] || !Bound[1])
					{
						Error(Codes::MissingArgument, Call.Pos, TEXT("rotate needs an axis and an angle, as in rotate(Z, 15deg)"));
						return false;
					}
					const int32 Axis = ReadWord(Bound[0], { TEXT("X"), TEXT("Y"), TEXT("Z") }, TEXT("rotate's axis"));
					Op.Flags = FMath::Max(Axis, 0);
					Op.Args.Add(ReadValue(Bound[1], Allowed, EDim::Angle, TEXT("Angle")));
					return Axis != INDEX_NONE;
				}
				if (Name == TEXT("roof"))
				{
					if (IR->bProfile)
					{
						Error(Codes::NotInProfile, Call.Pos, TEXT("a profile builds no roofs: roof is for grammars"));
						return false;
					}
					return CompileRoof(Call, Op);
				}
				Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("unknown operator %s"), *Name));
				return false;
			}

			bool CompileRoof(const FAstCall& Call, FDreamCityGrammarOp& Op)
			{
				Op.Kind = EDreamCityOpKind::Roof;
				const FAllowed Allowed = InRule();
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Type"), TEXT("Pitch"), TEXT("Overhang"), TEXT("Gable") }, Bound))
				{
					return false;
				}
				enum { Flat, Gable, Hip };
				int32 Type = Hip;
				if (Bound[0])
				{
					Type = ReadWord(Bound[0], { TEXT("Flat"), TEXT("Gable"), TEXT("Hip") }, TEXT("a roof's Type"));
					if (Type == INDEX_NONE)
					{
						return false;
					}
				}
				int32 Mask = 0;
				if (Bound[3])
				{
					if (Bound[0])
					{
						Error(Codes::WrongArgument, Bound[3]->Pos, TEXT("give a roof a Type or a Gable set, not both"));
						return false;
					}
					if (!Bound[3]->bBraced)
					{
						Error(Codes::WrongArgument, Bound[3]->Pos, TEXT("Gable is a set of edge categories, as in Gable = { Side, Back }"));
						return false;
					}
					for (const FAstItem& Item : Bound[3]->Items)
					{
						const int32 Category = CategoryIndex(Item.Name);
						if (Category == INDEX_NONE || Category > static_cast<int32>(EDreamCityFaceCategory::Party) || Item.Value != INDEX_NONE)
						{
							Error(Codes::WrongArgument, Item.Pos, FString::Printf(TEXT("%s is not an edge category: Front, Side, Back or Party"), *Item.Name));
							return false;
						}
						Mask |= 1 << Category;
					}
				}
				if (Type == Gable)
				{
					Mask = 1 << static_cast<int32>(EDreamCityFaceCategory::Side);
				}
				if (Type == Flat)
				{
					if (Bound[1])
					{
						Error(Codes::WrongArgument, Bound[1]->Pos, TEXT("a flat roof has no Pitch"));
						return false;
					}
					Op.Args.Add(EmitConstant(0.0));
				}
				else if (!Bound[1])
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("roof needs a Pitch, as in roof(Pitch = 30deg), or Type = Flat"));
					return false;
				}
				else
				{
					Op.Args.Add(ReadValue(Bound[1], Allowed, EDim::Angle, TEXT("Pitch")));
				}
				Op.Args.Add(ReadValue(Bound[2], Allowed, EDim::Length, TEXT("Overhang")));
				Op.Flags = Mask;
				return true;
			}

			void CompileSuccessors(const FAstRule& Ast, const int32 RuleIndex)
			{
				IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Successors;
				for (const FAstItem& Item : Ast.Successors)
				{
					const int32 Symbol = ResolveSymbol(Item.Name);
					if (Symbol == INDEX_NONE)
					{
						Error(Codes::UnknownSymbol, Item.Pos, FString::Printf(TEXT("%s has no rule"), *Item.Name));
						continue;
					}
					// Two copies of one successor would share one scope path, and so one identity.
					bool bRepeated = false;
					for (const FDreamCityGrammarSuccessor& Existing : IR->Rules[RuleIndex].Successors)
					{
						bRepeated |= Existing.Symbol == Symbol;
					}
					if (bRepeated)
					{
						Error(Codes::DuplicateName, Item.Pos, FString::Printf(TEXT("%s follows this rule twice"), *Item.Name));
						continue;
					}
					FDreamCityGrammarSuccessor& Successor = IR->Rules[RuleIndex].Successors.AddDefaulted_GetRef();
					Successor.Symbol = Symbol;
				}
			}

			void CompileWeighted(const FAstRule& Ast, const int32 RuleIndex)
			{
				IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Weighted;
				const FAllowed Allowed = InRule();
				for (const FAstItem& Item : Ast.Successors)
				{
					int32 Symbol = INDEX_NONE;
					if (!Item.bNil)
					{
						Symbol = ResolveSymbol(Item.Name);
						if (Symbol == INDEX_NONE)
						{
							Error(Codes::UnknownSymbol, Item.Pos, FString::Printf(TEXT("%s has no rule"), *Item.Name));
						}
					}
					if (Item.Value == INDEX_NONE)
					{
						Error(Codes::MissingArgument, Item.Pos, FString::Printf(TEXT("%s needs a weight, as in { A: 3, B: 1 }"), *Item.Name));
						continue;
					}
					const int32 Weight = CompileAs(Item.Value, Allowed, EDim::Scalar, TEXT("a weight"));
					FDreamCityGrammarSuccessor& Successor = IR->Rules[RuleIndex].Successors.AddDefaulted_GetRef();
					Successor.Symbol = Symbol;
					Successor.Weight = Weight;
				}
			}

			void CompileComp(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
				Rule.Tail = EDreamCityRuleTail::Comp;
				Rule.Comp.Successors.Init(INDEX_NONE, NumCategories);

				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Selector"), TEXT("Bend"), TEXT("Wrap") }, Bound))
				{
					return;
				}
				Rule.Comp.Bend = ReadValue(Bound[1], InRule(), EDim::Angle, TEXT("Bend"));
				Rule.Comp.Wrap = ReadValue(Bound[2], InRule(), EDim::Length, TEXT("Wrap"));
				const FString Selector = Bound[0] && !Bound[0]->bBraced && File.Exprs.IsValidIndex(Bound[0]->Expr) && ExprAt(Bound[0]->Expr).Kind == EAstExpr::Name
					? ExprAt(Bound[0]->Expr).Text : FString();
				Rule.Comp.bEdges = Selector.Equals(TEXT("Edges"), ESearchCase::CaseSensitive);
				if (!Rule.Comp.bEdges && !Selector.Equals(TEXT("Faces"), ESearchCase::CaseSensitive))
				{
					Error(Codes::BadComp, Bound[0] ? Bound[0]->Pos : Call.Pos, TEXT("comp splits a mass into its Faces, or a footprint or a mass into its Edges: write comp(Faces) or comp(Edges)"));
					return;
				}
				// An edge is a line of its own: round a bend each edge is one, and nothing is carried past a corner.
				if (Rule.Comp.bEdges && (Bound[1] || Bound[2]))
				{
					Error(Codes::BadComp, (Bound[1] ? Bound[1] : Bound[2])->Pos, TEXT("comp(Edges) takes neither Bend nor Wrap: each edge is a line of its own"));
				}

				TArray<bool> Seen;
				Seen.Init(false, NumCategories);
				for (const FAstItem& Entry : Ast.CompEntries)
				{
					const int32 Category = CategoryIndex(Entry.Name);
					if (Category == INDEX_NONE)
					{
						Error(Codes::BadComp, Entry.Pos, FString::Printf(TEXT("%s is not a face category: Front, Side, Back, Party, Top or Bottom, or on a roof Ridge, Hip or Valley"), *Entry.Name));
						continue;
					}
					if (Rule.Comp.bEdges && Category > static_cast<int32>(EDreamCityFaceCategory::Party))
					{
						Error(Codes::BadComp, Entry.Pos, FString::Printf(TEXT("%s is not an edge's category: comp(Edges) gives Front, Side, Back and Party"), *Entry.Name));
						continue;
					}
					if (Seen[Category])
					{
						Error(Codes::BadComp, Entry.Pos, FString::Printf(TEXT("%s is given twice"), *Entry.Name));
						continue;
					}
					Seen[Category] = true;
					if (Category == static_cast<int32>(EDreamCityFaceCategory::Party))
					{
						Rule.Comp.bPartyMentioned = true;
					}
					if (Entry.bNil)
					{
						continue;
					}
					const FAstExpr& Symbol = ExprAt(Entry.Value);
					const int32 SymbolIndex = ResolveSymbol(Symbol.Text);
					if (SymbolIndex == INDEX_NONE)
					{
						Error(Codes::UnknownSymbol, Symbol.Pos, FString::Printf(TEXT("%s has no rule"), *Symbol.Text));
						continue;
					}
					Rule.Comp.Successors[Category] = SymbolIndex;
				}
			}

			FSourcePos PatternPos(const FAstRule& Ast, const int32 Offset) const
			{
				if (Ast.PatternOffsets.IsValidIndex(Offset))
				{
					return Lines.At(Ast.PatternOffsets[Offset]);
				}
				return Lines.At(FMath::Max(Ast.PatternEndOffset - 1, 0));
			}

			/** scatter(Spacing, Density, Margin) Symbol: lengths for Spacing and Margin, an amount for Density, and the symbol. */
			void CompileScatter(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				const FAllowed Allowed = InRule();
				FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
				Rule.Tail = EDreamCityRuleTail::Scatter;
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Spacing"), TEXT("Density"), TEXT("Margin") }, Bound))
				{
					return;
				}
				if (!Bound[0])
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("scatter needs a Spacing, how near two of what it strews may lie, as in scatter(Spacing = 25cm)"));
					return;
				}
				Rule.Scatter.Spacing = ReadValue(Bound[0], Allowed, EDim::Length, TEXT("Spacing"));
				Rule.Scatter.Density = ReadValue(Bound[1], Allowed, EDim::Scalar, TEXT("Density"));
				Rule.Scatter.Margin = ReadValue(Bound[2], Allowed, EDim::Length, TEXT("Margin"));
				if (Ast.Successors.Num() != 1)
				{
					return;
				}
				const FAstItem& Strewn = Ast.Successors[0];
				const int32 Symbol = ResolveSymbol(Strewn.Name);
				if (Symbol == INDEX_NONE)
				{
					Error(Codes::UnknownSymbol, Strewn.Pos, FString::Printf(TEXT("%s has no rule"), *Strewn.Name));
					return;
				}
				Rule.Successors.AddDefaulted_GetRef().Symbol = Symbol;
			}

			/** occupy(Of, Reach) Symbol: Of the scope's own ground, or a street's by its doors, its shops' or its homes'. */
			void CompileOccupy(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				const FAllowed Allowed = InRule();
				FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
				Rule.Tail = EDreamCityRuleTail::Occupy;
				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Of"), TEXT("Reach") }, Bound))
				{
					return;
				}
				if (Bound[0])
				{
					// In the order EDreamCityOccupyOf has them.
					const int32 Of = ReadWord(Bound[0], { TEXT("Scope"), TEXT("Door"), TEXT("Shop"), TEXT("Home") }, TEXT("what occupy holds ground of"));
					Rule.Occupy.Of = Of == INDEX_NONE ? EDreamCityOccupyOf::Scope : static_cast<EDreamCityOccupyOf>(Of);
					if (Rule.Occupy.Of != EDreamCityOccupyOf::Scope && !Allowed.bRoad)
					{
						Error(Codes::OccupyNotHere, Bound[0]->Pos, TEXT("occupy holds ground by the doors along a street in a street profile; here it holds the scope's own: occupy()"));
					}
				}
				if (Bound[1])
				{
					Rule.Occupy.Reach = ReadValue(Bound[1], Allowed, EDim::Length, TEXT("Reach"));
				}
				if (Ast.Successors.Num() != 1)
				{
					return;
				}
				const FAstItem& Grown = Ast.Successors[0];
				const int32 Symbol = ResolveSymbol(Grown.Name);
				if (Symbol == INDEX_NONE)
				{
					Error(Codes::UnknownSymbol, Grown.Pos, FString::Printf(TEXT("%s has no rule"), *Grown.Name));
					return;
				}
				Rule.Successors.AddDefaulted_GetRef().Symbol = Symbol;
			}

			/** lining(Window = A, Door = B, Staff = C) Symbol: in a room grammar, Symbol on each piece of a wall of the room its holes
			 *  leave, and the symbol named for each kind of hole in each hole of it: Successors[0] the lining's, then the holes',
			 *  INDEX_NONE where none is named. */
			void CompileLining(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
				Rule.Tail = EDreamCityRuleTail::Lining;
				TArray<const FAstArg*> Bound;
				const TCHAR* const Kinds[] = { TEXT("Window"), TEXT("Door"), TEXT("Staff") };
				Bind(Call, Kinds, Bound);
				if (!IR->bRoom)
				{
					Error(Codes::RoomOnlyOutside, Call.Pos, TEXT("lining lines a room's walls round their holes: it is for a grammar that furnishes a room, Room = true"));
				}
				if (Ast.Successors.Num() != 1)
				{
					return;
				}
				const FAstItem& Lined = Ast.Successors[0];
				const int32 Symbol = ResolveSymbol(Lined.Name);
				if (Symbol == INDEX_NONE)
				{
					Error(Codes::UnknownSymbol, Lined.Pos, FString::Printf(TEXT("%s has no rule"), *Lined.Name));
					return;
				}
				Rule.Successors.AddDefaulted_GetRef().Symbol = Symbol;
				for (int32 Kind = 0; Kind < UE_ARRAY_COUNT(Kinds); ++Kind)
				{
					int32& InHole = Rule.Successors.AddDefaulted_GetRef().Symbol;
					InHole = INDEX_NONE;
					const FAstArg* Given = Bound.IsValidIndex(Kind) ? Bound[Kind] : nullptr;
					if (!Given)
					{
						continue;
					}
					const FAstExpr* Expr = !Given->bBraced && File.Exprs.IsValidIndex(Given->Expr) ? &ExprAt(Given->Expr) : nullptr;
					if (!Expr || Expr->Kind != EAstExpr::Name)
					{
						Error(Codes::WrongArgument, Given->Pos, FString::Printf(TEXT("lining's %s names the symbol each hole of that kind grows: a symbol's name"), Kinds[Kind]));
						continue;
					}
					InHole = ResolveSymbol(Expr->Text);
					if (InHole == INDEX_NONE)
					{
						Error(Codes::UnknownSymbol, Given->Pos, FString::Printf(TEXT("%s has no rule"), *Expr->Text));
					}
				}
			}

			void CompileSplit(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				const FAllowed Allowed = InRule();
				IR->Rules[RuleIndex].Tail = EDreamCityRuleTail::Split;
				FDreamCityGrammarSplit& Split = IR->Rules[RuleIndex].Split;

				TArray<const FAstArg*> Bound;
				if (!Bind(Call, { TEXT("Axis"), TEXT("Override"), TEXT("Fit") }, Bound))
				{
					return;
				}
				if (!Bound[0])
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("split needs an axis: split(X), split(Y) or split(Z)"));
					return;
				}
				const int32 Axis = ReadWord(Bound[0], { TEXT("X"), TEXT("Y"), TEXT("Z") }, TEXT("split's axis"));
				Split.Axis = static_cast<EDreamCityAxis>(FMath::Max(Axis, 0));
				if (Bound[2])
				{
					const int32 Fit = ReadWord(Bound[2], { TEXT("Center"), TEXT("Start"), TEXT("End"), TEXT("Pitch") }, TEXT("split's Fit"));
					Split.Fit = static_cast<EDreamCityFitMode>(FMath::Max(Fit, 0));
					Split.bFitGiven = true;
				}

				FString Problem;
				int32 ProblemOffset = 0;
				if (!DreamCity::Fit::Parse(Ast.Pattern, Split.Pattern, Problem, ProblemOffset))
				{
					Error(Codes::BadFitString, PatternPos(Ast, ProblemOffset), FString::Printf(TEXT("fit string: %s"), *Problem));
					return;
				}

				// Pattern symbols are FNames, which ignore case; look them up by their text as written.
				FPendingSplit& Pending = PendingSplits.AddDefaulted_GetRef();
				Pending.Rule = RuleIndex;
				TArray<FString> Written;
				for (int32 Index = 0; Index < Split.Pattern.Symbols.Num(); ++Index)
				{
					const int32 Offset = Split.Pattern.SymbolOffsets[Index];
					int32 End = Offset;
					while (End < Ast.Pattern.Len() && (FChar::IsAlnum(Ast.Pattern[End]) || Ast.Pattern[End] == TEXT('_')
						|| (Ast.Pattern[End] == TEXT('.') && End + 1 < Ast.Pattern.Len() && (FChar::IsAlpha(Ast.Pattern[End + 1]) || Ast.Pattern[End + 1] == TEXT('_')))))
					{
						++End;
					}
					Written.Add(Ast.Pattern.Mid(Offset, End - Offset));
					const FSourcePos Pos = PatternPos(Ast, Offset);
					Pending.SymbolPos.Add(Pos);
					const int32 Symbol = ResolveSymbol(Written.Last());
					if (Symbol == INDEX_NONE)
					{
						Error(Codes::UnknownSymbol, Pos, FString::Printf(TEXT("%s has no rule"), *Written.Last()));
					}
					Split.Symbols.Add(Symbol);
				}

				Split.Overrides.Init(INDEX_NONE, Written.Num());
				if (Bound[1])
				{
					if (!Bound[1]->bBraced)
					{
						Error(Codes::WrongArgument, Bound[1]->Pos, TEXT("Override is a braced list of sizes, as in Override = { Post: 45cm }"));
						return;
					}
					for (const FAstItem& Item : Bound[1]->Items)
					{
						const int32 Index = Written.IndexOfByPredicate([&Item](const FString& Name) { return Name.Equals(Item.Name, ESearchCase::CaseSensitive); });
						if (Item.Value == INDEX_NONE)
						{
							Error(Codes::MissingArgument, Item.Pos, FString::Printf(TEXT("Override needs a size for %s, as in %s: 45cm"), *Item.Name, *Item.Name));
							continue;
						}
						const int32 Size = CompileAs(Item.Value, Allowed, EDim::Length, TEXT("an Override size"));
						if (Index == INDEX_NONE)
						{
							Warning(Codes::OverrideNotInPattern, Item.Pos, FString::Printf(TEXT("%s is not in this split's fit string, so its Override does nothing"), *Item.Name));
							continue;
						}
						Split.Overrides[Index] = Size;
					}
				}
			}

			void CompileTerminal(const FAstRule& Ast, const int32 RuleIndex)
			{
				const FAstCall& Call = File.Calls[Ast.TailCall];
				const FAllowed Allowed = InRule();
				FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
				Rule.Tail = EDreamCityRuleTail::Terminal;
				FDreamCityGrammarTerminal& Terminal = Rule.Terminal;
				TArray<const FAstArg*> Bound;

				if (Call.Name == TEXT("geoscript"))
				{
					Error(Codes::Reserved, Call.Pos, TEXT("geoscript is reserved for a later version"));
					Rule.Tail = EDreamCityRuleTail::Nil;
					return;
				}
				if (Call.Name == TEXT("poly") && IR->bProfile)
				{
					Error(Codes::NotInProfile, Call.Pos, TEXT("a profile places kit pieces, the road's surfaces are its class's: poly is for grammars"));
					Rule.Tail = EDreamCityRuleTail::Nil;
					return;
				}
				if (Call.Name == TEXT("poly"))
				{
					Terminal.Kind = EDreamCityTerminalKind::Poly;
					if (Bind(Call, { TEXT("Material") }, Bound) && Bound[0])
					{
						FString Material;
						if (ReadString(Bound[0], TEXT("Material"), Material))
						{
							Terminal.Material = FName(Material);
						}
					}
					return;
				}
				// A way people walk along the scope, kept clear at least Min wide once the dressing is settled.
				if (Call.Name == TEXT("walk"))
				{
					Terminal.Kind = EDreamCityTerminalKind::Walk;
					if (Bind(Call, { TEXT("Min") }, Bound) && Bound[0])
					{
						Terminal.Min = ReadValue(Bound[0], Allowed, EDim::Length, TEXT("Min"));
					}
					return;
				}
				// A room the scope's polygon is the floor of -- a shop's -- as high as it says, its walls as thick (City.md, Rooms):
				// a word and two plain lengths, nothing drawn.
				if (Call.Name == TEXT("interior"))
				{
					if (IR->bProfile)
					{
						Error(Codes::NotInProfile, Call.Pos, TEXT("a profile dresses pieces of road, which hold no rooms: interior is for grammars"));
						Rule.Tail = EDreamCityRuleTail::Nil;
						return;
					}
					Terminal.Kind = EDreamCityTerminalKind::Interior;
					static const TCHAR* const InteriorArgs[] = { TEXT("Kind"), TEXT("Height"), TEXT("Wall") };
					if (!Bind(Call, InteriorArgs, Bound))
					{
						return;
					}
					const auto Arg = [&Bound](const TCHAR* Name) { return Bound[SlotOf(InteriorArgs, Name)]; };
					const auto Plain = [this](const FAstArg* Given, double& OutCm)
					{
						const FAstExpr* Expr = !Given->bBraced && File.Exprs.IsValidIndex(Given->Expr) ? &ExprAt(Given->Expr) : nullptr;
						if (!Expr || Expr->Kind != EAstExpr::Number || (Expr->Unit != EUnit::Meter && Expr->Unit != EUnit::Centimeter && Expr->Unit != EUnit::Millimeter))
						{
							return false;
						}
						OutCm = Expr->Number * (Expr->Unit == EUnit::Meter ? 100.0 : Expr->Unit == EUnit::Millimeter ? 0.1 : 1.0);
						return true;
					};
					const TCHAR* const KindUsage = TEXT("interior says what the room is a room of in a word, as in interior(\"shop\")");
					const FAstArg* KindArg = Arg(TEXT("Kind"));
					const FAstExpr* KindExpr = KindArg && !KindArg->bBraced && File.Exprs.IsValidIndex(KindArg->Expr) ? &ExprAt(KindArg->Expr) : nullptr;
					bool bWord = KindExpr && KindExpr->Kind == EAstExpr::String && !KindExpr->Text.IsEmpty();
					if (bWord)
					{
						for (const TCHAR Char : KindExpr->Text)
						{
							bWord &= FChar::IsAlnum(Char) || Char == TEXT('_');
						}
					}
					if (!KindArg)
					{
						Error(Codes::MissingArgument, Call.Pos, KindUsage);
					}
					else if (!bWord)
					{
						Error(Codes::InteriorOutOfRange, KindArg->Pos, KindUsage);
					}
					else
					{
						Terminal.RoomKind = FName(KindExpr->Text);
					}
					// Lengths, as expressions; one written plain is checked here, any other as the room is kept.
					double Length = 0.0;
					if (const FAstArg* Height = Arg(TEXT("Height")))
					{
						if (Plain(Height, Length) && (Length < DreamCity::GrammarIR::LowestRoom || Length > DreamCity::GrammarIR::HighestRoom))
						{
							Error(Codes::InteriorOutOfRange, Height->Pos, TEXT("a room's Height is how high it is, a length from 2m to 10m, as in Height = 4.5m"));
						}
						else
						{
							Terminal.RoomHeight = ReadValue(Height, Allowed, EDim::Length, TEXT("Height"));
						}
					}
					if (const FAstArg* Wall = Arg(TEXT("Wall")))
					{
						if (Plain(Wall, Length) && (Length < 0.0 || Length > DreamCity::GrammarIR::ThickestWall))
						{
							Error(Codes::InteriorOutOfRange, Wall->Pos, TEXT("a room's Wall is how far in from its polygon its walls stand, a length up to 1m, as in Wall = 25cm"));
						}
						else
						{
							Terminal.RoomWall = ReadValue(Wall, Allowed, EDim::Length, TEXT("Wall"));
						}
					}
					return;
				}

				// Three expressions along the scope's axes, of Dim: Offset, Facing.
				const auto ReadAxes = [this, &Allowed](const FAstArg& Arg, const EDim Dim, const TCHAR* Name, const TCHAR* Usage, TArray<int32>& Out)
				{
					const FAstExpr* Tuple = !Arg.bBraced && File.Exprs.IsValidIndex(Arg.Expr) ? &ExprAt(Arg.Expr) : nullptr;
					if (!Tuple || Tuple->Kind != EAstExpr::Tuple || Tuple->Children.Num() != 3)
					{
						Error(Codes::WrongArgument, Arg.Pos, Usage);
						return;
					}
					for (const int32 Child : Tuple->Children)
					{
						Out.Add(CompileAs(Child, Allowed, Dim, Name));
					}
				};

				// Words, one or a tuple of them, each letters, digits and underscores: what a point is, or a mesh besides its slot.
				const auto ReadTags = [this](const FAstArg& Arg, const TCHAR* Usage, TArray<FName>& Out)
				{
					const FAstExpr* Tags = !Arg.bBraced && File.Exprs.IsValidIndex(Arg.Expr) ? &ExprAt(Arg.Expr) : nullptr;
					TArray<int32> Words;
					if (Tags && Tags->Kind == EAstExpr::String)
					{
						Words.Add(Arg.Expr);
					}
					else if (Tags && Tags->Kind == EAstExpr::Tuple)
					{
						Words = Tags->Children;
					}
					for (const int32 Word : Words)
					{
						const FAstExpr& Each = ExprAt(Word);
						bool bWord = Each.Kind == EAstExpr::String && !Each.Text.IsEmpty();
						for (const TCHAR Char : Each.Text)
						{
							bWord &= FChar::IsAlnum(Char) || Char == TEXT('_');
						}
						if (!bWord)
						{
							Error(Codes::WrongArgument, Each.Pos, Usage);
							return false;
						}
						Out.AddUnique(FName(Each.Text));
					}
					if (Out.IsEmpty())
					{
						Error(Codes::WrongArgument, Arg.Pos, Usage);
						return false;
					}
					return true;
				};

				// What a mesh or a point says for settling the city's dressing, from its arguments Footprint, Stage, Slide, Limit,
				// Rank and Takes, each found by its name among the call's Params.
				const auto ReadSettle = [this, &Allowed, &Bound, &Terminal, &ReadTags](const TConstArrayView<const TCHAR*> Params)
				{
					const auto Arg = [&Bound, Params](const TCHAR* Name) { return Bound[SlotOf(Params, Name)]; };
					if (const FAstArg* Footprint = Arg(TEXT("Footprint")))
					{
						const TCHAR* const Usage = TEXT("Footprint is the ground it takes along the scope's X and Y, as in Footprint = (1.5m, 1.5m), one length for a square, or 0 for none");
						const FAstExpr* Value = !Footprint->bBraced && File.Exprs.IsValidIndex(Footprint->Expr) ? &ExprAt(Footprint->Expr) : nullptr;
						if (Value && Value->Kind == EAstExpr::Tuple)
						{
							if (Value->Children.Num() != 2)
							{
								Error(Codes::WrongArgument, Footprint->Pos, Usage);
							}
							else
							{
								for (const int32 Child : Value->Children)
								{
									Terminal.Footprint.Add(CompileAs(Child, Allowed, EDim::Length, TEXT("a Footprint")));
								}
							}
						}
						else if (Value)
						{
							const int32 Side = ReadValue(Footprint, Allowed, EDim::Length, TEXT("Footprint"));
							Terminal.Footprint = { Side, Side };
						}
						else
						{
							Error(Codes::WrongArgument, Footprint->Pos, Usage);
						}
					}
					if (const FAstArg* StageArg = Arg(TEXT("Stage")))
					{
						// In the order EDreamCitySettleStage has them.
						const int32 Stage = ReadWord(StageArg, { TEXT("Anchor"), TEXT("Fixture"), TEXT("Filler"), TEXT("Clutter"), TEXT("Decal") }, TEXT("a Stage"));
						Terminal.Stage = Stage == INDEX_NONE ? EDreamCitySettleStage::Unset : static_cast<EDreamCitySettleStage>(Stage);
					}
					if (const FAstArg* Slide = Arg(TEXT("Slide")))
					{
						Terminal.Slide = ReadValue(Slide, Allowed, EDim::Length, TEXT("Slide"));
					}
					if (const FAstArg* Limit = Arg(TEXT("Limit")))
					{
						// One name, or several in parentheses.
						const FAstExpr* Value = !Limit->bBraced && File.Exprs.IsValidIndex(Limit->Expr) ? &ExprAt(Limit->Expr) : nullptr;
						TArray<const FAstExpr*> Names;
						if (Value && Value->Kind == EAstExpr::Tuple)
						{
							for (const int32 Child : Value->Children)
							{
								Names.Add(&ExprAt(Child));
							}
						}
						else if (Value)
						{
							Names.Add(Value);
						}
						const bool bNames = !Names.IsEmpty() && !Names.ContainsByPredicate([](const FAstExpr* Each) { return Each->Kind != EAstExpr::Name; });
						if (bNames)
						{
							for (const FAstExpr* Each : Names)
							{
								Terminal.Limits.AddUnique(FName(Each->Text));
							}
						}
						else
						{
							Error(Codes::WrongArgument, Limit->Pos, TEXT("Limit names a limit of the city's settle table, or several, as in Limit = Kiosk or Limit = (Story, Moving)"));
						}
					}
					if (const FAstArg* Takes = Arg(TEXT("Takes")))
					{
						ReadTags(*Takes, TEXT("Takes names the classes whose one piece, standing on its ground where it was laid, it takes the place of where it finds no room within its Slide, as in Takes = \"lamp\" or Takes = (\"lamp\", \"tree\")"),
							Terminal.Takes);
					}
					// A number of any measure: a plain one, a length, an area, an angle.
					if (const FAstArg* Rank = Arg(TEXT("Rank")))
					{
						EDim Dim = EDim::Error;
						Terminal.Rank = Rank->bBraced ? INDEX_NONE : CompileExpr(Rank->Expr, Allowed, Dim);
						if (Rank->bBraced || (Terminal.Rank != INDEX_NONE && Dim != EDim::Error && !IsNumeric(Dim)))
						{
							Error(Codes::WrongArgument, Rank->Pos, TEXT("Rank is a number of any measure, the higher placed the earlier, as in Rank = vista"));
							Terminal.Rank = INDEX_NONE;
						}
					}
				};

				if (Call.Name == TEXT("point"))
				{
					Terminal.Kind = EDreamCityTerminalKind::Point;
					// Its parameters, in the order they may be written unnamed; each read by its name (Arg), never by where it stands
					// in the list, which moves when one is added.
					static const TCHAR* const PointArgs[] = { TEXT("Tags"), TEXT("Place"), TEXT("Offset"), TEXT("Facing"), TEXT("Size"), TEXT("Word"), TEXT("Material"),
						TEXT("Footprint"), TEXT("Stage"), TEXT("Slide"), TEXT("Limit"), TEXT("Rank"), TEXT("Ad"), TEXT("Lit"), TEXT("Takes"),
						TEXT("Shine"), TEXT("Cone"), TEXT("Reach"), TEXT("Bright"), TEXT("Source"), TEXT("Shape"),
						TEXT("Enter"), TEXT("Every"), TEXT("Width"), TEXT("Length"), TEXT("Touch"), TEXT("Users"), TEXT("Event"), TEXT("Anim"), TEXT("Raised"), TEXT("Bevel") };
					if (!Bind(Call, PointArgs, Bound))
					{
						return;
					}
					const auto Arg = [&Bound](const TCHAR* Name) { return Bound[SlotOf(PointArgs, Name)]; };
					const TCHAR* const TagsUsage = TEXT("point says what it is in words, as in point(\"door\") or point((\"seat\", \"shade\"))");
					if (!Arg(TEXT("Tags")) || Arg(TEXT("Tags"))->bBraced || !File.Exprs.IsValidIndex(Arg(TEXT("Tags"))->Expr))
					{
						Error(Codes::MissingArgument, Call.Pos, TagsUsage);
						return;
					}
					if (!ReadTags(*Arg(TEXT("Tags")), TagsUsage, Terminal.Tags))
					{
						return;
					}
					ReadSettle(PointArgs);
					if (Arg(TEXT("Place")))
					{
						Terminal.Place = ReadValue(Arg(TEXT("Place")), Allowed, EDim::Scalar, TEXT("Place"));
					}
					if (Arg(TEXT("Offset")))
					{
						ReadAxes(*Arg(TEXT("Offset")), EDim::Length, TEXT("an Offset"), TEXT("Offset is three lengths along the scope's axes, as in Offset = (0, 0, 10cm)"), Terminal.Offset);
					}
					if (Arg(TEXT("Facing")))
					{
						ReadAxes(*Arg(TEXT("Facing")), EDim::Scalar, TEXT("a Facing"), TEXT("Facing is the way the point faces along the scope's axes, as in Facing = (1, 0, 0)"), Terminal.Facing);
					}
					// How someone uses it (Kits.md, Interaction): a point that is a seat, a lean, a lie, a use or a stand alone.
					const bool bUsed = Terminal.Tags.ContainsByPredicate([](const FName& Tag) { return DreamCity::Interaction::IsKnownKind(Tag); });
					for (const TCHAR* const Name : { TEXT("Enter"), TEXT("Every"), TEXT("Width"), TEXT("Length"), TEXT("Touch"), TEXT("Users"), TEXT("Event"), TEXT("Anim") })
					{
						if (Arg(Name) && !bUsed)
						{
							Error(Codes::WrongArgument, Arg(Name)->Pos, FString::Printf(TEXT("%s says how someone uses a point; only a point(\"seat\"), (\"lean\"), (\"lie\"), (\"use\") or (\"stand\") is used"), Name));
							return;
						}
					}
					if (const FAstArg* Enter = Arg(TEXT("Enter")))
					{
						// One direction, three numbers; or several, a tuple of them.
						const TCHAR* const EnterUsage = TEXT("Enter is the sides the point is come to from along the scope's axes, a direction or several, as in Enter = (0, -1, 0) or Enter = ((0, -1, 0), (1, 0, 0))");
						const FAstExpr* Value = !Enter->bBraced && File.Exprs.IsValidIndex(Enter->Expr) ? &ExprAt(Enter->Expr) : nullptr;
						const bool bSeveral = Value && Value->Kind == EAstExpr::Tuple && !Value->Children.IsEmpty() && ExprAt(Value->Children[0]).Kind == EAstExpr::Tuple;
						TArray<int32> Directions = !Value ? TArray<int32>() : bSeveral ? Value->Children : TArray<int32>{ Enter->Expr };
						for (const int32 Direction : Directions)
						{
							const FAstExpr& Each = ExprAt(Direction);
							if (Each.Kind != EAstExpr::Tuple || Each.Children.Num() != 3)
							{
								Error(Codes::WrongArgument, Enter->Pos, EnterUsage);
								Terminal.Enter.Reset();
								break;
							}
							for (const int32 Child : Each.Children)
							{
								Terminal.Enter.Add(CompileAs(Child, Allowed, EDim::Scalar, TEXT("an Enter")));
							}
						}
						if (Directions.IsEmpty())
						{
							Error(Codes::WrongArgument, Enter->Pos, EnterUsage);
						}
					}
					if (Arg(TEXT("Every")))
					{
						Terminal.Every = ReadValue(Arg(TEXT("Every")), Allowed, EDim::Length, TEXT("Every"));
					}
					if (Arg(TEXT("Width")))
					{
						Terminal.Width = ReadValue(Arg(TEXT("Width")), Allowed, EDim::Length, TEXT("Width"));
					}
					if (Arg(TEXT("Length")))
					{
						Terminal.Length = ReadValue(Arg(TEXT("Length")), Allowed, EDim::Length, TEXT("Length"));
					}
					if (Arg(TEXT("Touch")))
					{
						ReadAxes(*Arg(TEXT("Touch")), EDim::Length, TEXT("a Touch"), TEXT("Touch is where a hand touches what is used, three lengths from the point along the scope's axes, as in Touch = (0, 30cm, 1m)"), Terminal.Touch);
					}
					if (Arg(TEXT("Users")))
					{
						// In the order EDreamCityPointUsers has them.
						const int32 Users = ReadWord(Arg(TEXT("Users")), { TEXT("All"), TEXT("Players"), TEXT("People") }, TEXT("who may use a point"));
						Terminal.Users = Users == INDEX_NONE ? EDreamCityPointUsers::All : static_cast<EDreamCityPointUsers>(Users);
					}
					if (Arg(TEXT("Event")))
					{
						FString Event;
						if (ReadString(Arg(TEXT("Event")), TEXT("Event"), Event))
						{
							Terminal.Event = Event;
						}
					}
					if (const FAstArg* Anim = Arg(TEXT("Anim")))
					{
						const FAstExpr* Value = !Anim->bBraced && File.Exprs.IsValidIndex(Anim->Expr) ? &ExprAt(Anim->Expr) : nullptr;
						if (!Value || Value->Kind != EAstExpr::Name || Value->Text.IsEmpty())
						{
							Error(Codes::WrongArgument, Anim->Pos, TEXT("Anim is a word a game chooses an animation by, as in Anim = Press"));
						}
						else
						{
							Terminal.Anim = FName(Value->Text);
						}
					}
					// What a sign is written with: how wide and high its words run, which of the city's words, in what.
					const TCHAR* const SizeUsage = TEXT("Size is how wide and how high the words written there run, their middle at the point, as in Size = (60cm, 2.4m)");
					if (Arg(TEXT("Size")))
					{
						const FAstExpr* Pair = !Arg(TEXT("Size"))->bBraced && File.Exprs.IsValidIndex(Arg(TEXT("Size"))->Expr) ? &ExprAt(Arg(TEXT("Size"))->Expr) : nullptr;
						if (!Pair || Pair->Kind != EAstExpr::Tuple || Pair->Children.Num() != 2)
						{
							Error(Codes::WrongArgument, Arg(TEXT("Size"))->Pos, SizeUsage);
						}
						else
						{
							for (const int32 Child : Pair->Children)
							{
								Terminal.Size.Add(CompileAs(Child, Allowed, EDim::Length, TEXT("a Size")));
							}
						}
					}
					else if (Terminal.Tags.Contains(DreamCity::Grammar::SignTag) || Terminal.Tags.Contains(DreamCity::Grammar::DirectionsTag))
					{
						Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("a sign says how big its face is: %s"), SizeUsage));
					}
					else if (Terminal.Tags.Contains(DreamCity::Grammar::NumberTag))
					{
						Error(Codes::MissingArgument, Call.Pos, FString::Printf(TEXT("a number plate says how big it is: %s"), SizeUsage));
					}
					else if (Terminal.Tags.Contains(DreamCity::Grammar::AdTag))
					{
						Error(Codes::MissingArgument, Call.Pos, TEXT("an ad says how big its face is: Size is how wide and how high its picture is, its middle at the point, as in Size = (1.2m, 1.8m)"));
					}
					// What an ad's face shows: any picture of the city's, its lot's brand's, or one brand's; and how it is lit.
					const bool bAd = Terminal.Tags.Contains(DreamCity::Grammar::AdTag);
					if (const FAstArg* Ad = Arg(TEXT("Ad")))
					{
						const FAstExpr* Value = !Ad->bBraced && File.Exprs.IsValidIndex(Ad->Expr) ? &ExprAt(Ad->Expr) : nullptr;
						if (!bAd)
						{
							Error(Codes::WrongArgument, Ad->Pos, TEXT("Ad says what an ad's face shows; only a point(\"ad\") shows one"));
						}
						else if (!Value || Value->Kind != EAstExpr::Name || Value->Text.IsEmpty())
						{
							Error(Codes::WrongArgument, Ad->Pos, TEXT("Ad is Any, a picture of any of the city's brands; Shop, its lot's brand's; or a brand's name, as in Ad = Brindlo"));
						}
						else if (Value->Text.Equals(TEXT("Any"), ESearchCase::CaseSensitive))
						{
							Terminal.Ad = EDreamCityAdChoice::Any;
						}
						else if (Value->Text.Equals(TEXT("Shop"), ESearchCase::CaseSensitive))
						{
							Terminal.Ad = EDreamCityAdChoice::Shop;
						}
						else
						{
							Terminal.Ad = EDreamCityAdChoice::Brand;
							Terminal.AdBrand = FName(Value->Text);
						}
					}
					if (Arg(TEXT("Lit")))
					{
						if (!bAd)
						{
							Error(Codes::WrongArgument, Arg(TEXT("Lit"))->Pos, TEXT("Lit says how an ad's face is lit; only a point(\"ad\") is one"));
						}
						else
						{
							// In the order EDreamCityAdLit has them.
							const int32 Lit = ReadWord(Arg(TEXT("Lit")), { TEXT("None"), TEXT("Back"), TEXT("Front") }, TEXT("how an ad's face is lit"));
							Terminal.Lit = Lit == INDEX_NONE ? EDreamCityAdLit::None : static_cast<EDreamCityAdLit>(Lit);
						}
					}
					// The only shape of picture it shows, where it says one: width to height, as an ad's Shape.
					if (const FAstArg* Shape = Arg(TEXT("Shape")))
					{
						const FAstExpr* Pair = !Shape->bBraced && File.Exprs.IsValidIndex(Shape->Expr) ? &ExprAt(Shape->Expr) : nullptr;
						bool bShape = Pair && Pair->Kind == EAstExpr::Tuple && Pair->Children.Num() == 2;
						for (int32 Index = 0; bShape && Index < 2; ++Index)
						{
							const FAstExpr& Item = ExprAt(Pair->Children[Index]);
							bShape = Item.Kind == EAstExpr::Number && Item.Unit == EUnit::None && Item.Number > 0.0;
						}
						if (!bAd)
						{
							Error(Codes::WrongArgument, Shape->Pos, TEXT("Shape says the only shape of picture an ad's face shows; only a point(\"ad\") shows one"));
						}
						else if (!bShape)
						{
							Error(Codes::WrongArgument, Shape->Pos, TEXT("Shape is the width to the height of the only pictures an ad's face shows, as in Shape = (3, 1)"));
						}
						else
						{
							Terminal.AdShape = FVector2f(static_cast<float>(ExprAt(Pair->Children[0]).Number), static_cast<float>(ExprAt(Pair->Children[1]).Number));
						}
					}
					if (Arg(TEXT("Word")))
					{
						Terminal.Word = ReadValue(Arg(TEXT("Word")), Allowed, EDim::Scalar, TEXT("Word"));
					}
					if (Arg(TEXT("Material")))
					{
						FString Material;
						if (ReadString(Arg(TEXT("Material")), TEXT("Material"), Material))
						{
							Terminal.Material = FName(Material);
						}
					}
					// A sign's raised letters (Grammar.md, Signs): how far out of its face they stand, a plain length; their bevel, a
					// plain length, or one and its steps.
					const FAstArg* RaisedArg = Arg(TEXT("Raised"));
					const FAstArg* BevelArg = Arg(TEXT("Bevel"));
					if (RaisedArg || BevelArg)
					{
						const auto PlainLength = [](const FAstExpr& Expr, double& OutCm)
						{
							if (Expr.Kind != EAstExpr::Number || (Expr.Unit != EUnit::Meter && Expr.Unit != EUnit::Centimeter && Expr.Unit != EUnit::Millimeter))
							{
								return false;
							}
							OutCm = Expr.Number * (Expr.Unit == EUnit::Meter ? 100.0 : Expr.Unit == EUnit::Millimeter ? 0.1 : 1.0);
							return true;
						};
						const FAstExpr* RaisedExpr = RaisedArg && !RaisedArg->bBraced && File.Exprs.IsValidIndex(RaisedArg->Expr) ? &ExprAt(RaisedArg->Expr) : nullptr;
						const FAstExpr* BevelExpr = BevelArg && !BevelArg->bBraced && File.Exprs.IsValidIndex(BevelArg->Expr) ? &ExprAt(BevelArg->Expr) : nullptr;
						double Raised = 0.0;
						if (!Terminal.Tags.Contains(DreamCity::Grammar::SignTag))
						{
							Error(Codes::RaisedNotOnSign, (RaisedArg ? RaisedArg : BevelArg)->Pos, TEXT("Raised stands a sign's letters out of its face; only a point(\"sign\") writes any"));
						}
						else if (!RaisedArg)
						{
							Error(Codes::RaisedNotOnSign, BevelArg->Pos, TEXT("Bevel rounds raised letters' front edge over: say how far they stand out too, as in Raised = 4cm"));
						}
						else if (!RaisedExpr || !PlainLength(*RaisedExpr, Raised) || Raised < 0.5 || Raised > 30.0)
						{
							Error(Codes::RaisedOutOfRange, RaisedArg->Pos, TEXT("Raised is how far a sign's letters stand out of its face, a length from 0.5cm to 30cm, as in Raised = 4cm"));
						}
						else
						{
							Terminal.Raised = static_cast<float>(Raised);
							if (BevelArg)
							{
								// A length, or a length and how many steps round it takes.
								const bool bPair = BevelExpr && BevelExpr->Kind == EAstExpr::Tuple && BevelExpr->Children.Num() == 2;
								const FAstExpr* Width = bPair ? &ExprAt(BevelExpr->Children[0]) : BevelExpr;
								const FAstExpr* Steps = bPair ? &ExprAt(BevelExpr->Children[1]) : nullptr;
								double Bevel = 0.0;
								const bool bWidth = Width && PlainLength(*Width, Bevel) && Bevel > 0.0;
								const bool bSteps = !Steps || (Steps->Kind == EAstExpr::Number && Steps->Unit == EUnit::None && Steps->Number >= 1.0 && Steps->Number <= 4.0
									&& FMath::IsNearlyEqual(Steps->Number, FMath::RoundToDouble(Steps->Number)));
								if (!bWidth || !bSteps)
								{
									Error(Codes::RaisedOutOfRange, BevelArg->Pos, TEXT("Bevel is how far in raised letters' front edge is rounded over, a length, and, if it says, in how many steps from 1 to 4, as in Bevel = (1cm, 2)"));
								}
								else if (Bevel > Raised)
								{
									Error(Codes::BevelTooDeep, BevelArg->Pos, FString::Printf(TEXT("a Bevel of %gcm is wider than the letters stand out, %gcm: it rounds over no more than they stand"), Bevel, Raised));
								}
								else
								{
									Terminal.Bevel = static_cast<float>(Bevel);
									Terminal.BevelSteps = Steps ? FMath::RoundToInt32(Steps->Number) : 2;
								}
							}
						}
					}
					// How a light shines: down in its cone or all round, how far, how bright, from how big a source; what it does not
					// say, the night's. A value that is plain is checked here; one drawn or read, as it grows.
					const bool bLight = Terminal.Tags.Contains(DreamCity::Grammar::LightTag);
					for (const TCHAR* const Name : { TEXT("Shine"), TEXT("Cone"), TEXT("Reach"), TEXT("Bright"), TEXT("Source") })
					{
						const FAstArg* Said = Arg(Name);
						if (!Said)
						{
							continue;
						}
						if (!bLight)
						{
							Error(Codes::WrongArgument, Said->Pos, TEXT("Shine, Cone, Reach, Bright and Source say how a light shines; only a point(\"light\") is one"));
							return;
						}
						Terminal.bShines = true;
					}
					// Plain or not: the value, where it folds to one.
					const auto Plain = [this](const int32 Node, double& Value) { return Node != INDEX_NONE && FoldConstant(Node, Value); };
					if (const FAstArg* ShineArg = Arg(TEXT("Shine")))
					{
						// In the order EDreamCityShine has them.
						const int32 Shine = ReadWord(ShineArg, { TEXT("Down"), TEXT("Round") }, TEXT("how a light shines"));
						Terminal.Shine = Shine == INDEX_NONE ? EDreamCityShine::Down : static_cast<EDreamCityShine>(Shine);
					}
					const TCHAR* const ConeUsage = TEXT("Cone is the half angles of a light's cone down, inner and outer, the outer 80deg at most and the inner within it, as in Cone = (60deg, 80deg)");
					if (const FAstArg* Cone = Arg(TEXT("Cone")))
					{
						const FAstExpr* Pair = !Cone->bBraced && File.Exprs.IsValidIndex(Cone->Expr) ? &ExprAt(Cone->Expr) : nullptr;
						if (Terminal.Shine == EDreamCityShine::Round)
						{
							Error(Codes::WrongArgument, Cone->Pos, TEXT("Cone is a light's cone down: one that shines Round shines all round, in no cone"));
						}
						else if (!Pair || Pair->Kind != EAstExpr::Tuple || Pair->Children.Num() != 2)
						{
							Error(Codes::WrongArgument, Cone->Pos, ConeUsage);
						}
						else
						{
							for (const int32 Child : Pair->Children)
							{
								Terminal.Cone.Add(CompileAs(Child, Allowed, EDim::Angle, TEXT("a Cone")));
							}
							double Inner = 0.0;
							double Outer = 0.0;
							if (Plain(Terminal.Cone[0], Inner) && Plain(Terminal.Cone[1], Outer) && !(Inner >= 0.0 && Inner <= Outer && Outer > 0.0 && Outer <= 80.0))
							{
								Error(Codes::WrongArgument, Cone->Pos, ConeUsage);
							}
						}
					}
					// How far, how bright and how big a source: a reach over nothing, neither of the others under it.
					const struct
					{
						EDim Dim;
						const TCHAR* Name;
						bool bAboveZero;
						const TCHAR* Usage;
						int32 FDreamCityGrammarTerminal::*Field;
					} Amounts[] = {
						{ EDim::Length, TEXT("Reach"), true, TEXT("Reach is how far a light reaches, a length over nothing, as in Reach = 14m"), &FDreamCityGrammarTerminal::Reach },
						{ EDim::Scalar, TEXT("Bright"), false, TEXT("Bright is how bright a light is of the night's street light, 0 or more, as in Bright = 0.4"), &FDreamCityGrammarTerminal::Bright },
						{ EDim::Length, TEXT("Source"), false, TEXT("Source is how far round a light's source is, a length of 0 or more, as in Source = 25cm"), &FDreamCityGrammarTerminal::Source },
					};
					for (const auto& Amount : Amounts)
					{
						const FAstArg* Said = Arg(Amount.Name);
						if (!Said)
						{
							continue;
						}
						const int32 Node = ReadValue(Said, Allowed, Amount.Dim, Amount.Name);
						Terminal.*Amount.Field = Node;
						double Value = 0.0;
						if (Plain(Node, Value) && (Amount.bAboveZero ? !(Value > 0.0) : !(Value >= 0.0)))
						{
							Error(Codes::WrongArgument, Said->Pos, Amount.Usage);
						}
					}
					return;
				}

				Terminal.Kind = EDreamCityTerminalKind::Mesh;
				static const TCHAR* const MeshArgs[] = { TEXT("Ref"), TEXT("Fit"), TEXT("Mirror"), TEXT("Material"), TEXT("Tint"), TEXT("Place"), TEXT("Offset"),
					TEXT("Tags"), TEXT("Footprint"), TEXT("Stage"), TEXT("Slide"), TEXT("Limit"), TEXT("Scale"), TEXT("Grime"), TEXT("Rank"), TEXT("Shown"), TEXT("Takes"), TEXT("Rounds") };
				if (!Bind(Call, MeshArgs, Bound))
				{
					return;
				}
				if (!Bound[0] || Bound[0]->bBraced)
				{
					Error(Codes::MissingArgument, Call.Pos, TEXT("mesh needs a kit piece, as in mesh(Kit.Wall), or an asset path"));
					return;
				}
				const FAstExpr& Ref = ExprAt(Bound[0]->Expr);
				if (Ref.Kind == EAstExpr::String)
				{
					Terminal.Asset = Ref.Text;
				}
				else if (Ref.Kind == EAstExpr::Member && ExprAt(Ref.Children[0]).Kind == EAstExpr::Name
					&& ExprAt(Ref.Children[0]).Text.Equals(TEXT("Kit"), ESearchCase::CaseSensitive))
				{
					Terminal.Slot = FName(Ref.Text);
					CheckKitSlot(Ref.Text, Ref.Pos, true);
				}
				else
				{
					Error(Codes::WrongArgument, Bound[0]->Pos, TEXT("mesh takes a kit piece, as in mesh(Kit.Wall), or an asset path"));
					return;
				}
				if (Bound[1])
				{
					// In the order EDreamCityMeshFit has them.
					const int32 Fit = ReadWord(Bound[1], { TEXT("Stretch"), TEXT("None"), TEXT("Center"), TEXT("Tile"), TEXT("Deform") }, TEXT("mesh's Fit"));
					Terminal.Fit = static_cast<EDreamCityMeshFit>(FMath::Max(Fit, 0));
				}
				if (Bound[2])
				{
					Terminal.Mirror = ReadValue(Bound[2], Allowed, EDim::Bool, TEXT("Mirror"));
				}
				if (Bound[3])
				{
					FString Material;
					if (ReadString(Bound[3], TEXT("Material"), Material))
					{
						Terminal.Material = FName(Material);
					}
				}
				if (Bound[4])
				{
					ReadTint(*Bound[4], Terminal);
				}
				if (Bound[5])
				{
					if (Terminal.Fit == EDreamCityMeshFit::Tile)
					{
						Error(Codes::WrongArgument, Bound[5]->Pos, TEXT("a tiled piece fills its scope; Place puts one piece across it, so give one or the other"));
					}
					Terminal.Place = ReadValue(Bound[5], Allowed, EDim::Scalar, TEXT("Place"));
				}
				if (Bound[6])
				{
					ReadAxes(*Bound[6], EDim::Length, TEXT("an Offset"), TEXT("Offset is three lengths along the scope's axes, as in Offset = (0, 0, 10cm)"), Terminal.Offset);
				}
				if (Bound[7])
				{
					ReadTags(*Bound[7], TEXT("a mesh's Tags are words, as in Tags = \"tree\" or Tags = (\"bin\", \"recycling\")"), Terminal.Tags);
				}
				ReadSettle(MeshArgs);
				Terminal.Scale = ReadValue(Bound[12], Allowed, EDim::Scalar, TEXT("Scale"));
				Terminal.Grime = ReadValue(Bound[13], Allowed, EDim::Scalar, TEXT("Grime"));
				if (Bound[15])
				{
					// In the order EDreamCityShown has them.
					const int32 Shown = ReadWord(Bound[15], { TEXT("Always"), TEXT("Day"), TEXT("Night"), TEXT("Closed"), TEXT("Open") }, TEXT("when it is shown"));
					Terminal.Shown = Shown == INDEX_NONE ? EDreamCityShown::Always : static_cast<EDreamCityShown>(Shown);
				}
				if (const FAstArg* Rounds = Bound[SlotOf(MeshArgs, TEXT("Rounds"))])
				{
					Terminal.Rounds = ReadRounds(*Rounds);
				}
			}

			/** Rounds = R2 or Rounds = (R1, R2): the rounds a piece is shown in (DreamCity::Rounds), a bit each. */
			uint8 ReadRounds(const FAstArg& Arg)
			{
				static const TCHAR* const Usage = TEXT("Rounds names the rounds a piece is shown in, of R1, R2, R3 and RF, as in Rounds = R2 or Rounds = (R1, R2)");
				const FAstExpr* Value = !Arg.bBraced && File.Exprs.IsValidIndex(Arg.Expr) ? &ExprAt(Arg.Expr) : nullptr;
				TArray<const FAstExpr*> Names;
				if (Value && Value->Kind == EAstExpr::Tuple)
				{
					for (const int32 Child : Value->Children)
					{
						Names.Add(&ExprAt(Child));
					}
				}
				else if (Value)
				{
					Names.Add(Value);
				}
				uint8 Mask = 0;
				for (const FAstExpr* Each : Names)
				{
					static const TCHAR* const Words[] = { TEXT("R1"), TEXT("R2"), TEXT("R3"), TEXT("RF") };
					int32 Round = INDEX_NONE;
					for (int32 Index = 0; Each->Kind == EAstExpr::Name && Index < UE_ARRAY_COUNT(Words); ++Index)
					{
						Round = Each->Text.Equals(Words[Index], ESearchCase::CaseSensitive) ? Index : Round;
					}
					if (Round == INDEX_NONE)
					{
						Error(Codes::WrongArgument, Each->Pos, Usage);
						return DreamCity::Rounds::Every;
					}
					Mask |= DreamCity::Rounds::Bit(static_cast<EDreamCityRound>(Round));
				}
				if (Names.IsEmpty())
				{
					Error(Codes::WrongArgument, Arg.Pos, Usage);
				}
				return DreamCity::Rounds::Normal(Mask);
			}

			/** Tint = Rust, palette(Rust, Slate) or { Rust: 3, Slate }: the kit's colours each piece draws one of. */
			void ReadTint(const FAstArg& Arg, FDreamCityGrammarTerminal& Terminal)
			{
				struct FEntry
				{
					FString Name;
					FSourcePos Pos;
					int32 Weight = INDEX_NONE;
				};
				TArray<FEntry> Entries;
				bool bWritten = false;
				if (Arg.bBraced)
				{
					bWritten = true;
					for (const FAstItem& Item : Arg.Items)
					{
						Entries.Add({ Item.Name, Item.Pos, Item.Value });
					}
				}
				else if (File.Exprs.IsValidIndex(Arg.Expr))
				{
					const FAstExpr& Value = ExprAt(Arg.Expr);
					if (Value.Kind == EAstExpr::Name)
					{
						bWritten = true;
						Entries.Add({ Value.Text, Value.Pos });
					}
					else if (Value.Kind == EAstExpr::Call && File.Calls[Value.Call].Name == TEXT("palette"))
					{
						bWritten = true;
						for (const FAstArg& Each : File.Calls[Value.Call].Args)
						{
							const FAstExpr* Word = !Each.bBraced && Each.Name.IsEmpty() && File.Exprs.IsValidIndex(Each.Expr) ? &ExprAt(Each.Expr) : nullptr;
							if (!Word || Word->Kind != EAstExpr::Name)
							{
								Error(Codes::WrongArgument, Each.Pos, TEXT("palette() takes the kit's colours by name, as in palette(Rust, Slate)"));
								continue;
							}
							Entries.Add({ Word->Text, Word->Pos });
						}
					}
				}
				if (!bWritten || Entries.IsEmpty())
				{
					Error(Codes::WrongArgument, Arg.Pos, TEXT("Tint is one of the kit's colours, palette(Rust, Slate), or a weighted set, as in { Rust: 3, Slate }"));
					return;
				}
				FAllowed Plain;
				Plain.Where = TEXT("in a weight, which is a plain number");
				for (const FEntry& Entry : Entries)
				{
					if (Kit && Kit->FindColor(FName(Entry.Name)) == INDEX_NONE)
					{
						Error(Codes::UnknownKitSlot, Entry.Pos, FString::Printf(TEXT("kit %s has no colour %s"), *Kit->Name, *Entry.Name));
						continue;
					}
					double Weight = 1.0;
					if (Entry.Weight != INDEX_NONE)
					{
						const int32 Node = CompileAs(Entry.Weight, Plain, EDim::Scalar, TEXT("a weight"));
						if (Node == INDEX_NONE)
						{
							continue;
						}
						if (!FoldConstant(Node, Weight))
						{
							Error(Codes::NotConstant, ExprAt(Entry.Weight).Pos, TEXT("a weight is a plain number"));
							continue;
						}
						if (Weight <= 0)
						{
							Error(Codes::WrongArgument, ExprAt(Entry.Weight).Pos, TEXT("a weight is more than 0"));
							continue;
						}
					}
					Terminal.Tints.Add(FName(Entry.Name));
					Terminal.TintWeights.Add(Weight);
				}
			}

			// -------------------------------------------------------------- whole-grammar checks

			/**
			 * lot.* in a street profile is the lot the door whose ground it is read on leads out of (Grammar.md, Occupying): it
			 * may be read only by a rule whose symbol nothing reaches but through a door's ground -- what occupy(Of = Door, Shop
			 * or Home) holds it for and what that leads to -- since anywhere else along a road there is no lot to read.
			 */
			void CheckDoorLots()
			{
				if (DoorLotReads.IsEmpty())
				{
					return;
				}
				const auto Walk = [this](TBitArray<>& Reached, TArray<int32> Stack, TArray<int32>* Doors)
				{
					while (!Stack.IsEmpty())
					{
						const int32 Symbol = Stack.Pop(EAllowShrinking::No);
						if (!IR->Symbols.IsValidIndex(Symbol) || Reached[Symbol])
						{
							continue;
						}
						Reached[Symbol] = true;
						for (const int32 RuleIndex : IR->Symbols[Symbol].Rules)
						{
							const FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
							TArray<int32>& Next = Doors && Rule.Tail == EDreamCityRuleTail::Occupy && Rule.Occupy.Of != EDreamCityOccupyOf::Scope ? *Doors : Stack;
							for (const FDreamCityGrammarSuccessor& Successor : Rule.Successors)
							{
								Next.Add(Successor.Symbol);
							}
							Next.Append(Rule.Comp.Successors);
							Next.Append(Rule.Split.Symbols);
						}
					}
				};
				// What the road reaches other than through a door's ground, and what a door's ground reaches.
				TBitArray<> Open(false, IR->Symbols.Num());
				TBitArray<> Held(false, IR->Symbols.Num());
				TArray<int32> Doors;
				const int32 Start = FindSymbol(TEXT("Section"));
				if (Start != INDEX_NONE)
				{
					Walk(Open, { Start }, &Doors);
				}
				Walk(Held, MoveTemp(Doors), nullptr);
				for (const FDoorLotRead& Read : DoorLotReads)
				{
					if (!IR->Symbols.IsValidIndex(Read.Symbol) || (Held[Read.Symbol] && !Open[Read.Symbol]))
					{
						continue;
					}
					const FString Name = IR->Symbols[Read.Symbol].Name.ToString();
					Error(Codes::NotConstant, Read.Pos, Open[Read.Symbol]
						? FString::Printf(TEXT("lot.* in a street profile is the lot of the door whose ground it is read on (occupy(Of = Door, Shop or Home)): %s is reached elsewhere along the road too, where there is no lot"), *Name)
						: FString::Printf(TEXT("lot.* in a street profile is the lot of the door whose ground it is read on (occupy(Of = Door, Shop or Home)): %s is reached through no door's ground"), *Name));
				}
			}

			void CheckReachability()
			{
				for (const FDreamCityGrammarSymbol& Symbol : IR->Symbols)
				{
					bool bAlwaysApplies = false;
					for (const int32 RuleIndex : Symbol.Rules)
					{
						const FDreamCityGrammarRule& Rule = IR->Rules[RuleIndex];
						if (bAlwaysApplies)
						{
							Warning(Codes::UnreachableRule, FSourcePos{ Rule.Line, Rule.Column },
								FString::Printf(TEXT("this rule for %s can never apply: an earlier rule for it has no when"), *Symbol.Name.ToString()));
						}
						bAlwaysApplies |= Rule.Condition == INDEX_NONE;
					}
				}
			}

			void ResolveAutoSizes()
			{
				for (int32 Index = 0; Index < IR->Symbols.Num(); ++Index)
				{
					FDreamCityGrammarSymbol& Symbol = IR->Symbols[Index];
					if (!Symbol.bSizeAuto)
					{
						continue;
					}
					const FSourcePos Pos = SymbolInfo[Index].SizePos;
					bool bTerminal = true;
					for (const int32 RuleIndex : Symbol.Rules)
					{
						const EDreamCityRuleTail Tail = IR->Rules[RuleIndex].Tail;
						bTerminal &= Tail == EDreamCityRuleTail::Terminal || Tail == EDreamCityRuleTail::Nil;
						const FDreamCityGrammarTerminal& Terminal = IR->Rules[RuleIndex].Terminal;
						if (Symbol.AutoSlot.IsNone() && Tail == EDreamCityRuleTail::Terminal && Terminal.Kind == EDreamCityTerminalKind::Mesh)
						{
							Symbol.AutoSlot = Terminal.Slot;
						}
					}
					if (!bTerminal)
					{
						Error(Codes::AutoOnNonTerminal, Pos, FString::Printf(TEXT("Size = auto measures a kit piece, but %s is not a terminal; give it a size such as Size = 3m or Size = Kit.<Slot>.Size.x"), *Symbol.Name.ToString()));
					}
					else if (Symbol.AutoSlot.IsNone())
					{
						Error(Codes::AutoOnNonTerminal, Pos, FString::Printf(TEXT("Size = auto needs a mesh(Kit.<Slot>) rule for %s to measure"), *Symbol.Name.ToString()));
					}
				}
			}

			void CheckSplitSizes()
			{
				for (const FPendingSplit& Pending : PendingSplits)
				{
					const FDreamCityGrammarSplit& Split = IR->Rules[Pending.Rule].Split;
					for (int32 Index = 0; Index < Split.Symbols.Num(); ++Index)
					{
						const int32 Symbol = Split.Symbols[Index];
						if (Symbol == INDEX_NONE || Split.Overrides[Index] != INDEX_NONE)
						{
							continue;
						}
						const FDreamCityGrammarSymbol& Info = IR->Symbols[Symbol];
						if (Info.Size == INDEX_NONE && !Info.bSizeAuto)
						{
							Error(Codes::MissingSize, Pending.SymbolPos[Index], FString::Printf(TEXT("%s is placed by a split but has no Size; give it Size = <length>, Size = auto or an Override"), *Info.Name.ToString()));
						}
					}
				}
			}
		};

		/**
		 * A settle block (Grammar.md, Settling), read as a .dct or a .dck is: its statements by the shared statement parser,
		 * its values fixed ones -- numbers, lengths, words, strings -- checked here and kept in the table.
		 */
		/** A table of a file's own, its values fixed -- a settle table, a brands table, an adverts table -- as its checker reads it. */
		class FTableChecker : public FExprCompiler
		{
		public:
			/** Table is what it is, as what is said of it calls it: "a settle table". */
			FTableChecker(const FStatementFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics, const TCHAR* InTable)
				: FExprCompiler(InFile, TextCodeTable(), InDiagnostics)
				, File(InFile)
				, Table(InTable)
				, Roots(FString::Printf(TEXT("nothing in %s"), InTable))
				, Fixed(FString::Printf(TEXT("in %s, whose values are fixed"), InTable))
			{
				ExprOut = &Scratch;
			}

		protected:
			virtual int32 CompileName(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim) override
			{
				Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("%s: %s's values are fixed: numbers, lengths, words and strings"), *Expr.Text, *Table));
				Dim = EDim::Error;
				return INDEX_NONE;
			}

			virtual int32 CompileMember(const TConstArrayView<FString> Parts, const FSourcePos& Pos, const FAllowed& Allowed, EDim& Dim) override
			{
				Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: %s reads nothing"), *FString::Join(Parts, TEXT(".")), *Table));
				Dim = EDim::Error;
				return INDEX_NONE;
			}

			virtual const TCHAR* MemberRoots() const override
			{
				return *Roots;
			}

			virtual int32 CompileOtherCall(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim) override
			{
				Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("%s(): %s's values are fixed"), *Call.Name, *Table));
				Dim = EDim::Error;
				return INDEX_NONE;
			}

			const FStatementFile& File;
			const FString Table;

			/** A property's fixed value, of the dimension wanted, at least Least. */
			bool Number(const FStatement& Statement, const EDim Want, const TCHAR* What, const double Least, double& OutValue)
			{
				if (Statement.bSet || Statement.Value == INDEX_NONE)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is %s"), *Statement.Name, What));
					return false;
				}
				FAllowed Allowed;
				Allowed.Where = *Fixed;
				const int32 Node = CompileAs(Statement.Value, Allowed, Want, What);
				double Value = 0.0;
				if (Node == INDEX_NONE)
				{
					return false;
				}
				if (!FoldConstant(Node, Value))
				{
					Error(Codes::NotConstant, Statement.ValuePos, FString::Printf(TEXT("%s is a fixed value in %s"), *Statement.Name, *Table));
					return false;
				}
				if (!(Value >= Least) || !FMath::IsFinite(Value))
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is %s, %g at the least"), *Statement.Name, What, Least));
					return false;
				}
				OutValue = Value;
				return true;
			}

			/** A bare word of a property, one of Words; INDEX_NONE, said, for any other. */
			int32 Word(const FStatement& Statement, const TConstArrayView<const TCHAR*> Words, const TCHAR* What)
			{
				const FAstExpr* Expr = !Statement.bSet && Statement.Value != INDEX_NONE ? &ExprAt(Statement.Value) : nullptr;
				for (int32 Index = 0; Expr && Expr->Kind == EAstExpr::Name && Index < Words.Num(); ++Index)
				{
					if (Expr->Text.Equals(Words[Index], ESearchCase::CaseSensitive))
					{
						return Index;
					}
				}
				Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is %s: %s"), *Statement.Name, What, *JoinWords(Words)));
				return INDEX_NONE;
			}

			/** Classes, as a string, a tuple of strings or a braced set of them; none in an empty set. */
			bool Names(const FStatement& Statement, TArray<FName>& Out)
			{
				Out.Reset();
				if (Statement.bSet)
				{
					for (const FSetItem& Item : Statement.Items)
					{
						if (Item.Value != INDEX_NONE || Item.Args != INDEX_NONE)
						{
							Error(Codes::WrongArgument, Item.Pos, FString::Printf(TEXT("%s names classes, as in %s = { \"lamp\", \"signal\" }"), *Statement.Name, *Statement.Name));
							return false;
						}
						Out.AddUnique(FName(Item.Name));
					}
					return true;
				}
				const FAstExpr* Expr = Statement.Value != INDEX_NONE ? &ExprAt(Statement.Value) : nullptr;
				TArray<const FAstExpr*, TInlineAllocator<8>> Items;
				if (Expr && Expr->Kind == EAstExpr::Tuple)
				{
					for (const int32 Child : Expr->Children)
					{
						Items.Add(&ExprAt(Child));
					}
				}
				else if (Expr)
				{
					Items.Add(Expr);
				}
				for (const FAstExpr* Item : Items)
				{
					if (Item->Kind != EAstExpr::String || Item->Text.IsEmpty())
					{
						Error(Codes::WrongArgument, Item->Pos, FString::Printf(TEXT("%s names classes, as in %s = (\"lamp\", \"signal\")"), *Statement.Name, *Statement.Name));
						return false;
					}
					Out.AddUnique(FName(Item->Text));
				}
				return !Items.IsEmpty();
			}

			/** A statement given twice in one block is said, and the first kept. */
			bool Once(const FStatement& Statement, TSet<FString>& Seen)
			{
				const FString Key = Statement.Kind == EStatement::Property ? Statement.Name : Statement.Keyword + TEXT(" ") + Statement.Name;
				if (Seen.Contains(Key))
				{
					Error(Codes::DuplicateArgument, Statement.Pos, FString::Printf(TEXT("%s is given twice"), *Key));
					return false;
				}
				Seen.Add(Key);
				return true;
			}

			void Unknown(const FStatement& Statement, const TCHAR* Where, const TCHAR* Takes)
			{
				Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("%s has no %s; it takes %s"), Where,
					*(Statement.Kind == EStatement::Property ? Statement.Name : Statement.Keyword), Takes));
			}

			/** A bare word of a property, as Category = Cafe; empty, said, for anything else. */
			FString Name(const FStatement& Statement, const TCHAR* What)
			{
				const FAstExpr* Expr = !Statement.bSet && Statement.Value != INDEX_NONE ? &ExprAt(Statement.Value) : nullptr;
				if (Expr && Expr->Kind == EAstExpr::Name && !Expr->Text.IsEmpty())
				{
					return Expr->Text;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is %s, a word as in %s = Cafe"), *Statement.Name, What, *Statement.Name));
				return FString();
			}

		private:
			TArray<FDreamCityExprNode> Scratch;
			const FString Roots;
			const FString Fixed;
		};

		/** settle Name { ... } (Settle): how the street profiles' and open ground's dressing is settled. */
		class FSettleChecker final : public FTableChecker
		{
		public:
			FSettleChecker(const FStatementFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FTableChecker(InFile, InDiagnostics, TEXT("a settle table"))
			{
			}

			void Run(FDreamCitySettleRules& Out)
			{
				for (const int32 Top : File.Top)
				{
					const FStatement& Block = File.Statements[Top];
					TSet<FString> Seen;
					for (const int32 Child : Block.Children)
					{
						Statement(File.Statements[Child], Out, Seen);
					}
				}
			}

		private:
			void Statement(const FStatement& Statement, FDreamCitySettleRules& Out, TSet<FString>& Seen)
			{
				if (!Once(Statement, Seen))
				{
					return;
				}
				if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Default"))
				{
					Number(Statement, EDim::Length, TEXT("a length"), 0.0, Out.Default);
					return;
				}
				if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Headroom"))
				{
					Number(Statement, EDim::Length, TEXT("a length"), 0.0, Out.Headroom);
					return;
				}
				if (Statement.Kind != EStatement::Block || Statement.Name.IsEmpty())
				{
					Unknown(Statement, TEXT("a settle table"), TEXT("Default, Headroom, and blocks class \"tag\", zone Kind, limit Name and cap Name"));
					return;
				}
				TSet<FString> Inner;
				if (Statement.Keyword == TEXT("class"))
				{
					FDreamCitySettleClass& Class = Out.Classes.AddDefaulted_GetRef();
					Class.Tag = FName(Statement.Name);
					for (const int32 Child : Statement.Children)
					{
						const FStatement& Each = File.Statements[Child];
						if (!Once(Each, Inner))
						{
							continue;
						}
						if (Each.Kind == EStatement::Property && Each.Name == TEXT("Clear"))
						{
							Number(Each, EDim::Length, TEXT("a length"), 0.0, Class.Clear);
						}
						else if (Each.Kind == EStatement::Property && Each.Name == TEXT("Stage"))
						{
							const TCHAR* const Stages[] = { TEXT("Anchor"), TEXT("Fixture"), TEXT("Filler"), TEXT("Clutter"), TEXT("Decal") };
							const int32 Stage = Word(Each, Stages, TEXT("a stage"));
							Class.Stage = Stage == INDEX_NONE ? Class.Stage : static_cast<EDreamCitySettleStage>(Stage);
						}
						else if (Each.Kind == EStatement::Property && Each.Name == TEXT("Keep") && Each.bSet)
						{
							for (const FSetItem& Item : Each.Items)
							{
								FAllowed Allowed;
								Allowed.Where = TEXT("in a settle table, whose values are fixed");
								const int32 Node = Item.Value == INDEX_NONE ? INDEX_NONE : CompileAs(Item.Value, Allowed, EDim::Length, TEXT("a length"));
								double Value = 0.0;
								if (Node == INDEX_NONE || !FoldConstant(Node, Value) || !(Value >= 0.0))
								{
									Error(Codes::WrongArgument, Item.Pos, TEXT("Keep gives each class how far to keep from it, as in Keep = { \"lamp\": 7.62m }"));
									continue;
								}
								Class.Keep.Add({ FName(Item.Name), Value });
							}
						}
						else
						{
							Unknown(Each, TEXT("a class"), TEXT("Clear, Stage and Keep = { \"class\": length }"));
						}
					}
					return;
				}
				if (Statement.Keyword == TEXT("zone"))
				{
					const TCHAR* const Kinds[] = { TEXT("Door"), TEXT("Drive"), TEXT("Crossing"), TEXT("Corner"), TEXT("Sight"), TEXT("Stop"), TEXT("Painted"), TEXT("Territory") };
					int32 Kind = INDEX_NONE;
					for (int32 Index = 0; Index < UE_ARRAY_COUNT(Kinds); ++Index)
					{
						Kind = Statement.Name.Equals(Kinds[Index], ESearchCase::CaseSensitive) ? Index : Kind;
					}
					if (Kind == INDEX_NONE)
					{
						Error(Codes::WrongArgument, Statement.NamePos, FString::Printf(TEXT("zone %s: a table keeps clear %s"), *Statement.Name, *JoinWords(Kinds)));
						return;
					}
					FDreamCitySettleZoneRule& Zone = Out.Zones.AddDefaulted_GetRef();
					Zone.Zone = static_cast<EDreamCitySettleZone>(Kind);
					for (const int32 Child : Statement.Children)
					{
						const FStatement& Each = File.Statements[Child];
						if (!Once(Each, Inner) || Each.Kind != EStatement::Property)
						{
							Unknown(Each, TEXT("a zone"), TEXT("Margin, Reach, Height, Field, Above, Allow and Anchors"));
							continue;
						}
						if (Each.Name == TEXT("Margin"))
						{
							Number(Each, EDim::Length, TEXT("a length"), 0.0, Zone.Margin);
						}
						else if (Each.Name == TEXT("Reach"))
						{
							Number(Each, EDim::Length, TEXT("a length"), 0.0, Zone.Reach);
						}
						else if (Each.Name == TEXT("Height"))
						{
							Number(Each, EDim::Length, TEXT("a length"), 0.0, Zone.Height);
						}
						else if (Each.Name == TEXT("Above"))
						{
							Number(Each, EDim::Scalar, TEXT("an amount"), 0.0, Zone.Above);
						}
						else if (Each.Name == TEXT("Field"))
						{
							const FAstExpr* Expr = !Each.bSet && Each.Value != INDEX_NONE ? &ExprAt(Each.Value) : nullptr;
							if (Expr && Expr->Kind == EAstExpr::Name)
							{
								Zone.Field = FName(Expr->Text);
							}
							else
							{
								Error(Codes::WrongArgument, Each.ValuePos, TEXT("Field is the name of one of the city's fields, as in Field = Opening"));
							}
						}
						else if (Each.Name == TEXT("Allow"))
						{
							Names(Each, Zone.Allow);
						}
						else if (Each.Name == TEXT("Anchors"))
						{
							const TCHAR* const Ways[] = { TEXT("Keep"), TEXT("Clear") };
							const int32 Way = Word(Each, Ways, TEXT("what a zone does with an anchor"));
							Zone.Anchors = Way == INDEX_NONE ? Zone.Anchors : static_cast<EDreamCitySettleAnchors>(Way);
						}
						else
						{
							Unknown(Each, TEXT("a zone"), TEXT("Margin, Reach, Height, Field, Above, Allow and Anchors"));
						}
					}
					if (Zone.Zone == EDreamCitySettleZone::Painted && Zone.Field.IsNone())
					{
						Error(Codes::MissingArgument, Statement.Pos, TEXT("zone Painted keeps clear where a field reads more than Above: give it Field = <Name>"));
					}
					return;
				}
				if (Statement.Keyword == TEXT("limit"))
				{
					FDreamCitySettleLimit& Limit = Out.Limits.AddDefaulted_GetRef();
					Limit.Name = FName(Statement.Name);
					for (const int32 Child : Statement.Children)
					{
						const FStatement& Each = File.Statements[Child];
						double Count = 0.0;
						if (!Once(Each, Inner))
						{
							continue;
						}
						if (Each.Kind == EStatement::Property && Each.Name == TEXT("Count"))
						{
							if (Number(Each, EDim::Scalar, TEXT("a count"), 0.0, Count))
							{
								Limit.Count = FMath::RoundToInt32(Count);
							}
						}
						else if (Each.Kind == EStatement::Property && Each.Name == TEXT("Per"))
						{
							const TCHAR* const Pers[] = { TEXT("City"), TEXT("District"), TEXT("Block"), TEXT("Road"), TEXT("Street") };
							const int32 Per = Word(Each, Pers, TEXT("what a limit counts in"));
							Limit.Per = Per == INDEX_NONE ? Limit.Per : static_cast<EDreamCitySettlePer>(Per);
						}
						else
						{
							Unknown(Each, TEXT("a limit"), TEXT("Count and Per"));
						}
					}
					return;
				}
				if (Statement.Keyword == TEXT("cap"))
				{
					FDreamCitySettleCap& Cap = Out.Caps.AddDefaulted_GetRef();
					Cap.Name = FName(Statement.Name);
					for (const int32 Child : Statement.Children)
					{
						const FStatement& Each = File.Statements[Child];
						double Count = 0.0;
						if (!Once(Each, Inner))
						{
							continue;
						}
						if (Each.Kind == EStatement::Property && Each.Name == TEXT("Count"))
						{
							if (Number(Each, EDim::Scalar, TEXT("a count"), 1.0, Count))
							{
								Cap.Count = FMath::RoundToInt32(Count);
							}
						}
						else if (Each.Kind == EStatement::Property && Each.Name == TEXT("Within"))
						{
							Number(Each, EDim::Length, TEXT("a length"), 1.0, Cap.Within);
						}
						else if (Each.Kind == EStatement::Property && Each.Name == TEXT("Of"))
						{
							Names(Each, Cap.Of);
						}
						else
						{
							Unknown(Each, TEXT("a cap"), TEXT("Of, Count and Within"));
						}
					}
					if (Cap.Of.IsEmpty())
					{
						Error(Codes::MissingArgument, Statement.Pos, FString::Printf(TEXT("cap %s caps the classes Of names: give it Of = (\"lamp\", ...)"), *Statement.Name));
					}
					return;
				}
				Unknown(Statement, TEXT("a settle table"), TEXT("Default, Headroom, and blocks class \"tag\", zone Kind, limit Name and cap Name"));
			}
		};

		/**
		 * brands Name { brand Lumen { Word = "Lumen"; Category = Cafe; Colour = "#A88452"; Font = Bold; Chain = true;
		 * Limit = CafeChain; } ... } (Brands): the brands a city's shops are, each what it sells and how its signs look.
		 */
		class FBrandsChecker final : public FTableChecker
		{
		public:
			FBrandsChecker(const FStatementFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FTableChecker(InFile, InDiagnostics, TEXT("a brands table"))
			{
			}

			void Run(TArray<FDreamCityBrand>& Out)
			{
				for (const int32 Top : File.Top)
				{
					const FStatement& Block = File.Statements[Top];
					TSet<FString> Seen;
					for (const int32 Child : Block.Children)
					{
						const FStatement& Statement = File.Statements[Child];
						if (!Once(Statement, Seen))
						{
							continue;
						}
						if (Statement.Kind != EStatement::Block || Statement.Keyword != TEXT("brand") || Statement.Name.IsEmpty())
						{
							Unknown(Statement, TEXT("a brands table"), TEXT("blocks brand Name { ... }"));
							continue;
						}
						Brand(Statement, Out.AddDefaulted_GetRef());
					}
				}
			}

		private:
			void Brand(const FStatement& Block, FDreamCityBrand& Out)
			{
				Out.Name = FName(Block.Name);
				Out.Word = Block.Name;
				TSet<FString> Seen;
				bool bCategory = false;
				const FString Where = FString::Printf(TEXT("brand %s"), *Block.Name);
				for (const int32 Child : Block.Children)
				{
					const FStatement& Each = File.Statements[Child];
					if (!Once(Each, Seen))
					{
						continue;
					}
					const FAstExpr* Expr = Each.Kind == EStatement::Property && !Each.bSet && Each.Value != INDEX_NONE ? &ExprAt(Each.Value) : nullptr;
					if (Each.Kind != EStatement::Property)
					{
						Unknown(Each, *Where, TEXT("Word, Category, Colour, Font, Chain and Limit"));
					}
					else if (Each.Name == TEXT("Word"))
					{
						// What its signs say, in any script: its name unless it says.
						if (Expr && Expr->Kind == EAstExpr::String && !Expr->Text.TrimStartAndEnd().IsEmpty())
						{
							Out.Word = Expr->Text;
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Word is what the brand's signs say, a string with something in it, as in Word = \"Lumen\""));
						}
					}
					else if (Each.Name == TEXT("Category"))
					{
						const FString Category = Name(Each, TEXT("what the brand sells"));
						bCategory |= !Category.IsEmpty();
						Out.Category = Category.IsEmpty() ? NAME_None : FName(Category);
					}
					else if (Each.Name == TEXT("Colour"))
					{
						// "#RRGGBB", sRGB.
						const FString Hex = Expr && Expr->Kind == EAstExpr::String ? Expr->Text : FString();
						bool bHex = Hex.Len() == 7 && Hex[0] == TEXT('#');
						for (int32 Index = 1; bHex && Index < Hex.Len(); ++Index)
						{
							bHex = FChar::IsHexDigit(Hex[Index]);
						}
						if (bHex)
						{
							Out.Colour = FColor::FromHex(Hex);
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Colour is the brand's colour as \"#RRGGBB\", as in Colour = \"#A88452\""));
						}
					}
					else if (Each.Name == TEXT("Font"))
					{
						// One of the engine's faces by name, or a font file of the project's or the plugin's, written as a path.
						if (Expr && Expr->Kind == EAstExpr::String)
						{
							FString Why;
							if (DreamCity::Lettering::CheckFileFace(Expr->Text, Why))
							{
								Out.FontPath = Expr->Text;
							}
							else
							{
								Error(Codes::WrongArgument, Each.ValuePos, FString::Printf(TEXT("Font is one of the engine's faces or a font file of the project's or the plugin's, as in Font = \"@game/Fonts/A.otf\": %s"), *Why));
							}
						}
						else
						{
							const TCHAR* const Fonts[] = { TEXT("Sans"), TEXT("Bold"), TEXT("Condensed"), TEXT("Light"), TEXT("Black"), TEXT("Italic"), TEXT("Mono"), TEXT("CJK") };
							const int32 Font = Word(Each, Fonts, TEXT("the face its signs are written in"));
							if (Font != INDEX_NONE)
							{
								Out.Font = static_cast<EDreamCityBrandFont>(Font);
							}
						}
					}
					else if (Each.Name == TEXT("Chain"))
					{
						if (Expr && Expr->Kind == EAstExpr::Bool)
						{
							Out.bChain = Expr->bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Chain is true, a brand with many shops, as many as its Limit lets, or false"));
						}
					}
					else if (Each.Name == TEXT("Limit"))
					{
						const FString Limit = Name(Each, TEXT("a limit of the city's settle table"));
						Out.Limit = Limit.IsEmpty() ? NAME_None : FName(Limit);
					}
					else
					{
						Unknown(Each, *Where, TEXT("Word, Category, Colour, Font, Chain and Limit"));
					}
				}
				if (!bCategory)
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("brand %s sells something a district's Shops chooses it by: give it Category = Cafe"), *Block.Name));
				}
			}
		};

		/**
		 * names Name { Stems = { "Qingshi", "Yingqiao" }; Formats { Local = "{stem} Street"; Lane = "{parent} Lane {n}"; }
		 * Numbers { Format = "{n} {street}"; Sub = "{n}-{sub}"; Odd = Left; Step = 10m; } Skip = { Lane }; } (Names): the stems a
		 * city's streets are named from, how each class's are named from a stem, and how their doors are numbered.
		 */
		class FNamesChecker final : public FTableChecker
		{
		public:
			FNamesChecker(const FStatementFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FTableChecker(InFile, InDiagnostics, TEXT("a names table"))
			{
			}

			void Run(FDreamCityNameTable& Out)
			{
				for (const int32 Top : File.Top)
				{
					const FStatement& Block = File.Statements[Top];
					TSet<FString> Seen;
					bool bStems = false;
					for (const int32 Child : Block.Children)
					{
						const FStatement& Statement = File.Statements[Child];
						if (!Once(Statement, Seen))
						{
							continue;
						}
						if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Stems"))
						{
							bStems = Stems(Statement, Out.Stems);
						}
						else if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Skip"))
						{
							Skip(Statement, Out.Skip);
						}
						else if (Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("Formats") && Statement.Name.IsEmpty())
						{
							Formats(Statement, Out.Formats);
						}
						else if (Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("Numbers") && Statement.Name.IsEmpty())
						{
							Numbers(Statement, Out);
						}
						else if (Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("Stops") && Statement.Name.IsEmpty())
						{
							Stops(Statement, Out);
						}
						else
						{
							Unknown(Statement, TEXT("a names table"), TEXT("Stems = { ... }, Skip = { ... }, and blocks Formats { ... }, Numbers { ... } and Stops { ... }"));
						}
					}
					if (!bStems)
					{
						Error(Codes::NamesWithoutStems, Block.Pos, TEXT("a names table names its streets from Stems, as in Stems = { \"Qingshi\", \"Yingqiao\" }"));
					}
				}
			}

		private:
			/** Whether every {placeholder} of a format is one of Known; each that is not is said. */
			bool Placeholders(const FString& Format, const FSourcePos& Pos, const TConstArrayView<const TCHAR*> Known)
			{
				bool bGood = true;
				for (int32 Open = Format.Find(TEXT("{")); Open != INDEX_NONE; Open = Format.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open + 1))
				{
					const int32 Close = Format.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open + 1);
					const FString Word = Close == INDEX_NONE ? Format.Mid(Open + 1) : Format.Mid(Open + 1, Close - Open - 1);
					if (Close == INDEX_NONE || !Known.ContainsByPredicate([&Word](const TCHAR* Each) { return Word.Equals(Each, ESearchCase::CaseSensitive); }))
					{
						FString Fills;
						for (const TCHAR* Each : Known)
						{
							Fills += Fills.IsEmpty() ? FString::Printf(TEXT("{%s}"), Each) : FString::Printf(TEXT(", {%s}"), Each);
						}
						Error(Codes::NamesUnknownPlaceholder, Pos, FString::Printf(TEXT("%s holds {%s}, which a names table does not fill here: it fills %s"), *Format, *Word, *Fills));
						bGood = false;
					}
				}
				return bGood;
			}

			/** A string property's value; empty, said, where it is no string with something in it. */
			FString Text(const FStatement& Statement, const TCHAR* What)
			{
				const FAstExpr* Expr = Statement.Kind == EStatement::Property && !Statement.bSet && Statement.Value != INDEX_NONE ? &ExprAt(Statement.Value) : nullptr;
				if (Expr && Expr->Kind == EAstExpr::String && !Expr->Text.TrimStartAndEnd().IsEmpty())
				{
					return Expr->Text;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is %s, a string"), *Statement.Name, What));
				return FString();
			}

			/** True where Stems was given, rightly or not: what is wrong of it is said here. */
			bool Stems(const FStatement& Statement, TArray<FString>& Out)
			{
				if (!Statement.bSet)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Stems is a braced set of strings, as in Stems = { \"Qingshi\", \"Yingqiao\" }"));
					return true;
				}
				for (const FSetItem& Item : Statement.Items)
				{
					if (!Item.bQuoted || Item.Value != INDEX_NONE || Item.Args != INDEX_NONE || Item.Name.TrimStartAndEnd().IsEmpty())
					{
						Error(Codes::WrongArgument, Item.Pos, TEXT("a stem is a string with something in it, as in Stems = { \"Qingshi\", \"Yingqiao\" }"));
						continue;
					}
					if (Out.Contains(Item.Name))
					{
						Warning(Codes::NamesStemTwice, Item.Pos, FString::Printf(TEXT("the stem \"%s\" is given twice: it is drawn once"), *Item.Name));
						continue;
					}
					Out.Add(Item.Name);
				}
				if (Out.IsEmpty())
				{
					Error(Codes::NamesWithoutStems, Statement.ValuePos, TEXT("Stems holds no stem: a names table names its streets from them"));
				}
				return true;
			}

			void Skip(const FStatement& Statement, TArray<FName>& Out)
			{
				if (!Statement.bSet)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Skip is a braced set of road classes, as in Skip = { Lane }"));
					return;
				}
				for (const FSetItem& Item : Statement.Items)
				{
					if (Item.Value != INDEX_NONE || Item.Args != INDEX_NONE || Item.Name.IsEmpty())
					{
						Error(Codes::WrongArgument, Item.Pos, TEXT("Skip is a braced set of road classes, as in Skip = { Lane }"));
						continue;
					}
					Out.AddUnique(FName(Item.Name));
				}
			}

			void Formats(const FStatement& Block, TArray<TPair<FName, FString>>& Out)
			{
				static const TCHAR* const Known[] = { TEXT("stem"), TEXT("parent"), TEXT("n"), TEXT("seq") };
				TSet<FString> Seen;
				for (const int32 Child : Block.Children)
				{
					const FStatement& Each = File.Statements[Child];
					if (!Once(Each, Seen))
					{
						continue;
					}
					if (Each.Kind != EStatement::Property)
					{
						Unknown(Each, TEXT("Formats"), TEXT("one Class = \"...\" for each class of road"));
						continue;
					}
					const FString Format = Text(Each, TEXT("how a street of the class is named"));
					if (!Format.IsEmpty() && Placeholders(Format, Each.ValuePos, Known))
					{
						Out.Emplace(FName(Each.Name), Format);
					}
				}
			}

			/** Stops { Cross = "{street}{cross}口"; Along = "{street}站"; Station = "{district}站"; }: how a stop or a station the city
			 *  gives no title is called. */
			void Stops(const FStatement& Block, FDreamCityNameTable& Out)
			{
				TSet<FString> Seen;
				for (const int32 Child : Block.Children)
				{
					const FStatement& Each = File.Statements[Child];
					if (!Once(Each, Seen))
					{
						continue;
					}
					if (Each.Kind == EStatement::Property && Each.Name == TEXT("Cross"))
					{
						static const TCHAR* const Known[] = { TEXT("street"), TEXT("cross") };
						const FString Format = Text(Each, TEXT("how a stop is called by the street crossing its own near it"));
						if (!Format.IsEmpty() && Placeholders(Format, Each.ValuePos, Known))
						{
							Out.StopCross = Format;
						}
					}
					else if (Each.Kind == EStatement::Property && Each.Name == TEXT("Along"))
					{
						static const TCHAR* const Known[] = { TEXT("street") };
						const FString Format = Text(Each, TEXT("how a stop is called along its own street"));
						if (!Format.IsEmpty() && Placeholders(Format, Each.ValuePos, Known))
						{
							Out.StopAlong = Format;
						}
					}
					else if (Each.Kind == EStatement::Property && Each.Name == TEXT("Station"))
					{
						static const TCHAR* const Known[] = { TEXT("district"), TEXT("street") };
						const FString Format = Text(Each, TEXT("how a rail station is called"));
						if (!Format.IsEmpty() && Placeholders(Format, Each.ValuePos, Known))
						{
							Out.StopStation = Format;
						}
					}
					else
					{
						Unknown(Each, TEXT("Stops"), TEXT("Cross, Along and Station"));
					}
				}
			}

			void Numbers(const FStatement& Block, FDreamCityNameTable& Out)
			{
				TSet<FString> Seen;
				for (const int32 Child : Block.Children)
				{
					const FStatement& Each = File.Statements[Child];
					if (!Once(Each, Seen))
					{
						continue;
					}
					if (Each.Kind != EStatement::Property)
					{
						Unknown(Each, TEXT("Numbers"), TEXT("Format, Sub, Plate, Odd and Step"));
					}
					else if (Each.Name == TEXT("Format"))
					{
						static const TCHAR* const Known[] = { TEXT("street"), TEXT("n") };
						const FString Format = Text(Each, TEXT("how a door's address is written"));
						if (!Format.IsEmpty() && Placeholders(Format, Each.ValuePos, Known))
						{
							Out.NumberFormat = Format;
						}
					}
					else if (Each.Name == TEXT("Sub"))
					{
						static const TCHAR* const Known[] = { TEXT("n"), TEXT("sub") };
						const FString Format = Text(Each, TEXT("how a second door's number is written"));
						if (!Format.IsEmpty() && Placeholders(Format, Each.ValuePos, Known))
						{
							Out.SubFormat = Format;
						}
					}
					else if (Each.Name == TEXT("Plate"))
					{
						static const TCHAR* const Known[] = { TEXT("n") };
						const FString Format = Text(Each, TEXT("what the plate by a door says"));
						if (!Format.IsEmpty() && Placeholders(Format, Each.ValuePos, Known))
						{
							Out.PlateFormat = Format;
						}
					}
					else if (Each.Name == TEXT("Odd"))
					{
						const FAstExpr* Expr = !Each.bSet && Each.Value != INDEX_NONE ? &ExprAt(Each.Value) : nullptr;
						if (Expr && Expr->Kind == EAstExpr::Name && (Expr->Text == TEXT("Left") || Expr->Text == TEXT("Right")))
						{
							Out.bOddLeft = Expr->Text == TEXT("Left");
						}
						else
						{
							Error(Codes::NamesNumbersWrong, Each.ValuePos, TEXT("Odd is the side the odd numbers are on, looking along a street from where it starts: Left or Right"));
						}
					}
					else if (Each.Name == TEXT("Step"))
					{
						// A length; nothing or less is no step.
						double Step = 0.0;
						if (Number(Each, EDim::Length, TEXT("how far along a street one pair of numbers runs, a length"), 0.0, Step))
						{
							if (Step > 0.0)
							{
								Out.Step = Step;
							}
							else
							{
								Error(Codes::NamesNumbersWrong, Each.ValuePos, TEXT("Step is how far along a street one pair of numbers runs: more than nothing, as in Step = 10m"));
							}
						}
					}
					else
					{
						Unknown(Each, TEXT("Numbers"), TEXT("Format, Sub, Plate, Odd and Step"));
					}
				}
			}
		};

		/**
		 * adverts Name { Brands = Town; Atlas = "/Game/Ads/T_Ads"; Grid = (8, 4); Pad = 16; ad Lumen { Cells = (0, 1);
		 * Shape = (2, 3); Words = (0.08, 0.05, 0.84, 0.2); Ink = "#5A4433"; } ... } (Adverts): the pictures of one atlas, each a
		 * brand's, in the cells of its grid.
		 */
		class FAdvertsChecker final : public FTableChecker
		{
		public:
			FAdvertsChecker(const FStatementFile& InFile, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FTableChecker(InFile, InDiagnostics, TEXT("an adverts table"))
			{
			}

			void Run(FDreamCityAdverts& Out)
			{
				for (const int32 Top : File.Top)
				{
					const FStatement& Block = File.Statements[Top];
					TSet<FString> Seen;
					bool bBrands = false;
					bool bAtlas = false;
					bool bGrid = false;
					// Where each ad block stands, by its place in Out.Ads.
					TArray<FSourcePos> Placed;
					for (const int32 Child : Block.Children)
					{
						const FStatement& Statement = File.Statements[Child];
						// A brand may have several pictures, a poster and a billboard: its ad blocks are not given twice.
						const bool bAd = Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("ad");
						if (!bAd && !Once(Statement, Seen))
						{
							continue;
						}
						const FAstExpr* Expr = Statement.Kind == EStatement::Property && !Statement.bSet && Statement.Value != INDEX_NONE ? &ExprAt(Statement.Value) : nullptr;
						if (bAd && !Statement.Name.IsEmpty())
						{
							Ad(Statement, Out.Ads.AddDefaulted_GetRef(), Placed);
						}
						else if (Statement.Kind != EStatement::Property)
						{
							Unknown(Statement, TEXT("an adverts table"), TEXT("Brands, Atlas, Grid, Pad and blocks ad Brand { ... }"));
						}
						else if (Statement.Name == TEXT("Brands"))
						{
							const FString Brands = Name(Statement, TEXT("the brands table its pictures' brands are of"));
							bBrands |= !Brands.IsEmpty();
							Out.Brands = Brands.IsEmpty() ? NAME_None : FName(Brands);
						}
						else if (Statement.Name == TEXT("Atlas"))
						{
							if (Expr && Expr->Kind == EAstExpr::String && !Expr->Text.TrimStartAndEnd().IsEmpty())
							{
								Out.Atlas = Expr->Text;
								bAtlas = true;
							}
							else
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Atlas is the texture its pictures are cells of, a path as in Atlas = \"/Game/Ads/T_Ads\""));
							}
						}
						else if (Statement.Name == TEXT("Grid"))
						{
							TArray<double> Counts;
							if (Wholes(Statement, 2, 1, Counts))
							{
								Out.Grid = FIntPoint(static_cast<int32>(Counts[0]), static_cast<int32>(Counts[1]));
								bGrid = true;
							}
							else
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Grid is how many cells across and down the atlas holds, as in Grid = (8, 4)"));
							}
						}
						else if (Statement.Name == TEXT("Pad"))
						{
							TArray<double> Texels;
							if (Wholes(Statement, 1, 0, Texels))
							{
								Out.Pad = static_cast<int32>(Texels[0]);
							}
							else
							{
								Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Pad is how many texels in from each edge of a cell its picture starts, a whole number as in Pad = 16"));
							}
						}
						else
						{
							Unknown(Statement, TEXT("an adverts table"), TEXT("Brands, Atlas, Grid, Pad and blocks ad Brand { ... }"));
						}
					}
					if (!bBrands)
					{
						Error(Codes::MissingArgument, Block.Pos, TEXT("an adverts table says whose brands its pictures are, as in Brands = Town"));
					}
					if (!bAtlas)
					{
						Error(Codes::MissingArgument, Block.Pos, TEXT("an adverts table names the atlas its pictures are cells of, as in Atlas = \"/Game/Ads/T_Ads\""));
					}
					// Each ad with texts known to a localization by a key of its own: its Id, else its brand.
					TMap<FName, int32> Keys;
					for (int32 Index = 0; Index < Out.Ads.Num(); ++Index)
					{
						const FDreamCityAd& Each = Out.Ads[Index];
						if (Each.Texts.IsEmpty())
						{
							continue;
						}
						const FName Key = Each.Id.IsNone() ? Each.Brand : Each.Id;
						if (const int32* Other = Keys.Find(Key))
						{
							Error(Codes::AdTextKeyShared, Placed[Index], FString::Printf(TEXT("ad %s's texts are known to a localization by %s, as the texts of an ad before it of %s are: give one of them an Id, as in Id = %sPoster"),
								*Each.Brand.ToString(), *Key.ToString(), *Out.Ads[*Other].Brand.ToString(), *Each.Brand.ToString()));
						}
						else
						{
							Keys.Add(Key, Index);
						}
					}
					if (!bGrid)
					{
						Error(Codes::MissingArgument, Block.Pos, TEXT("an adverts table says how many cells across and down its atlas holds, as in Grid = (8, 4)"));
						continue;
					}
					// Each version's cells within the grid, a span starting on a multiple of itself, and no cell taken twice.
					TMap<int32, int32> Taken;
					for (int32 Index = 0; Index < Out.Ads.Num(); ++Index)
					{
						const FDreamCityAd& Each = Out.Ads[Index];
						for (const int32 Cell : Each.Cells)
						{
							const FSourcePos& Pos = Placed[Index];
							const int32 Column = Cell % Out.Grid.X;
							const int32 Row = Cell / Out.Grid.X;
							if (Row + Each.Span.Y > Out.Grid.Y || Column + Each.Span.X > Out.Grid.X || Column % Each.Span.X != 0 || Row % Each.Span.Y != 0)
							{
								Error(Codes::WrongArgument, Pos, FString::Printf(TEXT("ad %s's cell %d does not hold a picture %d by %d cells in a grid %d by %d: it starts on a multiple of its span, and its span lies within the grid"),
									*Each.Brand.ToString(), Cell, Each.Span.X, Each.Span.Y, Out.Grid.X, Out.Grid.Y));
								continue;
							}
							for (int32 Down = 0; Down < Each.Span.Y; ++Down)
							{
								for (int32 Across = 0; Across < Each.Span.X; ++Across)
								{
									const int32 Under = (Row + Down) * Out.Grid.X + Column + Across;
									if (const int32* Other = Taken.Find(Under))
									{
										Error(Codes::DuplicateName, Pos, FString::Printf(TEXT("cell %d is given twice, to ad %s and ad %s"), Under,
											*Out.Ads[*Other].Brand.ToString(), *Each.Brand.ToString()));
									}
									else
									{
										Taken.Add(Under, Index);
									}
								}
							}
						}
					}
				}
			}

		private:
			/** Count whole numbers, each Least or more, as a number alone or a tuple of them: Grid = (8, 4), Pad = 16. */
			bool Wholes(const FStatement& Statement, const int32 Count, const double Least, TArray<double>& Out)
			{
				Out.Reset();
				const FAstExpr* Expr = !Statement.bSet && Statement.Value != INDEX_NONE ? &ExprAt(Statement.Value) : nullptr;
				if (!Expr)
				{
					return false;
				}
				TArray<const FAstExpr*, TInlineAllocator<8>> Items;
				if (Expr->Kind == EAstExpr::Tuple)
				{
					for (const int32 Child : Expr->Children)
					{
						Items.Add(&ExprAt(Child));
					}
				}
				else
				{
					Items.Add(Expr);
				}
				for (const FAstExpr* Item : Items)
				{
					if (Item->Kind != EAstExpr::Number || Item->Unit != EUnit::None || Item->Number < Least || Item->Number != FMath::FloorToDouble(Item->Number))
					{
						return false;
					}
					Out.Add(Item->Number);
				}
				return Count == INDEX_NONE ? !Out.IsEmpty() : Out.Num() == Count;
			}

			/** Count plain numbers from Least to Most, as a tuple: Shape = (2, 3), Words = (0.08, 0.05, 0.84, 0.2). */
			bool Numbers(const FStatement& Statement, const int32 Count, const double Least, const double Most, TArray<double>& Out)
			{
				Out.Reset();
				const FAstExpr* Expr = !Statement.bSet && Statement.Value != INDEX_NONE ? &ExprAt(Statement.Value) : nullptr;
				if (!Expr || Expr->Kind != EAstExpr::Tuple || Expr->Children.Num() != Count)
				{
					return false;
				}
				for (const int32 Child : Expr->Children)
				{
					const FAstExpr& Item = ExprAt(Child);
					if (Item.Kind != EAstExpr::Number || Item.Unit != EUnit::None || !(Item.Number >= Least) || !(Item.Number <= Most))
					{
						return false;
					}
					Out.Add(Item.Number);
				}
				return true;
			}

			void Ad(const FStatement& Block, FDreamCityAd& Out, TArray<FSourcePos>& Placed)
			{
				Out.Brand = FName(Block.Name);
				Placed.Add(Block.Pos);
				TSet<FString> Seen;
				TSet<FString> Named;
				bool bCells = false;
				bool bWords = false;
				const FString Where = FString::Printf(TEXT("ad %s"), *Block.Name);
				for (const int32 Child : Block.Children)
				{
					const FStatement& Each = File.Statements[Child];
					// Its texts, each named once.
					if (Each.Kind == EStatement::Block && Each.Keyword == TEXT("text") && !Each.Name.IsEmpty())
					{
						if (Named.Contains(Each.Name))
						{
							Error(Codes::DuplicateArgument, Each.Pos, FString::Printf(TEXT("%s has two texts called %s"), *Where, *Each.Name));
							continue;
						}
						Named.Add(Each.Name);
						Text(Each, Where, Out.Texts.AddDefaulted_GetRef());
						continue;
					}
					if (!Once(Each, Seen))
					{
						continue;
					}
					const FAstExpr* Expr = Each.Kind == EStatement::Property && !Each.bSet && Each.Value != INDEX_NONE ? &ExprAt(Each.Value) : nullptr;
					TArray<double> Values;
					if (Each.Kind != EStatement::Property)
					{
						Unknown(Each, *Where, TEXT("Id, Cells, Span, Shape, Words, Ink and blocks text Name { ... }"));
					}
					else if (Each.Name == TEXT("Id"))
					{
						const FString Id = Name(Each, TEXT("what the ad's texts are known by to a localization"));
						Out.Id = Id.IsEmpty() ? NAME_None : FName(Id);
					}
					else if (Each.Name == TEXT("Cells"))
					{
						if (Wholes(Each, INDEX_NONE, 0, Values))
						{
							for (const double Value : Values)
							{
								Out.Cells.Add(static_cast<int32>(Value));
							}
							bCells = true;
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Cells are the cells its versions are drawn in, counted along the rows from 0, as in Cells = (0, 1)"));
						}
					}
					else if (Each.Name == TEXT("Span"))
					{
						if (Wholes(Each, 2, 1, Values))
						{
							Out.Span = FIntPoint(static_cast<int32>(Values[0]), static_cast<int32>(Values[1]));
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Span is how many cells across and down each version takes, as in Span = (4, 1)"));
						}
					}
					else if (Each.Name == TEXT("Shape"))
					{
						if (Numbers(Each, 2, UE_SMALL_NUMBER, UE_BIG_NUMBER, Values))
						{
							Out.Shape = FVector2f(static_cast<float>(Values[0]), static_cast<float>(Values[1]));
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Shape is the picture's width to its height, as in Shape = (2, 3)"));
						}
					}
					else if (Each.Name == TEXT("Words"))
					{
						bWords = true;
						if (Numbers(Each, 4, 0.0, 1.0, Values) && Values[0] + Values[2] <= 1.0 && Values[1] + Values[3] <= 1.0 && Values[2] > 0.0 && Values[3] > 0.0)
						{
							Out.Words = FVector4f(static_cast<float>(Values[0]), static_cast<float>(Values[1]), static_cast<float>(Values[2]), static_cast<float>(Values[3]));
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Words is where its words go over the picture, x, y, width and height as fractions of it, within it, as in Words = (0.08, 0.05, 0.84, 0.2)"));
						}
					}
					else if (Each.Name == TEXT("Ink"))
					{
						const FString Hex = Expr && Expr->Kind == EAstExpr::String ? Expr->Text : FString();
						bool bHex = Hex.Len() == 7 && Hex[0] == TEXT('#');
						for (int32 Index = 1; bHex && Index < Hex.Len(); ++Index)
						{
							bHex = FChar::IsHexDigit(Hex[Index]);
						}
						if (bHex)
						{
							Out.Ink = FColor::FromHex(Hex);
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Ink is what its words are written in, as \"#RRGGBB\", as in Ink = \"#5A4433\""));
						}
					}
					else
					{
						Unknown(Each, *Where, TEXT("Id, Cells, Span, Shape, Words, Ink and blocks text Name { ... }"));
					}
				}
				if (!bCells)
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("ad %s is drawn in cells of the atlas: give it Cells = (0, 1)"), *Block.Name));
				}
				if (bWords && !Out.Texts.IsEmpty())
				{
					Error(Codes::WrongArgument, Block.Pos, FString::Printf(TEXT("%s writes its brand's word in Words or its texts, not both: say Say = Brand in a text instead"), *Where));
				}
			}

			/** A colour as "#RRGGBB", into Out; false, saying so, where it is not one. */
			bool Hex(const FStatement& Each, const TCHAR* Usage, FColor& Out)
			{
				const FAstExpr* Expr = Each.Kind == EStatement::Property && !Each.bSet && Each.Value != INDEX_NONE ? &ExprAt(Each.Value) : nullptr;
				const FString Value = Expr && Expr->Kind == EAstExpr::String ? Expr->Text : FString();
				bool bHex = Value.Len() == 7 && Value[0] == TEXT('#');
				for (int32 Index = 1; bHex && Index < Value.Len(); ++Index)
				{
					bHex = FChar::IsHexDigit(Value[Index]);
				}
				if (!bHex)
				{
					Error(Codes::WrongArgument, Each.ValuePos, Usage);
					return false;
				}
				Out = FColor::FromHex(Value);
				return true;
			}

			/** A face as a brand's Font is written: one of the engine's by name, or a font file, into Out as its file. */
			void Face(const FStatement& Each, FString& Out)
			{
				const FAstExpr* Expr = Each.Kind == EStatement::Property && !Each.bSet && Each.Value != INDEX_NONE ? &ExprAt(Each.Value) : nullptr;
				if (Expr && Expr->Kind == EAstExpr::String)
				{
					FString Why;
					if (DreamCity::Lettering::CheckFileFace(Expr->Text, Why))
					{
						Out = Expr->Text;
					}
					else
					{
						Error(Codes::WrongArgument, Each.ValuePos, FString::Printf(TEXT("Font is one of the engine's faces or a font file of the project's or the plugin's, as in Font = \"@game/Fonts/A.otf\": %s"), *Why));
					}
					return;
				}
				const TCHAR* const Fonts[] = { TEXT("Sans"), TEXT("Bold"), TEXT("Condensed"), TEXT("Light"), TEXT("Black"), TEXT("Italic"), TEXT("Mono"), TEXT("CJK") };
				const int32 Font = Word(Each, Fonts, TEXT("the face the text is written in"));
				if (Font != INDEX_NONE)
				{
					Out = DreamCity::Brands::FontFile(static_cast<EDreamCityBrandFont>(Font));
				}
			}

			/**
			 * text Head { Box = (0.1, 0.07, 0.8, 0.19); Say = "Line\nLine" or ("Line", "Line") or Brand; Font; Ink; Align;
			 * Upright; Leading; Rule; RuleInk; RuleLength; RuleWeight; RuleGap; } (Grammar.md, Adverts tables).
			 */
			void Text(const FStatement& Block, const FString& Of, FDreamCityAdText& Out)
			{
				Out.Name = FName(Block.Name);
				TSet<FString> Seen;
				bool bBox = false;
				bool bSay = false;
				const FString Where = FString::Printf(TEXT("%s's text %s"), *Of, *Block.Name);
				const TCHAR* const Known = TEXT("Box, Say, Font, Ink, Align, Upright, Leading, Rule, RuleInk, RuleLength, RuleWeight and RuleGap");
				FString Align;
				FString Rule;
				for (const int32 Child : Block.Children)
				{
					const FStatement& Each = File.Statements[Child];
					if (!Once(Each, Seen))
					{
						continue;
					}
					const FAstExpr* Expr = Each.Kind == EStatement::Property && !Each.bSet && Each.Value != INDEX_NONE ? &ExprAt(Each.Value) : nullptr;
					TArray<double> Values;
					if (Each.Kind != EStatement::Property)
					{
						Unknown(Each, *Where, Known);
					}
					else if (Each.Name == TEXT("Box"))
					{
						if (Numbers(Each, 4, 0.0, 1.0, Values) && Values[0] + Values[2] <= 1.0 + UE_KINDA_SMALL_NUMBER && Values[1] + Values[3] <= 1.0 + UE_KINDA_SMALL_NUMBER
							&& Values[2] > 0.0 && Values[3] > 0.0)
						{
							Out.Box = FVector4f(static_cast<float>(Values[0]), static_cast<float>(Values[1]), static_cast<float>(Values[2]), static_cast<float>(Values[3]));
							bBox = true;
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Box is where the text stands over the picture, x, y, width and height as fractions of it, within it, as in Box = (0.1, 0.07, 0.8, 0.19)"));
						}
					}
					else if (Each.Name == TEXT("Say"))
					{
						// A string, its lines apart at each \n; strings, a line each; or Brand, its brand's word.
						TArray<FString> Lines;
						if (Expr && Expr->Kind == EAstExpr::String)
						{
							Expr->Text.ParseIntoArray(Lines, TEXT("\n"), /*InCullEmpty=*/false);
						}
						else if (Expr && Expr->Kind == EAstExpr::Tuple)
						{
							for (const int32 Item : Expr->Children)
							{
								const FAstExpr& Line = ExprAt(Item);
								Lines.Add(Line.Kind == EAstExpr::String ? Line.Text : FString());
							}
						}
						else if (Expr && Expr->Kind == EAstExpr::Name && Expr->Text == TEXT("Brand"))
						{
							Out.bBrand = true;
							bSay = true;
							continue;
						}
						const bool bLines = !Lines.IsEmpty() && !Lines.ContainsByPredicate([](const FString& Line) { return Line.TrimStartAndEnd().IsEmpty(); });
						if (bLines)
						{
							Out.Lines = MoveTemp(Lines);
							bSay = true;
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Say is what the text writes: a string, its lines apart at each \\n, as in Say = \"Line\\nLine\"; strings, a line each; or Brand, its brand's word -- no line empty"));
						}
					}
					else if (Each.Name == TEXT("Font"))
					{
						Face(Each, Out.Font);
					}
					else if (Each.Name == TEXT("Ink"))
					{
						Out.bInk = Hex(Each, TEXT("Ink is what the text is written in, as \"#RRGGBB\", as in Ink = \"#5D5369\""), Out.Ink);
					}
					else if (Each.Name == TEXT("RuleInk"))
					{
						Out.bRuleInk = Hex(Each, TEXT("RuleInk is what the rule is drawn in, as \"#RRGGBB\", as in RuleInk = \"#C19EC9\""), Out.RuleInk);
					}
					else if (Each.Name == TEXT("Align"))
					{
						const TCHAR* const Ways[] = { TEXT("Left"), TEXT("Centre"), TEXT("Right"), TEXT("Start"), TEXT("End") };
						const int32 Way = Word(Each, Ways, TEXT("where the text's lines stand in its box"));
						Align = Way == INDEX_NONE ? FString() : FString(Ways[Way]);
					}
					else if (Each.Name == TEXT("Rule"))
					{
						const TCHAR* const Sides[] = { TEXT("None"), TEXT("Below"), TEXT("Above"), TEXT("Before"), TEXT("After") };
						const int32 Side = Word(Each, Sides, TEXT("which side of the text a rule is drawn along"));
						if (Side != INDEX_NONE)
						{
							Out.Rule = static_cast<EDreamCityTextRule>(Side);
							Rule = Sides[Side];
						}
					}
					else if (Each.Name == TEXT("Upright"))
					{
						if (Expr && Expr->Kind == EAstExpr::Bool)
						{
							Out.bUpright = Expr->bBool;
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, TEXT("Upright is true, a line a column down from the top, the columns from the right, or false"));
						}
					}
					else if (Each.Name == TEXT("Leading") || Each.Name == TEXT("RuleLength") || Each.Name == TEXT("RuleWeight") || Each.Name == TEXT("RuleGap"))
					{
						const bool bLength = Each.Name == TEXT("RuleLength");
						const double Least = Each.Name == TEXT("Leading") ? 0.5 : 0.0;
						const double Most = bLength ? 1.0 : 10.0;
						if (Expr && Expr->Kind == EAstExpr::Number && Expr->Unit == EUnit::None && Expr->Number >= Least && Expr->Number <= Most)
						{
							float& Value = Each.Name == TEXT("Leading") ? Out.Leading : bLength ? Out.RuleLength : Each.Name == TEXT("RuleWeight") ? Out.RuleWeight : Out.RuleGap;
							Value = static_cast<float>(Expr->Number);
						}
						else
						{
							Error(Codes::WrongArgument, Each.ValuePos, FString::Printf(TEXT("%s is a plain number from %g to %g: %s"), *Each.Name, Least, Most,
								Each.Name == TEXT("Leading") ? TEXT("how far one line stands from the next, in its em") : bLength ? TEXT("how long the rule is, as a fraction of the picture along it")
								: Each.Name == TEXT("RuleWeight") ? TEXT("how thick the rule is, in the text's em") : TEXT("how far from the text the rule is drawn, in its em")));
						}
					}
					else
					{
						Unknown(Each, *Where, Known);
					}
				}
				// Left and Right along a line, Start and End either way; a rule along the side its lines run by.
				if (!Align.IsEmpty())
				{
					if ((Out.bUpright && (Align == TEXT("Left") || Align == TEXT("Right"))))
					{
						Error(Codes::WrongArgument, Block.Pos, FString::Printf(TEXT("%s is upright: its lines stand Start, Centre or End down its columns, not Left or Right"), *Where));
					}
					Out.Align = Align == TEXT("Left") || Align == TEXT("Start") ? EDreamCityTextAlign::Start : Align == TEXT("Centre") ? EDreamCityTextAlign::Centre : EDreamCityTextAlign::End;
				}
				const bool bAlongRule = Out.Rule == EDreamCityTextRule::Below || Out.Rule == EDreamCityTextRule::Above;
				const bool bUprightRule = Out.Rule == EDreamCityTextRule::Before || Out.Rule == EDreamCityTextRule::After;
				if ((Out.bUpright && bAlongRule) || (!Out.bUpright && bUprightRule))
				{
					Error(Codes::WrongArgument, Block.Pos, FString::Printf(TEXT("%s draws its rule %s, but its lines run %s: Below or Above along a line, Before or After by upright columns"), *Where, *Rule,
						Out.bUpright ? TEXT("upright") : TEXT("along a line")));
				}
				if (!bBox)
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("%s stands somewhere over the picture: give it Box = (0.1, 0.07, 0.8, 0.19)"), *Where));
				}
				if (!bSay)
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("%s writes something: give it Say = \"...\" or Say = Brand"), *Where));
				}
			}
		};
	}

	FDreamCityDcgResult Compile(const FStringView Source, const FString& FileName, const FDreamCityKit* Kit)
	{
		FDreamCityDcgResult Result;
		const FLineTable Lines(Source);
		TArray<FToken> Tokens = Text::Lex(Source, Lines, TextCodeTable(), Result.Diagnostics);
		const FAstFile File = Parse(MoveTemp(Tokens), Result.Diagnostics);

		for (const FAstImport& Import : File.Imports)
		{
			Result.Imports.Add(Import.Path);
			AddDiagnostic(Result.Diagnostics, Codes::ImportNotResolved, EDreamCityDiagnosticSeverity::Warning, Import.Pos,
				FString::Printf(TEXT("imports are recorded but not resolved yet: %s"), *Import.Path));
		}

		// Meaning is checked once the text parses: a rule that failed to parse would make every use of its symbol an
		// error of its own.
		const bool bParsed = !Result.HasErrors();
		for (const FAstGrammar& Grammar : File.Grammars)
		{
			if (Result.Find(FName(Grammar.Name)))
			{
				AddDiagnostic(Result.Diagnostics, Codes::DuplicateName, EDreamCityDiagnosticSeverity::Error, Grammar.Pos,
					FString::Printf(TEXT("%s is defined twice: grammars, profiles, settle tables, brands tables, adverts tables and names tables share one set of names"), *Grammar.Name));
				continue;
			}
			FDreamCityGrammarIR& IR = Result.Grammars.AddDefaulted_GetRef();
			IR.Name = FName(Grammar.Name);
			IR.bProfile = Grammar.bProfile;
			IR.SourceFile = FileName;
			Result.GrammarPositions.Add(IR.Name, { Grammar.Pos.Line, Grammar.Pos.Column });
			if (bParsed)
			{
				FChecker Checker(File, Grammar, Kit, Lines, Result.Diagnostics);
				Checker.Run(IR);
				if (Checker.KitPos.Line > 0)
				{
					Result.KitPositions.Add(IR.Name, { Checker.KitPos.Line, Checker.KitPos.Column });
				}
			}
		}

		// A settle table is a grammar of no rules, by the same names and imports.
		for (const FAstTable& Settle : File.Settles)
		{
			if (Settle.Name.IsEmpty())
			{
				AddDiagnostic(Result.Diagnostics, Codes::MissingArgument, EDreamCityDiagnosticSeverity::Error, Settle.Pos, TEXT("a settle table has a name, as in settle NYC { ... }"));
				continue;
			}
			if (Result.Find(FName(Settle.Name)))
			{
				AddDiagnostic(Result.Diagnostics, Codes::DuplicateName, EDreamCityDiagnosticSeverity::Error, Settle.Pos,
					FString::Printf(TEXT("%s is defined twice: grammars, profiles, settle tables, brands tables, adverts tables and names tables share one set of names"), *Settle.Name));
				continue;
			}
			FDreamCityGrammarIR& IR = Result.Grammars.AddDefaulted_GetRef();
			IR.Name = FName(Settle.Name);
			IR.bSettle = true;
			IR.SourceFile = FileName;
			Result.GrammarPositions.Add(IR.Name, { Settle.Pos.Line, Settle.Pos.Column });
			if (bParsed)
			{
				FSettleChecker Checker(Settle.Statements, Result.Diagnostics);
				Checker.Run(IR.Settle);
			}
		}

		// A brands table too, by the same names.
		for (const FAstTable& Brands : File.Brands)
		{
			if (Brands.Name.IsEmpty())
			{
				AddDiagnostic(Result.Diagnostics, Codes::MissingArgument, EDreamCityDiagnosticSeverity::Error, Brands.Pos, TEXT("a brands table has a name, as in brands Town { ... }"));
				continue;
			}
			if (Result.Find(FName(Brands.Name)))
			{
				AddDiagnostic(Result.Diagnostics, Codes::DuplicateName, EDreamCityDiagnosticSeverity::Error, Brands.Pos,
					FString::Printf(TEXT("%s is defined twice: grammars, profiles, settle tables, brands tables, adverts tables and names tables share one set of names"), *Brands.Name));
				continue;
			}
			FDreamCityGrammarIR& IR = Result.Grammars.AddDefaulted_GetRef();
			IR.Name = FName(Brands.Name);
			IR.bBrands = true;
			IR.SourceFile = FileName;
			Result.GrammarPositions.Add(IR.Name, { Brands.Pos.Line, Brands.Pos.Column });
			if (bParsed)
			{
				FBrandsChecker Checker(Brands.Statements, Result.Diagnostics);
				Checker.Run(IR.Brands);
			}
		}

		// An adverts table too.
		for (const FAstTable& Adverts : File.Adverts)
		{
			if (Adverts.Name.IsEmpty())
			{
				AddDiagnostic(Result.Diagnostics, Codes::MissingArgument, EDreamCityDiagnosticSeverity::Error, Adverts.Pos, TEXT("an adverts table has a name, as in adverts TownAds { ... }"));
				continue;
			}
			if (Result.Find(FName(Adverts.Name)))
			{
				AddDiagnostic(Result.Diagnostics, Codes::DuplicateName, EDreamCityDiagnosticSeverity::Error, Adverts.Pos,
					FString::Printf(TEXT("%s is defined twice: grammars, profiles, settle tables, brands tables, adverts tables and names tables share one set of names"), *Adverts.Name));
				continue;
			}
			FDreamCityGrammarIR& IR = Result.Grammars.AddDefaulted_GetRef();
			IR.Name = FName(Adverts.Name);
			IR.bAdverts = true;
			IR.SourceFile = FileName;
			Result.GrammarPositions.Add(IR.Name, { Adverts.Pos.Line, Adverts.Pos.Column });
			if (bParsed)
			{
				FAdvertsChecker Checker(Adverts.Statements, Result.Diagnostics);
				Checker.Run(IR.Adverts);
			}
		}

		// A names table too.
		for (const FAstTable& Names : File.Names)
		{
			if (Names.Name.IsEmpty())
			{
				AddDiagnostic(Result.Diagnostics, Codes::MissingArgument, EDreamCityDiagnosticSeverity::Error, Names.Pos, TEXT("a names table has a name, as in names Harbour { ... }"));
				continue;
			}
			if (Result.Find(FName(Names.Name)))
			{
				AddDiagnostic(Result.Diagnostics, Codes::DuplicateName, EDreamCityDiagnosticSeverity::Error, Names.Pos,
					FString::Printf(TEXT("%s is defined twice: grammars, profiles, settle tables, brands tables, adverts tables and names tables share one set of names"), *Names.Name));
				continue;
			}
			FDreamCityGrammarIR& IR = Result.Grammars.AddDefaulted_GetRef();
			IR.Name = FName(Names.Name);
			IR.bNames = true;
			IR.SourceFile = FileName;
			Result.GrammarPositions.Add(IR.Name, { Names.Pos.Line, Names.Pos.Column });
			if (bParsed)
			{
				FNamesChecker Checker(Names.Statements, Result.Diagnostics);
				Checker.Run(IR.Names);
			}
		}

		// A preset is what a city says of itself, kept as written for the city that takes it to read as its own (City.md,
		// Presets). Its name is its own: a preset is only ever named by a city's Preset = Name, so a grammar or a table may be
		// called as one is, and only two presets of a name are one too many.
		for (const FAstPreset& Preset : File.Presets)
		{
			if (Preset.Name.IsEmpty())
			{
				AddDiagnostic(Result.Diagnostics, Codes::MissingArgument, EDreamCityDiagnosticSeverity::Error, Preset.Pos, TEXT("a preset has a name, as in preset Tokyo { ... }"));
				continue;
			}
			const FName Name(Preset.Name);
			if (Result.Presets.ContainsByPredicate([Name](const FDreamCityPresetSource& Each) { return Each.Name == Name; }))
			{
				AddDiagnostic(Result.Diagnostics, Codes::DuplicateName, EDreamCityDiagnosticSeverity::Error, Preset.Pos,
					FString::Printf(TEXT("preset %s is defined twice"), *Preset.Name));
				continue;
			}
			if (Preset.Statements.Top.IsEmpty() || Preset.BodyEnd < Preset.BodyBegin)
			{
				continue;
			}
			for (const int32 Child : Preset.Statements.Statements[Preset.Statements.Top[0]].Children)
			{
				const Text::FStatement& Statement = Preset.Statements.Statements[Child];
				const bool bHeld = Statement.Kind == Text::EStatement::Property || (Statement.Kind == Text::EStatement::Declaration && Statement.Keyword == TEXT("field"))
					|| (Statement.Kind == Text::EStatement::Block && (Statement.Keyword == TEXT("class") || Statement.Keyword == TEXT("surfaces") || Statement.Keyword == TEXT("kit")));
				if (!bHeld)
				{
					AddDiagnostic(Result.Diagnostics, Codes::UnknownArgument, EDreamCityDiagnosticSeverity::Error, Statement.Pos,
						TEXT("a preset holds what a city says of itself -- its properties, as in Settle = NYC;, its fields, its classes' properties, as in class Arterial { Profile = Boulevard; }, ")
						TEXT("its surfaces -- and its kits' palettes and colours, as in kit \"@dreamcity/kits/Street\" { palette Paint = { ... }; }"));
				}
			}
			FDreamCityPresetSource& Out = Result.Presets.AddDefaulted_GetRef();
			Out.Name = Name;
			Out.Text = FString(Source.Mid(Preset.BodyBegin, Preset.BodyEnd - Preset.BodyBegin));
			Out.File = FileName;
			const FSourcePos Body = Lines.At(Preset.BodyBegin);
			Out.Line = Body.Line;
			Out.Column = Body.Column;
			Result.PresetPositions.Add(Name, { Preset.Pos.Line, Preset.Pos.Column });
		}

		Result.Diagnostics.StableSort([](const FDreamCityDiagnostic& A, const FDreamCityDiagnostic& B)
		{
			return A.Line != B.Line ? A.Line < B.Line : A.Column < B.Column;
		});
		return Result;
	}
}

bool FDreamCityDcgResult::HasErrors() const
{
	for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			return true;
		}
	}
	return false;
}

const FDreamCityGrammarIR* FDreamCityDcgResult::Find(const FName Grammar) const
{
	for (const FDreamCityGrammarIR& IR : Grammars)
	{
		if (IR.Name == Grammar)
		{
			return &IR;
		}
	}
	return nullptr;
}
