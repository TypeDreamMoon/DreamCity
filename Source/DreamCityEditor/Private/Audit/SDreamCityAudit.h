// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAudit.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class UDreamCityData;

/**
 * The "Dream City Audit" tab's body (Project.md, Auditing a city): the audit of a city -- the selected city actor's, else the first
 * in the level -- its summary, and what is hidden in it, a row each; a row clicked takes the level's viewports to the piece.
 */
class SDreamCityAudit final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDreamCityAudit) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Audits this city now, as the button does for the level's. */
	void Audit(const UDreamCityData& City);

	/** What the last audit found hidden, a row each, in the audit's order. */
	const TArray<TSharedPtr<FDreamCityAuditHidden>>& GetRows() const
	{
		return Rows;
	}

	/** Where a row takes the viewports: a box round the piece, a few metres across. */
	static FBox JumpBox(const FDreamCityAuditHidden& Hidden);

private:
	FReply AuditLevel();
	void Jump(TSharedPtr<FDreamCityAuditHidden> Hidden, ESelectInfo::Type How);
	TSharedRef<ITableRow> MakeRow(TSharedPtr<FDreamCityAuditHidden> Hidden, const TSharedRef<STableViewBase>& Owner);

	FDreamCityAudit Last;
	TArray<TSharedPtr<FDreamCityAuditHidden>> Rows;
	TSharedPtr<SListView<TSharedPtr<FDreamCityAuditHidden>>> List;
	FText Summary;
};
