// Copyright DreamMoon. All Rights Reserved.

// The .dck front end: a kit's slots -- each a mesh, the box it fills and where its origin sits in it, in the axes of the
// scope it is placed in, and the materials it is made of -- its categories, its palettes and its colours, from statements
// read by the shared parser.

#include "DreamCityDckCompiler.h"

#include "Algo/AllOf.h"
#include "Dck/DreamCityDckText.h"
#include "Text/DreamCityTextExpr.h"
#include "Text/DreamCityTextStatements.h"

namespace DreamCity::Dck
{
	namespace Codes = DreamCity::DckCodes;

	const Text::FTextCodes& TextCodeTable()
	{
		static const Text::FTextCodes Table = []
		{
			Text::FTextCodes Out;
			Out.UnknownCharacter = Codes::UnknownCharacter;
			Out.UnterminatedString = Codes::UnterminatedString;
			Out.UnterminatedComment = Codes::UnterminatedComment;
			Out.BadNumber = Codes::BadNumber;
			Out.BadEscape = Codes::BadEscape;
			Out.Expected = Codes::Expected;
			Out.UnexpectedToken = Codes::UnexpectedToken;
			Out.UnknownName = Codes::UnknownName;
			Out.UnknownArgument = Codes::UnknownArgument;
			Out.MissingArgument = Codes::MissingArgument;
			Out.WrongArgument = Codes::WrongArgument;
			Out.DuplicateArgument = Codes::DuplicateArgument;
			Out.Dimension = Codes::Dimension;
			Out.NotHere = Codes::NotHere;
			return Out;
		}();
		return Table;
	}

	namespace
	{
		using namespace DreamCity::Text;

		class FChecker final : public FExprCompiler
		{
		public:
			FChecker(const FStatementFile& InFile, const IDreamCityDckMeshes* InMeshes, TArray<FDreamCityDiagnostic>& InDiagnostics)
				: FExprCompiler(InFile, TextCodeTable(), InDiagnostics)
				, File(InFile)
				, Meshes(InMeshes)
			{
			}

			void Run(TArray<FDreamCityKit>& OutKits)
			{
				for (const int32 Index : File.Top)
				{
					const FStatement& Statement = File.Statements[Index];
					if (Statement.Kind != EStatement::Block || Statement.Keyword != TEXT("kit"))
					{
						Error(Codes::UnknownArgument, Statement.Pos, TEXT("a .dck file holds imports and kits, as in kit \"@studio/kits/Brick\" { ... }"));
						continue;
					}
					if (OutKits.ContainsByPredicate([&Statement](const FDreamCityKit& Kit) { return Kit.Name == Statement.Name; }))
					{
						Error(Codes::DuplicateName, Statement.NamePos, FString::Printf(TEXT("kit %s is declared twice"), *Statement.Name));
						continue;
					}
					CompileKit(Statement, OutKits.AddDefaulted_GetRef());
				}
				if (OutKits.IsEmpty())
				{
					Error(Codes::NoKit, FSourcePos{ 1, 1 }, TEXT("a .dck file holds at least one kit, as in kit \"@studio/kits/Brick\" { ... }"));
				}
			}

		private:
			const FStatementFile& File;
			const IDreamCityDckMeshes* Meshes;

			const FStatement& StatementAt(const int32 Index) const
			{
				return File.Statements[Index];
			}

			void NotSupported(const FSourcePos& Pos, const FString& What)
			{
				Warning(Codes::NotSupported, Pos, FString::Printf(TEXT("%s is not supported yet and is left out"), *What));
			}

			/** A value made of numbers alone, in the dimension wanted. */
			bool ReadFixed(const int32 AstIndex, const EDim Want, const TCHAR* What, double& OutValue)
			{
				if (AstIndex == INDEX_NONE)
				{
					return false;
				}
				TArray<FDreamCityExprNode> Scratch;
				ExprOut = &Scratch;
				FAllowed Fixed;
				Fixed.Where = TEXT("in a kit, which takes numbers only");
				const int32 Errors = Diagnostics.Num();
				const int32 Node = CompileAs(AstIndex, Fixed, Want, What);
				const bool bFolded = Node != INDEX_NONE && FoldConstant(Node, OutValue);
				if (Node != INDEX_NONE && !bFolded)
				{
					Error(Codes::NotHere, ExprAt(AstIndex).Pos, FString::Printf(TEXT("%s is a fixed value, made of numbers alone"), What));
				}
				ExprOut = nullptr;
				return bFolded && Diagnostics.Num() == Errors;
			}

			/** The value's bare word; empty if it is something else. */
			FString WordOf(const FStatement& Statement) const
			{
				if (!Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) && ExprAt(Statement.Value).Kind == EAstExpr::Name)
				{
					return ExprAt(Statement.Value).Text;
				}
				return FString();
			}

			/** X, Y, Z, -X, -Y or -Z, as a unit vector; zero, reported, otherwise. */
			FVector ReadAxis(const FStatement& Statement)
			{
				const FAstExpr* Expr = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				double Sign = 1.0;
				if (Expr && Expr->Kind == EAstExpr::Unary && Expr->Text == TEXT("-"))
				{
					Sign = -1.0;
					Expr = &ExprAt(Expr->Children[0]);
				}
				if (Expr && Expr->Kind == EAstExpr::Name)
				{
					if (Expr->Text == TEXT("X"))
					{
						return FVector(Sign, 0, 0);
					}
					if (Expr->Text == TEXT("Y"))
					{
						return FVector(0, Sign, 0);
					}
					if (Expr->Text == TEXT("Z"))
					{
						return FVector(0, 0, Sign);
					}
				}
				Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is one of the mesh's axes: X, Y, Z, -X, -Y or -Z"), *Statement.Name));
				return FVector::ZeroVector;
			}

			/** true or false. */
			bool ReadFlag(const FStatement& Statement, bool& OutValue)
			{
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				if (Value && Value->Kind == EAstExpr::Bool)
				{
					OutValue = Value->bBool;
					return true;
				}
				Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("%s is true or false"), *Statement.Name));
				return false;
			}

			/** Tags = "window" or Tags = ("window", "glass"): words, as strings or bare. */
			void ReadTags(const FStatement& Statement, FDreamCityKitSlot& Slot)
			{
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				const TArray<int32> Parts = !Value ? TArray<int32>() : Value->Kind == EAstExpr::Tuple ? Value->Children : TArray<int32>{ Statement.Value };
				bool bWords = !Parts.IsEmpty();
				for (const int32 Part : Parts)
				{
					const FAstExpr& Each = ExprAt(Part);
					bWords &= (Each.Kind == EAstExpr::String || Each.Kind == EAstExpr::Name) && !Each.Text.IsEmpty();
				}
				if (!bWords)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Tags is a word or a list of them, as in (\"window\", \"glass\")"));
					return;
				}
				for (const int32 Part : Parts)
				{
					Slot.Tags.AddUnique(ExprAt(Part).Text);
				}
			}

			void CompileKit(const FStatement& Block, FDreamCityKit& Kit)
			{
				Kit.Name = Block.Name;
				if (Block.Name.IsEmpty())
				{
					Error(Codes::MissingArgument, Block.Pos, TEXT("a kit is named by its package, as in kit \"@studio/kits/Brick\" { ... }"));
				}
				else if (!Block.bQuotedName)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("a kit is named by its package, a string: kit \"@studio/kits/%s\""), *Block.Name));
				}
				if (Block.Call != INDEX_NONE)
				{
					for (const FAstArg& Arg : Tree.Calls[Block.Call].Args)
					{
						NotSupported(Arg.Pos, FString::Printf(TEXT("the kit's %s"), Arg.Name.IsEmpty() ? TEXT("argument") : *Arg.Name));
					}
				}
				// Palettes and colours first, then slots: slots name palettes, categories name slots.
				for (const int32 Child : Block.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EStatement::Declaration && Statement.Keyword == TEXT("palette"))
					{
						CompilePalette(Statement, Kit);
					}
					else if (Statement.Kind == EStatement::Declaration && Statement.Keyword == TEXT("color"))
					{
						CompileColor(Statement, Kit);
					}
				}
				for (const int32 Child : Block.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EStatement::Block && !IsPack(Statement))
					{
						if (Kit.FindSlot(FName(Statement.Keyword)) != INDEX_NONE)
						{
							Error(Codes::DuplicateName, Statement.Pos, FString::Printf(TEXT("slot %s is declared twice"), *Statement.Keyword));
							continue;
						}
						if (!Statement.Name.IsEmpty() || Statement.Call != INDEX_NONE)
						{
							Error(Codes::WrongArgument, Statement.NamePos, FString::Printf(TEXT("slot %s takes its values in braces, as in %s { Mesh = \"...\"; }"), *Statement.Keyword, *Statement.Keyword));
						}
						FDreamCityKitSlot Slot;
						CompileSlot(Statement, Kit, Slot);
						Kit.Slots.Add(MoveTemp(Slot));
					}
				}
				// Packs after the slots they place, before the categories that may pick them.
				for (const int32 Child : Block.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					if (IsPack(Statement))
					{
						CompilePack(Statement, Kit);
					}
				}
				for (const int32 Child : Block.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EStatement::Declaration && Statement.Keyword == TEXT("category"))
					{
						CompileCategory(Statement, Kit);
					}
					else if (Statement.Kind != EStatement::Block && !(Statement.Kind == EStatement::Declaration && (Statement.Keyword == TEXT("palette") || Statement.Keyword == TEXT("color"))))
					{
						Error(Codes::UnknownArgument, Statement.Pos, TEXT("a kit holds slots, as in Wall { Mesh = \"...\"; }, packs, as in pack CafeSet { place Table { At = (0, 0, 0); } }, categories, as in category Window = { A, B };, palettes, as in palette Plaster = { \"/Game/Kit/MI_White\", \"/Game/Kit/MI_Cream\" };, and colours, as in color Rust = \"#B7552A\";"));
					}
				}
			}

			/** What a surface tiled with the piece is drawn in, for a game: a material's path or one of the kit's palettes. */
			void ReadFlat(const FStatement& Statement, const FDreamCityKit& Kit, const FName SlotName, FString& OutFlat)
			{
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				if (Value && Value->Kind == EAstExpr::String && Value->Text.StartsWith(TEXT("/")))
				{
					OutFlat = Value->Text;
					if (Meshes && !Meshes->MaterialExists(OutFlat))
					{
						Error(Codes::MaterialNotFound, Statement.ValuePos, FString::Printf(TEXT("slot %s's Flat material %s is not there"), *SlotName.ToString(), *OutFlat));
					}
				}
				else if (Value && Value->Kind == EAstExpr::Name)
				{
					OutFlat = Value->Text;
					if (Kit.FindPalette(FName(OutFlat)) == INDEX_NONE)
					{
						Error(Codes::UnknownName, Statement.ValuePos, FString::Printf(TEXT("the kit has no palette %s"), *OutFlat));
					}
				}
				else
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Flat is the material a surface tiled with the piece is drawn in, its path or one of the kit's palettes, as in \"/Game/Kit/MI_RoofTiles\""));
				}
			}

			/**
			 * Autumn { Mesh = "..."; Materials = (...); Flat = ...; }: how the slot is drawn in one of the city's seasons -- another
			 * mesh, other materials, another Flat -- and nothing that places the piece, so a city dressed for another season lays
			 * every piece where it lay (DCK2008 for what would).
			 */
			void CompileSeason(const FStatement& Block, const FDreamCityKit& Kit, FDreamCityKitSlot& Slot)
			{
				const FName Season(Block.Keyword);
				if (Slot.Seasons.ContainsByPredicate([Season](const FDreamCityKitSeason& Each) { return Each.Season == Season; }))
				{
					Error(Codes::DuplicateName, Block.Pos, FString::Printf(TEXT("slot %s says how it is drawn in %s twice"), *Slot.Name.ToString(), *Block.Keyword));
					return;
				}
				if (!Block.Name.IsEmpty() || Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("a season takes its values in braces, as in %s { Material = \"...\"; }"), *Block.Keyword));
				}
				FDreamCityKitSeason& Variant = Slot.Seasons.AddDefaulted_GetRef();
				Variant.Season = Season;
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					if (Statement.Kind != EStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("a season of slot %s holds Mesh, Materials and Flat"), *Slot.Name.ToString()));
						continue;
					}
					const FString& Name = Statement.Name;
					bool bAlready = false;
					Given.Add(Name == TEXT("Material") ? FString(TEXT("Materials")) : Name, &bAlready);
					if (bAlready)
					{
						Error(Codes::DuplicateArgument, Statement.NamePos, FString::Printf(TEXT("%s is given twice"), *Name));
						continue;
					}
					if (Name == TEXT("Mesh"))
					{
						if (Statement.bSet || !Tree.Exprs.IsValidIndex(Statement.Value) || ExprAt(Statement.Value).Kind != EAstExpr::String)
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Mesh is the mesh asset's path, a string"));
							continue;
						}
						Variant.Mesh = ExprAt(Statement.Value).Text;
						FBox Bounds(ForceInit);
						if (Meshes && !Meshes->Bounds(Variant.Mesh, Bounds))
						{
							Error(Codes::MeshNotFound, Statement.ValuePos, FString::Printf(TEXT("slot %s's %s mesh %s is not there"), *Slot.Name.ToString(), *Block.Keyword, *Variant.Mesh));
						}
					}
					else if (Name == TEXT("Material") || Name == TEXT("Materials"))
					{
						FDreamCityKitSlot Read;
						Read.Name = Slot.Name;
						ReadMaterials(Statement, Kit, Read);
						Variant.Materials = MoveTemp(Read.Materials);
						Variant.bMaterials = true;
					}
					else if (Name == TEXT("Flat"))
					{
						ReadFlat(Statement, Kit, Slot.Name, Variant.Flat);
					}
					else if (Name == TEXT("Size") || Name == TEXT("Pivot") || Name == TEXT("Forward") || Name == TEXT("Up") || Name == TEXT("Flip") || Name == TEXT("Scalable")
						|| Name == TEXT("Tileable") || Name == TEXT("Mirrorable") || Name == TEXT("Decal") || Name == TEXT("Tags"))
					{
						Error(Codes::SeasonPlaces, Statement.NamePos, FString::Printf(TEXT("a season changes how slot %s is drawn, not where it stands or what it is: %s is the slot's alone"), *Slot.Name.ToString(), *Name));
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a season of slot %s has no %s; it takes Mesh, Materials and Flat"), *Slot.Name.ToString(), *Name));
					}
				}
			}

			/** pack Name { ... }: a block that is no slot named pack. */
			static bool IsPack(const FStatement& Statement)
			{
				return Statement.Kind == EStatement::Block && Statement.Keyword == TEXT("pack") && !Statement.Name.IsEmpty();
			}

			/**
			 * A pack: its Tags, and its pieces, each `place Slot { At; Rotation; Scale; }` or `place "/path/to/Mesh" { ... }`,
			 * a slot of the kit -- not a pack -- or a mesh by its path; one slot as often as it stands in it. Its box is its
			 * pieces' boxes taken together, as each stands in it; its pivot where its own origin is from that box's minimum
			 * corner.
			 */
			void CompilePack(const FStatement& Block, FDreamCityKit& Kit)
			{
				const FName Name(Block.Name);
				if (Kit.FindSlot(Name) != INDEX_NONE)
				{
					Error(Codes::DuplicateName, Block.NamePos, FString::Printf(TEXT("pack %s is named as another slot or pack of the kit is"), *Block.Name));
					return;
				}
				if (Block.Call != INDEX_NONE)
				{
					Error(Codes::WrongArgument, Block.NamePos, FString::Printf(TEXT("pack %s takes its pieces in braces, as in pack %s { place Table { At = (0, 0, 0); } }"), *Block.Name, *Block.Name));
				}
				FDreamCityKitSlot Pack;
				Pack.Name = Name;
				FBox Box(ForceInit);
				bool bTags = false;
				for (const int32 Child : Block.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Tags"))
					{
						if (bTags)
						{
							Error(Codes::DuplicateArgument, Statement.NamePos, TEXT("Tags is given twice"));
							continue;
						}
						bTags = true;
						ReadTags(Statement, Pack);
						continue;
					}
					if (Statement.Kind != EStatement::Block || Statement.Keyword != TEXT("place"))
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("pack %s holds Tags and its pieces, as in place Chair { At = (60cm, 0, 0); Rotation = (0, 180deg, 0); }"), *Block.Name));
						continue;
					}
					FDreamCityKitPackMember Member;
					if (!CompileMember(Statement, Kit, Member))
					{
						continue;
					}
					// Its box as it stands in the pack: its slot's, or its mesh's bounds; a mesh none can measure is a point.
					FBox Own(ForceInit);
					if (!Member.Slot.IsNone())
					{
						const FDreamCityKitSlot& Slot = Kit.Slots[Kit.FindSlot(Member.Slot)];
						Own = FBox(-Slot.Pivot, Slot.Size - Slot.Pivot);
					}
					else if (!(Meshes && Meshes->Bounds(Member.Mesh, Own)))
					{
						Own = FBox(FVector::ZeroVector, FVector::ZeroVector);
					}
					Box += Own.TransformBy(Member.Transform());
					Pack.Members.Add(MoveTemp(Member));
				}
				if (Pack.Members.IsEmpty())
				{
					Error(Codes::MissingArgument, Block.Pos, FString::Printf(TEXT("pack %s places no piece: give it some, as in place Chair { At = (60cm, 0, 0); }"), *Block.Name));
					return;
				}
				Pack.Size = Box.GetSize();
				Pack.Pivot = -Box.Min;
				Kit.Slots.Add(MoveTemp(Pack));
			}

			/** One piece of a pack, place Slot { At = (x, y, z); Rotation = (pitch, yaw, roll); Scale = s or (x, y, z); }; false,
			 *  said, where it is none. */
			bool CompileMember(const FStatement& Place, const FDreamCityKit& Kit, FDreamCityKitPackMember& Member)
			{
				if (Place.Name.IsEmpty())
				{
					Error(Codes::MissingArgument, Place.Pos, TEXT("place names the slot it lays, or a mesh's path, as in place Chair { At = (60cm, 0, 0); }"));
					return false;
				}
				if (Place.bQuotedName)
				{
					if (!Place.Name.StartsWith(TEXT("/")))
					{
						Error(Codes::WrongArgument, Place.NamePos, FString::Printf(TEXT("place \"%s\": a mesh is placed by its path, as in place \"/Game/Props/SM_Menu\""), *Place.Name));
						return false;
					}
					Member.Mesh = Place.Name;
					if (Meshes)
					{
						FBox Ignored;
						if (!Meshes->Bounds(Member.Mesh, Ignored))
						{
							Error(Codes::MeshNotFound, Place.NamePos, FString::Printf(TEXT("mesh %s is not there"), *Member.Mesh));
						}
					}
				}
				else
				{
					const int32 Slot = Kit.FindSlot(FName(Place.Name));
					if (Slot == INDEX_NONE)
					{
						Error(Codes::UnknownName, Place.NamePos, FString::Printf(TEXT("the kit has no slot %s to place"), *Place.Name));
						return false;
					}
					if (Kit.Slots[Slot].IsPack())
					{
						Error(Codes::WrongArgument, Place.NamePos, FString::Printf(TEXT("%s is a pack; a pack places slots and meshes, not packs"), *Place.Name));
						return false;
					}
					Member.Slot = FName(Place.Name);
				}
				TSet<FString> Given;
				for (const int32 Child : Place.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					bool bAlready = false;
					if (Statement.Kind == EStatement::Property)
					{
						Given.Add(Statement.Name, &bAlready);
					}
					if (bAlready)
					{
						Error(Codes::DuplicateArgument, Statement.NamePos, FString::Printf(TEXT("%s is given twice"), *Statement.Name));
						continue;
					}
					if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("At"))
					{
						ReadThree(Statement, EDim::Length, TEXT("At is where the piece stands in the pack, three lengths, as in At = (60cm, 0, 0)"), Member.At);
					}
					else if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Rotation"))
					{
						FVector Angles = FVector::ZeroVector;
						if (ReadThree(Statement, EDim::Angle, TEXT("Rotation is how the piece is turned, three angles -- pitch, yaw, roll -- as in Rotation = (0, 90deg, 0)"), Angles))
						{
							Member.Rotation = FRotator(Angles.X, Angles.Y, Angles.Z);
						}
					}
					else if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Scale"))
					{
						const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
						double Uniform = 1.0;
						if (Value && Value->Kind != EAstExpr::Tuple)
						{
							if (ReadFixed(Statement.Value, EDim::Scalar, TEXT("Scale"), Uniform))
							{
								Member.Scale = FVector(Uniform);
							}
						}
						else
						{
							ReadThree(Statement, EDim::Scalar, TEXT("Scale is a factor, or three, as in Scale = 0.8 or Scale = (1, 1, 1.2)"), Member.Scale);
						}
					}
					else if (Statement.Kind == EStatement::Property && Statement.Name == TEXT("Shown"))
					{
						// In the order EDreamCityShown has them.
						const FString Word = WordOf(Statement);
						const int32 When = Word == TEXT("Always") ? 0 : Word == TEXT("Day") ? 1 : Word == TEXT("Night") ? 2 : INDEX_NONE;
						if (When == INDEX_NONE)
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Shown is when the piece is drawn: Day, Night or Always"));
						}
						else
						{
							Member.Shown = static_cast<EDreamCityShown>(When);
						}
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.Pos, TEXT("a piece of a pack takes At, Rotation, Scale and Shown"));
					}
				}
				return true;
			}

			/** (x, y, z) of fixed values of one measure into Out; false, said with Usage, where it is not one. */
			bool ReadThree(const FStatement& Statement, const EDim Want, const TCHAR* Usage, FVector& Out)
			{
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				if (!Value || Value->Kind != EAstExpr::Tuple || Value->Children.Num() != 3)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, Usage);
					return false;
				}
				FVector Read = FVector::ZeroVector;
				bool bAll = true;
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					bAll &= ReadFixed(Value->Children[Axis], Want, *Statement.Name, Read[Axis]);
				}
				if (bAll)
				{
					Out = Read;
				}
				return bAll;
			}

			void CompileSlot(const FStatement& Block, const FDreamCityKit& Kit, FDreamCityKitSlot& Slot)
			{
				Slot.Name = FName(Block.Keyword);
				const FStatement* SizeOf = nullptr;
				const FStatement* PivotOf = nullptr;
				const FStatement* MaterialsOf = nullptr;
				FVector Forward(1, 0, 0);
				FVector Up(0, 0, 1);
				bool bFlip = false;
				FSourcePos AxesPos = Block.Pos;
				TSet<FString> Given;
				for (const int32 Child : Block.Children)
				{
					const FStatement& Statement = StatementAt(Child);
					if (Statement.Kind == EStatement::Block && DreamCity::Seasons::IsSeason(Statement.Keyword))
					{
						CompileSeason(Statement, Kit, Slot);
						continue;
					}
					if (Statement.Kind != EStatement::Property)
					{
						Error(Codes::UnknownArgument, Statement.Pos, FString::Printf(TEXT("slot %s holds Mesh, Size, Pivot, Forward, Flip, Up, Materials, Flat, Scalable, Tileable, Mirrorable, Decal and Tags, and how it is drawn in a season, as in Autumn { Material = \"...\"; }"), *Block.Keyword));
						continue;
					}
					bool bAlready = false;
					Given.Add(Statement.Name, &bAlready);
					if (bAlready)
					{
						Error(Codes::DuplicateArgument, Statement.NamePos, FString::Printf(TEXT("%s is given twice"), *Statement.Name));
						continue;
					}
					const FString& Name = Statement.Name;
					if (Name == TEXT("Mesh"))
					{
						if (Statement.bSet || !Tree.Exprs.IsValidIndex(Statement.Value) || ExprAt(Statement.Value).Kind != EAstExpr::String)
						{
							Error(Codes::WrongArgument, Statement.ValuePos, TEXT("Mesh is the mesh asset's path, a string"));
							continue;
						}
						Slot.Mesh = ExprAt(Statement.Value).Text;
					}
					else if (Name == TEXT("Size"))
					{
						SizeOf = &Statement;
					}
					else if (Name == TEXT("Pivot"))
					{
						PivotOf = &Statement;
					}
					else if (Name == TEXT("Forward"))
					{
						Forward = ReadAxis(Statement);
						AxesPos = Statement.ValuePos;
					}
					else if (Name == TEXT("Up"))
					{
						Up = ReadAxis(Statement);
						AxesPos = Statement.ValuePos;
					}
					else if (Name == TEXT("Material") || Name == TEXT("Materials"))
					{
						if (MaterialsOf)
						{
							Error(Codes::DuplicateArgument, Statement.NamePos, TEXT("Material and Materials are given both; Material is the first of Materials"));
							continue;
						}
						MaterialsOf = &Statement;
					}
					else if (Name == TEXT("Flat"))
					{
						ReadFlat(Statement, Kit, Slot.Name, Slot.Flat);
					}
					else if (Name == TEXT("Scalable") || Name == TEXT("Tileable") || Name == TEXT("Mirrorable") || Name == TEXT("Flip") || Name == TEXT("Decal"))
					{
						bool bValue = false;
						if (ReadFlag(Statement, bValue))
						{
							(Name == TEXT("Scalable") ? Slot.bScalable : Name == TEXT("Tileable") ? Slot.bTileable : Name == TEXT("Mirrorable") ? Slot.bMirrorable
								: Name == TEXT("Decal") ? Slot.bDecal : bFlip) = bValue;
						}
					}
					else if (Name == TEXT("Tags"))
					{
						ReadTags(Statement, Slot);
					}
					else
					{
						Error(Codes::UnknownArgument, Statement.NamePos, FString::Printf(TEXT("a slot has no %s; it takes Mesh, Size, Pivot, Forward, Flip, Up, Materials, Flat, Scalable, Tileable, Mirrorable, Decal and Tags"), *Name));
					}
				}
				// Flip turns the mesh's Forward the other way, as writing the opposite axis does, whichever of the two comes first.
				if (bFlip)
				{
					Forward = -Forward;
				}
				if (MaterialsOf)
				{
					ReadMaterials(*MaterialsOf, Kit, Slot);
				}
				// A decal is tagged so too, for whatever reads what the pieces are by their tags.
				if (Slot.bDecal)
				{
					Slot.Tags.AddUnique(DreamCity::Kit::DecalTag);
				}

				// The mesh's axes to the scope's: X runs along Forward, Y up Up, Z out of the face, Forward x Up.
				if (Forward.IsZero() || Up.IsZero())
				{
					return;
				}
				if (FMath::Abs(FVector::DotProduct(Forward, Up)) > 0.5)
				{
					Error(Codes::WrongArgument, AxesPos, FString::Printf(TEXT("slot %s's Forward and Up are the same axis"), *Block.Keyword));
					return;
				}
				const FVector Out = FVector::CrossProduct(Forward, Up);
				Slot.MeshRotation = FQuat(FMatrix(FVector(Forward.X, Up.X, Out.X), FVector(Forward.Y, Up.Y, Out.Y), FVector(Forward.Z, Up.Z, Out.Z), FVector::ZeroVector));

				// What the mesh's bounds say, in the scope's axes.
				FBox Box(ForceInit);
				bool bBounds = false;
				if (!Slot.Mesh.IsEmpty() && Meshes)
				{
					FBox MeshBounds(ForceInit);
					if (Meshes->Bounds(Slot.Mesh, MeshBounds))
					{
						for (int32 Corner = 0; Corner < 8; ++Corner)
						{
							const FVector Point((Corner & 1) ? MeshBounds.Max.X : MeshBounds.Min.X, (Corner & 2) ? MeshBounds.Max.Y : MeshBounds.Min.Y, (Corner & 4) ? MeshBounds.Max.Z : MeshBounds.Min.Z);
							Box += Slot.MeshRotation.RotateVector(Point);
						}
						bBounds = true;
					}
					else
					{
						Error(Codes::MeshNotFound, Block.Pos, FString::Printf(TEXT("slot %s's mesh %s is not there"), *Block.Keyword, *Slot.Mesh));
					}
				}
				const auto NeedBounds = [this, &Block, bBounds, &Slot](const FStatement& Statement)
				{
					if (!bBounds)
					{
						Error(Codes::NoBounds, Statement.ValuePos, Slot.Mesh.IsEmpty()
							? FString::Printf(TEXT("slot %s has no mesh to measure %s from"), *Block.Keyword, *Statement.Name)
							: FString::Printf(TEXT("%s = auto measures the mesh, and nothing can be read here: compile in the editor, or give %s"), *Statement.Name, *Statement.Name));
					}
					return bBounds;
				};

				// Size: auto, a length along X, (x, y) or (x, y, z); what is not given comes from the bounds.
				Slot.Size = bBounds ? Box.GetSize() : FVector::ZeroVector;
				if (SizeOf)
				{
					if (WordOf(*SizeOf) == TEXT("auto"))
					{
						NeedBounds(*SizeOf);
					}
					else if (!SizeOf->bSet && Tree.Exprs.IsValidIndex(SizeOf->Value))
					{
						const FAstExpr& Value = ExprAt(SizeOf->Value);
						const TArray<int32> Parts = Value.Kind == EAstExpr::Tuple ? Value.Children : TArray<int32>{ SizeOf->Value };
						if (Parts.Num() > 3)
						{
							Error(Codes::WrongArgument, SizeOf->ValuePos, TEXT("Size is auto, a length, (x, y) or (x, y, z)"));
						}
						for (int32 Axis = 0; Axis < FMath::Min(Parts.Num(), 3); ++Axis)
						{
							double Length = 0;
							if (ReadFixed(Parts[Axis], EDim::Length, TEXT("Size"), Length))
							{
								Slot.Size[Axis] = Length;
							}
						}
					}
					else
					{
						Error(Codes::WrongArgument, SizeOf->ValuePos, TEXT("Size is auto, a length, (x, y) or (x, y, z)"));
					}
				}

				// Pivot: auto or (x, y, z), where the mesh's origin sits from the box's minimum corner; the bounds say it
				// when not given.
				Slot.Pivot = bBounds ? -Box.Min : FVector::ZeroVector;
				if (PivotOf)
				{
					if (WordOf(*PivotOf) == TEXT("auto"))
					{
						NeedBounds(*PivotOf);
					}
					else
					{
						const FAstExpr* Value = !PivotOf->bSet && Tree.Exprs.IsValidIndex(PivotOf->Value) ? &ExprAt(PivotOf->Value) : nullptr;
						if (!Value || Value->Kind != EAstExpr::Tuple || Value->Children.Num() != 3)
						{
							Error(Codes::WrongArgument, PivotOf->ValuePos, TEXT("Pivot is auto or (x, y, z)"));
						}
						else
						{
							for (int32 Axis = 0; Axis < 3; ++Axis)
							{
								ReadFixed(Value->Children[Axis], EDim::Length, TEXT("Pivot"), Slot.Pivot[Axis]);
							}
						}
					}
				}

				// How the mesh's texture lies across its top, for what of it a game draws flat.
				if (bBounds)
				{
					Slot.bTopTexture = Meshes->TopTexture(Slot.Mesh, Slot.MeshRotation, Slot.Pivot, Slot.TopU, Slot.TopV, Slot.TopOrigin);
				}
			}

			/** Material = one material; Materials = one per material slot of the mesh, in order. Each is a path, a palette
			 *  of the kit, or "" to keep the mesh's own. */
			void ReadMaterials(const FStatement& Statement, const FDreamCityKit& Kit, FDreamCityKitSlot& Slot)
			{
				const bool bOne = Statement.Name == TEXT("Material");
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				if (!Value || (bOne && Value->Kind == EAstExpr::Tuple))
				{
					Error(Codes::WrongArgument, Statement.ValuePos, bOne
						? TEXT("Material is a material's path or a palette's name; Materials gives one per material slot, as in (\"/Game/Kit/MI_Frame\", Glass)")
						: TEXT("Materials is one per material slot of the mesh, as in (\"/Game/Kit/MI_Frame\", Glass, \"\")"));
					return;
				}
				const TArray<int32> Parts = Value->Kind == EAstExpr::Tuple ? Value->Children : TArray<int32>{ Statement.Value };
				for (const int32 Part : Parts)
				{
					const FAstExpr& Each = ExprAt(Part);
					FString Material;
					if (Each.Kind == EAstExpr::String && (Each.Text.IsEmpty() || Each.Text.StartsWith(TEXT("/"))))
					{
						Material = Each.Text;
						if (!Material.IsEmpty() && Meshes && !Meshes->MaterialExists(Material))
						{
							Error(Codes::MaterialNotFound, Each.Pos, FString::Printf(TEXT("slot %s's material %s is not there"), *Slot.Name.ToString(), *Material));
						}
					}
					else if (Each.Kind == EAstExpr::Name)
					{
						Material = Each.Text;
						if (Kit.FindPalette(FName(Material)) == INDEX_NONE)
						{
							Error(Codes::UnknownName, Each.Pos, FString::Printf(TEXT("the kit has no palette %s"), *Material));
						}
					}
					else
					{
						Error(Codes::WrongArgument, Each.Pos, TEXT("a material is its path, as in \"/Game/Kit/MI_Brick\", a palette's name, or \"\" to keep the mesh's own"));
					}
					// Every entry keeps its place, so the ones after stay on their material slots.
					Slot.Materials.Add(Material);
				}
			}

			void CompilePalette(const FStatement& Statement, FDreamCityKit& Kit)
			{
				if (Kit.FindPalette(FName(Statement.Name)) != INDEX_NONE)
				{
					Error(Codes::DuplicateName, Statement.NamePos, FString::Printf(TEXT("palette %s is declared twice"), *Statement.Name));
					return;
				}
				if (!Statement.bSet || Statement.Items.IsEmpty())
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a palette is a set of materials, as in { \"/Game/Kit/MI_White\": 2, \"/Game/Kit/MI_Cream\" }"));
					return;
				}
				FDreamCityKitPalette& Palette = Kit.Palettes.AddDefaulted_GetRef();
				Palette.Name = FName(Statement.Name);
				for (const FSetItem& Item : Statement.Items)
				{
					if (!Item.bQuoted || !Item.Name.StartsWith(TEXT("/")))
					{
						Error(Codes::WrongArgument, Item.Pos, FString::Printf(TEXT("a palette holds materials' paths, strings, as in \"/Game/Kit/%s\""), *Item.Name));
						continue;
					}
					if (Meshes && !Meshes->MaterialExists(Item.Name))
					{
						Error(Codes::MaterialNotFound, Item.Pos, FString::Printf(TEXT("palette %s's material %s is not there"), *Statement.Name, *Item.Name));
						continue;
					}
					double Weight = 1.0;
					if (Item.Value != INDEX_NONE && (!ReadFixed(Item.Value, EDim::Scalar, TEXT("a weight"), Weight) || Weight <= 0))
					{
						if (Weight <= 0)
						{
							Error(Codes::WrongArgument, ExprAt(Item.Value).Pos, TEXT("a weight is more than 0"));
						}
						continue;
					}
					Palette.Materials.Add(Item.Name);
					Palette.Weights.Add(Weight);
				}
			}

			/** color Name = "#RRGGBB";, sRGB as a colour picker writes it, kept linear. */
			void CompileColor(const FStatement& Statement, FDreamCityKit& Kit)
			{
				if (Kit.FindColor(FName(Statement.Name)) != INDEX_NONE)
				{
					Error(Codes::DuplicateName, Statement.NamePos, FString::Printf(TEXT("color %s is declared twice"), *Statement.Name));
					return;
				}
				const FAstExpr* Value = !Statement.bSet && Tree.Exprs.IsValidIndex(Statement.Value) ? &ExprAt(Statement.Value) : nullptr;
				const FString Hex = Value && Value->Kind == EAstExpr::String ? Value->Text : FString();
				const bool bHex = Hex.Len() == 7 && Hex[0] == TEXT('#')
					&& Algo::AllOf(FStringView(Hex).RightChop(1), [](const TCHAR Digit) { return FChar::IsHexDigit(Digit); });
				if (!bHex)
				{
					Error(Codes::WrongArgument, Statement.ValuePos, FString::Printf(TEXT("a colour is written \"#RRGGBB\", as in color %s = \"#B7552A\";"), *Statement.Name));
					return;
				}
				FDreamCityKitColor& Color = Kit.Colors.AddDefaulted_GetRef();
				Color.Name = FName(Statement.Name);
				Color.Color = FLinearColor(FColor::FromHex(Hex));
			}

			void CompileCategory(const FStatement& Statement, FDreamCityKit& Kit)
			{
				if (Kit.FindCategory(FName(Statement.Name)) != INDEX_NONE || Kit.FindSlot(FName(Statement.Name)) != INDEX_NONE)
				{
					Error(Codes::DuplicateName, Statement.NamePos, FString::Printf(TEXT("%s is already a slot or a category of the kit"), *Statement.Name));
					return;
				}
				if (!Statement.bSet || Statement.Items.IsEmpty())
				{
					Error(Codes::WrongArgument, Statement.ValuePos, TEXT("a category is a set of slots, as in { KoshiWindow: 2, ShojiPanel }"));
					return;
				}
				FDreamCityKitCategory& Category = Kit.Categories.AddDefaulted_GetRef();
				Category.Name = FName(Statement.Name);
				for (const FSetItem& Item : Statement.Items)
				{
					if (Item.bQuoted || Kit.FindSlot(FName(Item.Name)) == INDEX_NONE)
					{
						Error(Codes::UnknownName, Item.Pos, FString::Printf(TEXT("the kit has no slot %s"), *Item.Name));
						continue;
					}
					double Weight = 1.0;
					if (Item.Value != INDEX_NONE && (!ReadFixed(Item.Value, EDim::Scalar, TEXT("a weight"), Weight) || Weight <= 0))
					{
						if (Weight <= 0)
						{
							Error(Codes::WrongArgument, ExprAt(Item.Value).Pos, TEXT("a weight is more than 0"));
						}
						continue;
					}
					Category.Slots.Add(FName(Item.Name));
					Category.Weights.Add(Weight);
				}
			}

			// -------------------------------------------------------------- expressions: numbers only

			virtual int32 CompileName(const FAstExpr& Expr, const FAllowed& Allowed, EDim& Dim) override
			{
				Error(Codes::UnknownName, Expr.Pos, FString::Printf(TEXT("unknown name %s"), *Expr.Text));
				return INDEX_NONE;
			}

			virtual const TCHAR* MemberRoots() const override
			{
				return TEXT("no names in a kit");
			}

			virtual int32 CompileMember(const TConstArrayView<FString> Parts, const FSourcePos& Pos, const FAllowed& Allowed, EDim& Dim) override
			{
				Error(Codes::UnknownName, Pos, FString::Printf(TEXT("%s: a kit takes numbers only"), *FString::Join(Parts, TEXT("."))));
				return INDEX_NONE;
			}

			virtual int32 CompileOtherCall(const FAstCall& Call, const FAllowed& Allowed, EDim& Dim) override
			{
				Error(Codes::UnknownName, Call.Pos, FString::Printf(TEXT("unknown function %s()"), *Call.Name));
				return INDEX_NONE;
			}
		};
	}

	FDreamCityDckResult Compile(const FStringView Source, const IDreamCityDckMeshes* Meshes)
	{
		FDreamCityDckResult Result;
		const FLineTable Lines(Source);
		TArray<FToken> Tokens = Lex(Source, Lines, TextCodeTable(), Result.Diagnostics);
		const FStatementFile File = ParseStatements(MoveTemp(Tokens), TextCodeTable(), Result.Diagnostics);
		for (const FStatementImport& Import : File.Imports)
		{
			AddDiagnostic(Result.Diagnostics, Codes::ImportNotResolved, EDreamCityDiagnosticSeverity::Warning, Import.Pos,
				FString::Printf(TEXT("a kit imports nothing yet: %s is left out"), *Import.Path));
		}
		if (!Result.HasErrors())
		{
			FChecker Checker(File, Meshes, Result.Diagnostics);
			Checker.Run(Result.Kits);
		}
		Result.Diagnostics.StableSort([](const FDreamCityDiagnostic& A, const FDreamCityDiagnostic& B)
		{
			return A.Line != B.Line ? A.Line < B.Line : A.Column < B.Column;
		});
		return Result;
	}
}

bool FDreamCityDckResult::HasErrors() const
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

const FDreamCityKit* FDreamCityDckResult::Find(const FStringView Kit) const
{
	return Kits.FindByPredicate([Kit](const FDreamCityKit& Candidate) { return Candidate.Name == Kit; });
}
