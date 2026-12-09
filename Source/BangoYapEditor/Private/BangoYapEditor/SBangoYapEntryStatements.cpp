#include "SBangoYapEntryStatements.h"

#include "BangoNodeDecorator.h"
#include "BangoYapEditorStyle.h"
#include "BangoYapFieldWriter.h"
#include "BangoYapNodeFields.h"
#include "Framework/Application/SlateApplication.h"
#include "SBangoYapLineRow.h"
#include "SBangoYapBlockHeader.h"
#include "ScopedTransaction.h"
#include "YapBase/YapCharacterAsset.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BangoYapEditor"

using namespace BangoYapEditor;

namespace BangoYapEntryStatementsPrivate
{
	/** How long a line just added flashes. */
	constexpr double FlashSeconds = 1.5;

	/** A speaker's target as written, from a line's context ("" for none). */
	FString GetTargetText(const TSharedPtr<FBangoNodeDecoratorContext>& Statement)
	{
		return Statement.IsValid() ? FBangoYapLineData::FromContext(*Statement).TargetText : FString();
	}
}

void SBangoYapEntryStatements::Construct(const FArguments& InArgs, const FBangoNodeDecoratorContext& Context, int32 InEntry)
{
	Entry = InEntry;
	bPrompt = Context.CommandName == TEXT("Prompts");

	const bool bHasLine = Context.EntryStatements.IsValidIndex(Entry) && Context.EntryStatements[Entry].Num() > 0
		&& Context.EntryStatements[Entry][0].IsValid();
	ChildSlot
	[
		bHasLine ? MakeLine(Context) : MakeAddLine(Context)
	];
}

TSharedRef<SWidget> SBangoYapEntryStatements::MakeLine(const FBangoNodeDecoratorContext& Context)
{
	using namespace BangoYapEntryStatementsPrivate;

	const FBangoNodeDecoratorContext& Statement = *Context.EntryStatements[Entry][0];
	const bool bError = !Statement.ErrorMessage.IsEmpty();
	const bool bDebugHere = Context.DebugStatementEntry == Entry && Context.DebugStatementIndex == 0;
	const bool bFlash = Context.FocusStatementEntry == Entry && Context.FocusStatementIndex == 0;

	// The tooltip: the comment, and any error.
	FString StatementTip = Statement.Comment;
	if (bError)
	{
		StatementTip = StatementTip.IsEmpty() ? Statement.ErrorMessage : StatementTip + TEXT("\n\n") + Statement.ErrorMessage;
	}

	// The line (its child-safe toggle replaces its whole text with SetNodeText, BangoScripts request 11).
	FBangoYapLineData LineData = FBangoYapLineData::FromContext(Statement, bPrompt);
	// Its progression toggles are on the entry's header (SBangoYapEntryRow).
	LineData.bShowsProgression = false;
	// An alternate (the same slot as the entry above) has darker boxes, as its entry's condition bar and slot badge.
	LineData.bAlternate = Entry > 0 && Context.EntrySlots.IsValidIndex(Entry) && Context.EntrySlots[Entry - 1] == Context.EntrySlots[Entry];
	const double FlashStart = FSlateApplication::Get().GetCurrentTime();

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(FLinearColor::Transparent)
			.Padding(0)
			.ToolTipText(StatementTip.IsEmpty() ? FText::GetEmpty() : FText::FromString(StatementTip))
			[
				SNew(SBangoYapLineRow)
				.Data(LineData)
				// The line's ID badge with the entry's flags; the badge is the flags button.
				.MakeIDTag(SBangoYapEntryRow::MakeLineBadgeMaker(Context, Entry))
			]
		]

		// A red outline for an error.
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.Visibility(bError ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Border_Thick_RoundedSquare))
			.BorderBackgroundColor(BangoYapColor::Red)
		]
		// Yap's fragment highlight while the debugger is at it; a flash when it's just been added.
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.Visibility(bDebugHere || bFlash ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
			.BorderImage(FAppStyle::GetBrush("Graph.StateNode.Body"))
			.BorderBackgroundColor_Lambda([bDebugHere, bFlash, FlashStart]()
			{
				if (bDebugHere)
				{
					return FSlateColor(BangoYapColor::Yellow_Glass);
				}
				const double Age = FSlateApplication::Get().GetCurrentTime() - FlashStart;
				const float Alpha = bFlash ? 0.25f * FMath::Clamp(1.0f - float(Age / FlashSeconds), 0.0f, 1.0f) : 0.0f;
				return FSlateColor(BangoYapColor::LightBlue.CopyWithNewOpacity(Alpha));
			})
		];
}

TSharedRef<SWidget> SBangoYapEntryStatements::MakeAddLine(const FBangoNodeDecoratorContext& Context)
{
	const TFunction<bool(int32, int32, const FString&, FString&)> Insert = Context.InsertEntryStatement;
	if (!Insert)
	{
		return SNew(STextBlock)
			.Text(LOCTEXT("EntryNoLine", "(no line)"))
			.Font(FCoreStyle::GetDefaultFontStyle("Italic", 8))
			.ColorAndOpacity(BangoYapColor::Gray);
	}
	const FString NewLine = MakeNewStatementFor(Context, Entry);
	const int32 InEntry = Entry;
	return SNew(SBox)
		.HAlign(HAlign_Left)
		[
			SNew(SButton)
			.Cursor(EMouseCursor::Default)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(4, 1))
			.ToolTipText(bPrompt ? LOCTEXT("AddLineTip_Prompt", "Give the entry its option: a line with a new line ID.") : LOCTEXT("AddLineTip", "Give the entry its line, with a new line ID."))
			.OnClicked_Lambda([Insert, InEntry, NewLine]()
			{
				FString Error;
				if (!Insert(InEntry, 0, NewLine, Error) && !Error.IsEmpty())
				{
					FFieldWriter::ReportError(Error);
				}
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0, 0, 3, 0)
				[
					SNew(SImage)
					.Image(FAppStyle::GetBrush("Icons.Plus"))
					.DesiredSizeOverride(FVector2D(10, 10))
					.ColorAndOpacity(BangoYapColor::LightGray)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(bPrompt ? LOCTEXT("AddLine_Prompt", "Option") : LOCTEXT("AddLine", "Line"))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(BangoYapColor::LightGray)
				]
			]
		];
}

FString SBangoYapEntryStatements::FindNewTarget(const FBangoNodeDecoratorContext& Context, int32 InEntry)
{
	// This entry's line's speaker, else the nearest entry's before it, else after it.
	using namespace BangoYapEntryStatementsPrivate;
	FString Target;
	for (int32 From = InEntry; From >= 0 && Target.IsEmpty(); --From)
	{
		if (Context.EntryStatements.IsValidIndex(From) && Context.EntryStatements[From].Num() > 0)
		{
			Target = GetTargetText(Context.EntryStatements[From][0]);
		}
	}
	for (int32 From = InEntry + 1; From < Context.EntryStatements.Num() && Target.IsEmpty(); ++From)
	{
		if (Context.EntryStatements[From].Num() > 0)
		{
			Target = GetTargetText(Context.EntryStatements[From][0]);
		}
	}
	return Target;
}

FString SBangoYapEntryStatements::MakeStatementText(const FString& Target)
{
	// No speaker near it: the level's first actor that can speak, else nil (picked from the portrait).
	FString Speaker = Target;
	if (Speaker.IsEmpty())
	{
		const TArray<FLevelSpeaker> Speakers = GetSpeakerChoices();
		Speaker = Speakers.Num() > 0 ? TEXT("@") + Speakers[0].EntityName : FString(TEXT("nil"));
	}
	return FString::Printf(TEXT("%s Say(TEXT(\"%s\", \"\"))"), *Speaker, *MakeLineID());
}

FString SBangoYapEntryStatements::MakeNewStatementFor(const FBangoNodeDecoratorContext& Context, int32 InEntry)
{
	return MakeStatementText(FindNewTarget(Context, InEntry));
}

TFunction<void()> SBangoYapEntryStatements::MakeAddEntryWithLine(const FBangoNodeDecoratorContext& Context)
{
	if (!Context.AddEntry)
	{
		return nullptr;
	}
	// The new entry is last; its line's speaker is the last line's.
	const int32 NewEntry = Context.EntryConditions.Num();
	const FString NewLine = MakeNewStatementFor(Context, NewEntry);
	const FText Title = Context.CommandName == TEXT("Prompts") ? LOCTEXT("AddOption", "Add Option") : LOCTEXT("AddLineEntry", "Add Line");
	const TFunction<void()> AddEntry = Context.AddEntry;
	const TFunction<bool(int32, int32, const FString&, FString&)> Insert = Context.InsertEntryStatement;
	return [AddEntry, Insert, NewEntry, NewLine, Title]()
	{
		const FScopedTransaction Transaction(Title);
		AddEntry();
		FString Error;
		if (Insert && !Insert(NewEntry, 0, NewLine, Error) && !Error.IsEmpty())
		{
			FFieldWriter::ReportError(Error);
		}
	};
}

#undef LOCTEXT_NAMESPACE
