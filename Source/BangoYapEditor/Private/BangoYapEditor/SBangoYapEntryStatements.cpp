#include "SBangoYapEntryStatements.h"

#include "BangoNodeDecorator.h"
#include "BangoYapEditorStyle.h"
#include "BangoYapNodeFields.h"
#include "Framework/Application/SlateApplication.h"
#include "SBangoEntryDragRow.h"
#include "SBangoYapLineRow.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

#define LOCTEXT_NAMESPACE "BangoYapEditor"

using namespace BangoYapEditor;

namespace BangoYapEntryStatementsPrivate
{
	/** How long a statement just added or moved flashes. */
	constexpr double FlashSeconds = 1.5;

	/** A speaker's target as written, from a line's context ("" for none). */
	FString GetTargetText(const TSharedPtr<FBangoNodeDecoratorContext>& Statement)
	{
		return Statement.IsValid() ? FBangoYapLineData::FromContext(*Statement).TargetText : FString();
	}
}

void SBangoYapEntryStatements::Construct(const FArguments& InArgs, const FBangoNodeDecoratorContext& Context, int32 InEntry)
{
	using namespace BangoYapEntryStatementsPrivate;

	Entry = InEntry;
	bPrompt = Context.CommandName == TEXT("Prompt");

	const TArray<TSharedPtr<FBangoNodeDecoratorContext>> NoStatements;
	const TArray<TSharedPtr<FBangoNodeDecoratorContext>>& Statements = Context.EntryStatements.IsValidIndex(Entry) ? Context.EntryStatements[Entry] : NoStatements;

	// The statements. Adding one is done with the + BangoScripts' drag rows draw in the gap below each (and under the
	// entry's condition row, for the first place); the decorator says what it adds (MakeNewStatementFor).
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 Index = 0; Index < Statements.Num(); ++Index)
	{
		if (Statements[Index].IsValid())
		{
			Box->AddSlot()
			.AutoHeight()
			.Padding(0, 2)
			[
				MakeStatement(Context, Index)
			];
		}
	}

	ChildSlot
	[
		Box
	];
}

TSharedRef<SWidget> SBangoYapEntryStatements::MakeStatement(const FBangoNodeDecoratorContext& Context, int32 Index)
{
	using namespace BangoYapEntryStatementsPrivate;

	const FBangoNodeDecoratorContext& Statement = *Context.EntryStatements[Entry][Index];
	const bool bStatementDisabled = Statement.bDisabled;
	const bool bError = !Statement.ErrorMessage.IsEmpty();
	const bool bDebugHere = Context.DebugStatementEntry == Entry && Context.DebugStatementIndex == Index;
	const bool bFlash = Context.FocusStatementEntry == Entry && Context.FocusStatementIndex == Index;

	// The tooltip: the comment, and any error.
	FString StatementTip = Statement.Comment;
	if (bError)
	{
		StatementTip = StatementTip.IsEmpty() ? Statement.ErrorMessage : StatementTip + TEXT("\n\n") + Statement.ErrorMessage;
	}

	// An option's pin (to its block), at the row's right end, on the node's edge. A line has none: a space its size
	// keeps the lines lined up with the options.
	TSharedPtr<SWidget> Pin;
	if (Statement.bBlock && Context.MakePinWidget)
	{
		Pin = Context.MakePinWidget(Bango::NodePins::Statement(Entry, Index));
	}
	if (!Pin.IsValid())
	{
		Pin = SNew(SBox).WidthOverride(Bango::NodePins::EdgeInset * 2.0f);
	}

	// The line (its child-safe toggle replaces its whole text with SetNodeText, BangoScripts request 11).
	const FBangoYapLineData LineData = FBangoYapLineData::FromContext(Statement);
	const double FlashStart = FSlateApplication::Get().GetCurrentTime();

	TSharedRef<SWidget> Row = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(FLinearColor::Transparent)
			.Padding(0)
			.ToolTipText(StatementTip.IsEmpty() ? FText::GetEmpty() : FText::FromString(StatementTip))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SBox)
					.RenderOpacity(bStatementDisabled ? 0.4f : 1.0f)
					[
						SNew(SBangoYapLineRow)
						.Data(LineData)
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(4, 0, 0, 0)
				[
					Pin.ToSharedRef()
				]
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
		// Yap's fragment highlight while the debugger is at it; a flash when it's just been added or moved.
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

	// Dragged (from its background or grab handle) by BangoScripts' row drag, which works out where it can go and
	// moves it: within its entry, into another drawn in its row, into another node whose entries hold it, onto the
	// bare graph (a node of its own), or onto the trash at its left (removed). A line or option dropped on it goes
	// above or below it. Right-clicked, it tells the node its menu is for it (Insert Entry Block Above / Below split
	// the entry here; Delete Entry). It draws the controls outside the node at its left, while the node is selected
	// (its grab handle, with its disable toggle on its middle), and the insert-here + in its gap below.
	return SNew(SBangoEntryDragRow)
		.Kind(EBangoEntryDragKind::Statement)
		.GraphNode(Context.GraphNode)
		.Entry(Entry)
		.Index(Index)
		.Style(FBangoYapEditorStyle::GetDragStyle())
		.GripToolTip(bPrompt ? LOCTEXT("Grip_Option", "Drag to move the option") : LOCTEXT("Grip_Line", "Drag to move the line"))
		.DragLabel(bPrompt ? LOCTEXT("Drag_Option", "Move option") : LOCTEXT("Drag_Line", "Move line"))
		.MakeDragVisual([LineData]() -> TSharedRef<SWidget>
		{
			// A copy of the line as drawn, with nothing to edit.
			FBangoYapLineData Copy = LineData;
			Copy.SetFieldValue = nullptr;
			Copy.ReplaceStatement = nullptr;
			return SNew(SBangoYapLineRow).Data(Copy);
		})
		[
			Row
		];
}

FString SBangoYapEntryStatements::FindNewTarget(const FBangoNodeDecoratorContext& Context, int32 InEntry)
{
	// This entry's last line's speaker, else the nearest entry's before it, else after it.
	using namespace BangoYapEntryStatementsPrivate;
	FString Target;
	for (int32 From = InEntry; From >= 0 && Target.IsEmpty(); --From)
	{
		if (Context.EntryStatements.IsValidIndex(From) && Context.EntryStatements[From].Num() > 0)
		{
			Target = GetTargetText(Context.EntryStatements[From].Last());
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

FString SBangoYapEntryStatements::MakeStatementText(const TCHAR* Command, const FString& Target)
{
	const FString Speaker = Target.IsEmpty() ? FString(TEXT("\"\"")) : Target;
	const FString LineID = MakeLineID();
	const FString Text = FString::Printf(TEXT("TEXT(\"%s\", \"\")"), *LineID);

	if (FCString::Strcmp(Command, TEXT("AddPrompt")) == 0)
	{
		return FString::Printf(TEXT("%s AddPrompt(%s) { }"), *Speaker, *Text);
	}
	if (FCString::Strcmp(Command, TEXT("SayM")) == 0)
	{
		const FString ChildSafe = FString::Printf(TEXT("TEXT(\"%s\", \"\")"), *MakeChildSafeKey(LineID));
		return FString::Printf(TEXT("%s SayM(%s, %s)"), *Speaker, *Text, *ChildSafe);
	}
	return FString::Printf(TEXT("%s Say(%s)"), *Speaker, *Text);
}

FString SBangoYapEntryStatements::MakeNewStatementFor(const FBangoNodeDecoratorContext& Context, int32 InEntry, int32 Index)
{
	using namespace BangoYapEntryStatementsPrivate;
	// A line (an option, in a Prompt) with a new line ID, said by the speaker of the statement before it, else the one
	// after it, else the nearest in the node.
	const TCHAR* Command = Context.CommandName == TEXT("Prompt") ? TEXT("AddPrompt") : TEXT("Say");
	FString Target;
	if (Context.EntryStatements.IsValidIndex(InEntry))
	{
		const TArray<TSharedPtr<FBangoNodeDecoratorContext>>& Statements = Context.EntryStatements[InEntry];
		Target = Statements.IsValidIndex(Index - 1) ? GetTargetText(Statements[Index - 1]) : FString();
		if (Target.IsEmpty() && Statements.IsValidIndex(Index))
		{
			Target = GetTargetText(Statements[Index]);
		}
	}
	if (Target.IsEmpty())
	{
		Target = FindNewTarget(Context, InEntry);
	}
	return MakeStatementText(Command, Target);
}

#undef LOCTEXT_NAMESPACE
