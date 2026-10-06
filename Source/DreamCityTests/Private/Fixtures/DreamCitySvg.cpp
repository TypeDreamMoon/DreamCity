// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCitySvg.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DreamCityTests
{
	FString DrawingPath(const FString& Name)
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCity"), TEXT("Drawings"), Name + TEXT(".svg"));
	}

	bool WriteSvg(const FString& Path, const TArray<FSvgLayer>& Layers, const double Size, const double Margin)
	{
		FBox2D Bounds(ForceInit);
		for (const FSvgLayer& Layer : Layers)
		{
			for (const TArray<FVector2D>& Polygon : Layer.Polygons)
			{
				for (const FVector2D& Point : Polygon)
				{
					Bounds += Point;
				}
			}
			for (const TArray<FVector2D>& Line : Layer.Lines)
			{
				for (const FVector2D& Point : Line)
				{
					Bounds += Point;
				}
			}
			for (const FVector2D& Point : Layer.Points)
			{
				Bounds += Point;
			}
		}
		if (!Bounds.bIsValid)
		{
			return false;
		}
		Bounds = Bounds.ExpandBy(Margin);
		const FVector2D Extent = Bounds.GetSize();
		const double Scale = Size / FMath::Max(Extent.X, Extent.Y);
		const auto Map = [&Bounds, Scale](const FVector2D& Point)
		{
			// SVG's Y runs down; flip it so north is up.
			return FVector2D((Point.X - Bounds.Min.X) * Scale, (Bounds.Max.Y - Point.Y) * Scale);
		};
		const auto PointList = [&Map](const TArray<FVector2D>& Points)
		{
			FString Text;
			for (const FVector2D& Point : Points)
			{
				const FVector2D Mapped = Map(Point);
				Text += FString::Printf(TEXT("%.2f,%.2f "), Mapped.X, Mapped.Y);
			}
			return Text;
		};

		FString Svg = FString::Printf(TEXT("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%.0f\" height=\"%.0f\" viewBox=\"0 0 %.0f %.0f\">\n<rect width=\"100%%\" height=\"100%%\" fill=\"#f4f1ea\"/>\n"),
			Extent.X * Scale, Extent.Y * Scale, Extent.X * Scale, Extent.Y * Scale);
		for (const FSvgLayer& Layer : Layers)
		{
			Svg += FString::Printf(TEXT("<g fill=\"%s\" stroke=\"%s\" stroke-width=\"%.2f\" opacity=\"%.2f\" stroke-linejoin=\"round\">\n"), *Layer.Fill, *Layer.Stroke, Layer.StrokeWidth, Layer.Opacity);
			for (const TArray<FVector2D>& Polygon : Layer.Polygons)
			{
				Svg += FString::Printf(TEXT("<polygon points=\"%s\"/>\n"), *PointList(Polygon));
			}
			for (const TArray<FVector2D>& Line : Layer.Lines)
			{
				Svg += FString::Printf(TEXT("<polyline fill=\"none\" points=\"%s\"/>\n"), *PointList(Line));
			}
			for (const FVector2D& Point : Layer.Points)
			{
				const FVector2D Mapped = Map(Point);
				Svg += FString::Printf(TEXT("<circle cx=\"%.2f\" cy=\"%.2f\" r=\"3\"/>\n"), Mapped.X, Mapped.Y);
			}
			Svg += TEXT("</g>\n");
		}
		Svg += TEXT("</svg>\n");

		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), /*Tree=*/true);
		return FFileHelper::SaveStringToFile(Svg, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}
