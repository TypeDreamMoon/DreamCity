// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/DreamCityPointDrawing.h"

#include "DreamCityKit.h"
#include "SceneManagement.h"

namespace DreamCity::KitEditor
{
	void DrawPoint(FPrimitiveDrawInterface* PDI, const FName Kind, const FVector& Where, const FVector& Ahead, const FVector& Up, const TConstArrayView<FVector> Enter,
		const double Width, const double Length, const FLinearColor& Color, const FLinearColor& Ways)
	{
		const bool bLie = Kind == DreamCity::Interaction::Lie;
		const double Long = bLie ? Length : 20.0;
		const double Wide = bLie ? 50.0 : Width;
		const FVector Side = FVector::CrossProduct(Up, Ahead);
		const FVector Pad[4] = { Where + Ahead * Long * 0.5 + Side * Wide * 0.5, Where + Ahead * Long * 0.5 - Side * Wide * 0.5,
			Where - Ahead * Long * 0.5 - Side * Wide * 0.5, Where - Ahead * Long * 0.5 + Side * Wide * 0.5 };
		for (int32 Edge = 0; Edge < 4; ++Edge)
		{
			PDI->DrawLine(Pad[Edge], Pad[(Edge + 1) % 4], Color, SDPG_Foreground, 1.5f);
		}
		DrawDirectionalArrow(PDI, FRotationMatrix::MakeFromX(Ahead) * FTranslationMatrix(Where), Color, 30.0f, 4.0f, SDPG_Foreground, 1.5f);
		for (const FVector& Way : Enter)
		{
			DrawDashedLine(PDI, Where + Way * 15.0, Where + Way * 55.0, Ways, 5.0, SDPG_Foreground);
		}
	}
}
