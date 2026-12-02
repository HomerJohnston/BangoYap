#include "BangoYapBlockDecorator.h"

#include "BangoYapNodeFields.h"
#include "SBangoYapBlockHeader.h"
#include "SBangoYapEntryStatements.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "BangoYapEditor"

const TArray<FString>& FBangoYapBlockDecorator::GetCommandNames()
{
	static const TArray<FString> Names = { TEXT("Speech"), TEXT("Prompts"), TEXT("Conversation") };
	return Names;
}

TOptional<FText> FBangoYapBlockDecorator::GetTitle(const FBangoNodeDecoratorContext& Context) const
{
	const FText Command = FText::FromString(Context.CommandName);
	if (!Context.Layout)
	{
		return Command;
	}

	// "Speech  ·  Radio", "Conversation  ·  Shop": the config or name, when it's given as a string.
	const FBangoYapBlockData Data = FBangoYapBlockData::FromContext(Context);
	if (Data.Name.IsEmpty() || !Data.bNameIsLiteral)
	{
		return Command;
	}
	return FText::Format(LOCTEXT("BlockTitle", "{0}  ·  {1}"), Command, FText::FromString(Data.Name));
}

TOptional<FText> FBangoYapBlockDecorator::GetTooltip(const FBangoNodeDecoratorContext& Context) const
{
	if (Context.CommandName == TEXT("Prompts"))
	{
		return LOCTEXT("BlockToolTip_Prompt", "Shows the player one option per slot (its first eligible line), watched while they choose; the picked one is said, then its -> jumps. Must be in a Conversation.");
	}
	if (Context.CommandName == TEXT("Conversation"))
	{
		return LOCTEXT("BlockToolTip_Conversation", "Opens a conversation for its block: the speech and prompts run in it are the conversation's. Waits here while another conversation is open.");
	}
	return LOCTEXT("BlockToolTip_Speech", "A group of lines, one per slot: each slot's first eligible line said in turn (run all), the first slot's (select one), or one eligible line at random (select random). In a Conversation, part of it; otherwise free speech.");
}

TSharedPtr<SWidget> FBangoYapBlockDecorator::MakeFieldsArea(const FBangoNodeDecoratorContext& Context)
{
	// The fields the header doesn't cover (HidesField: expressions it can't edit; none shown takes no room), then the header.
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
			SNew(SBangoYapBlockHeader)
			.Data(FBangoYapBlockData::FromContext(Context))
		];
}

TSharedPtr<SWidget> FBangoYapBlockDecorator::MakeRowsArea(const FBangoNodeDecoratorContext& Context)
{
	// A Speech's or Prompts' slot entries, a row each (Bango v0.157). Conversation has none.
	if (!Context.bEntries || Context.CommandName == TEXT("Conversation"))
	{
		return nullptr;
	}
	return SBangoYapEntryRow::MakeRowsArea(Context);
}

bool FBangoYapBlockDecorator::DrawsEntryStatements(const FBangoNodeDecoratorContext& Context, int32 Entry) const
{
	// An entry is one Say: always in its row.
	return Context.CommandName == TEXT("Speech") || Context.CommandName == TEXT("Prompts");
}

bool FBangoYapBlockDecorator::ShowsEntriesMenu(const FBangoNodeDecoratorContext& Context) const
{
	// The rows add (the Line / Option button), move (dragging), disable (the eye) and remove (the trash) entries; the
	// node menu keeps only its items for the entry right-clicked.
	return !(Context.CommandName == TEXT("Speech") || Context.CommandName == TEXT("Prompts"));
}

FString FBangoYapBlockDecorator::MakeNewStatement(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 Index) const
{
	// An entry holds one line, so there's nowhere to insert another (an entry without one has its own add button).
	return FString();
}

FText FBangoYapBlockDecorator::GetInsertStatementTooltip(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 Index) const
{
	return FText::GetEmpty();
}

bool FBangoYapBlockDecorator::HidesField(const FBangoNodeDecoratorContext& Context, int32 FieldIndex) const
{
	return FBangoYapBlockData::HeaderCoversField(Context, FieldIndex);
}

#undef LOCTEXT_NAMESPACE
