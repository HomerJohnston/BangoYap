#include "BangoYapLineDecorator.h"

#include "BangoYapEditorStyle.h"
#include "BangoYapNodeFields.h"
#include "SBangoYapLineRow.h"
#include "YapBase/YapCharacterAsset.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "BangoYapEditor"

using namespace BangoYapEditor;

namespace BangoYapLineDecoratorPrivate
{
	static FText CharacterTitle(const FCharacterRef& Ref)
	{
		if (const UYapCharacterAsset* Asset = FindCharacter(Ref))
		{
			const FText Name = Asset->GetCharacterName();
			return Name.IsEmpty() ? FText::FromName(Asset->GetCharacterID()) : Name;
		}
		return FText::FromString(Ref.ToDisplayString());
	}

	static FText CommandTitle(const FString& CommandName)
	{
		return LOCTEXT("Title_Say", "Say");
	}
}

const TArray<FString>& FBangoYapLineDecorator::GetCommandNames()
{
	static const TArray<FString> Names = { TEXT("Say") };
	return Names;
}

TOptional<FText> FBangoYapLineDecorator::GetTitle(const FBangoNodeDecoratorContext& Context) const
{
	using namespace BangoYapLineDecoratorPrivate;

	if (!Context.Layout)
	{
		return TOptional<FText>();
	}

	const FSpeakerTarget Target = ParseSpeakerTarget(GetFieldText(*Context.Layout, TEXT("Target")));
	const FText Command = CommandTitle(Context.CommandName);

	if (!Target.bValid || !Target.Speaker.IsSet())
	{
		return Command;
	}
	return FText::Format(LOCTEXT("Title_Speaker", "{0}  \u00B7  {1}"), Command, CharacterTitle(Target.Speaker));
}

TOptional<FLinearColor> FBangoYapLineDecorator::GetTitleColor(const FBangoNodeDecoratorContext& Context) const
{
	if (!Context.Layout)
	{
		return TOptional<FLinearColor>();
	}

	const FSpeakerTarget Target = ParseSpeakerTarget(GetFieldText(*Context.Layout, TEXT("Target")));
	if (const UYapCharacterAsset* Asset = FindCharacter(Target.Speaker))
	{
		// The speaker's colour, darkened as a title bar's is.
		FLinearColor Color = BangoYapColor::Desaturate(Asset->GetCharacterColor(), 0.25f) * 0.5f;
		Color.A = 1.0f;
		return Color;
	}
	return BangoYapColor::Gray;
}

TOptional<FText> FBangoYapLineDecorator::GetTooltip(const FBangoNodeDecoratorContext& Context) const
{
	return LOCTEXT("ToolTip_Say", "A line of dialogue, said by an actor (@name) to whoever they're talking to (SetSpeechFocus). In a Speech block, one of its lines; on its own, as if in Speech(RUN_ALL).");
}

TSharedPtr<SWidget> FBangoYapLineDecorator::MakeFieldsArea(const FBangoNodeDecoratorContext& Context)
{
	// The fields the row doesn't cover (HidesField: expressions it can't edit; none shown takes no room), then the row.
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			Context.MakeDefaultFieldsArea ? Context.MakeDefaultFieldsArea() : SNullWidget::NullWidget
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(2.0f, 4.0f, 2.0f, 2.0f)
		[
			SNew(SBangoYapLineRow)
			.Data(FBangoYapLineData::FromContext(Context))
		];
}

bool FBangoYapLineDecorator::HidesField(const FBangoNodeDecoratorContext& Context, int32 FieldIndex) const
{
	return FBangoYapLineData::RowCoversField(Context, FieldIndex);
}

#undef LOCTEXT_NAMESPACE
