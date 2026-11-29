#include "SBangoYapEntryStatements.h"

#include "BangoNodeDecorator.h"
#include "BangoYapEditorStyle.h"
#include "BangoYapFieldWriter.h"
#include "BangoYapGraphNodeAccess.h"
#include "BangoYapNodeFields.h"
#include "EdGraph/EdGraphNode.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "SBangoYapDragRow.h"
#include "SBangoYapLineRow.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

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
	InsertEntryStatement = Context.InsertEntryStatement;
	RemoveEntryStatement = Context.RemoveEntryStatement;
	MoveEntryStatement = Context.MoveEntryStatement;
	SetEntryStatementDisabled = Context.SetEntryStatementDisabled;
	GraphNode = Context.GraphNode;

	EntryDraws = Context.EntryDrawsStatements;
	StatementCounts.SetNumZeroed(Context.EntryStatements.Num());
	for (int32 Index = 0; Index < Context.EntryStatements.Num(); ++Index)
	{
		StatementCounts[Index] = Context.EntryStatements[Index].Num();
	}

	const TArray<TSharedPtr<FBangoNodeDecoratorContext>> NoStatements;
	const TArray<TSharedPtr<FBangoNodeDecoratorContext>>& Statements = Context.EntryStatements.IsValidIndex(Entry) ? Context.EntryStatements[Entry] : NoStatements;
	NewTarget = FindNewTarget(Context, Entry);

	// Each statement's speaker as written, so a line inserted somewhere is said by the speaker of the line before it.
	for (const TSharedPtr<FBangoNodeDecoratorContext>& Statement : Statements)
	{
		StatementTargets.Add(GetTargetText(Statement));
	}

	// The statements. Adding one is done with their controls (insert above / below), or, at the end of the entry
	// (and in an empty one), with its condition row's + (MakeAppendAction).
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

	// The controls, as Yap's fragment controls, hanging outside the node at its left while the pointer's over the
	// statement (or them), or the node is selected: delete | disable, in the middle of the row's height; right of
	// them, the grab handle, as tall as the row (moving is by dragging). Inserting is with the + in the gap rows
	// between statements (MakeInsertHere).
	constexpr float IconSize = 16.0f;
	constexpr float ButtonSize = IconSize;
	constexpr float ButtonGap = 2.0f;
	const TWeakPtr<SBangoYapEntryStatements> WeakThis = SharedThis(this);
	const TSharedRef<SWidget> Tools = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			MakeRowControl(TEXT("Icons.Delete"), bPrompt ? LOCTEXT("Statement_RemoveOption", "Remove the option (and its block)") : LOCTEXT("Statement_RemoveLine", "Remove the line"),
				[WeakThis, Index]() { if (TSharedPtr<SBangoYapEntryStatements> This = WeakThis.Pin()) { This->Remove(Index); } }, true, IconSize)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(ButtonGap, 0, 0, 0)
		[
			MakeRowControl(bStatementDisabled ? TEXT("Icons.Hidden") : TEXT("Icons.Visible"),
				bStatementDisabled ? LOCTEXT("Statement_Enable", "Enable") : LOCTEXT("Statement_Disable", "Disable (it's skipped)"),
				[WeakThis, Index, bStatementDisabled]() { if (TSharedPtr<SBangoYapEntryStatements> This = WeakThis.Pin()) { This->SetDisabled(Index, !bStatementDisabled); } }, true, IconSize)
		];
	// From the controls to the statement: the gap outside the node, then the statement's indent inside it. Covered by
	// the controls' holder, so the pointer can cross it without the controls going.
	const float ControlsWidth = ButtonSize * 2.0f + ButtonGap;
	// The column right of them (ButtonSize wide, the grab handle in its middle; the gap rows' + under it).
	constexpr float GripGap = 2.0f;
	const float ControlsReach = ButtonSize + GripGap + ControlsWidth + ControlsGap + StatementIndent;
	TSharedPtr<SOverlay> RowOverlay;

	// The line (its child-safe toggle replaces its whole text with SetNodeText, BangoScripts request 11).
	const FBangoYapLineData LineData = FBangoYapLineData::FromContext(Statement);


	const double FlashStart = FSlateApplication::Get().GetCurrentTime();

	TSharedRef<SWidget> Row = SAssignNew(RowOverlay, SOverlay)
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

	// The controls, outside the node at its left (as Yap's: an overlay slot with a negative left padding; a graph
	// node doesn't clip its children, so they're drawn and clicked out there).
	const TWeakPtr<SOverlay> WeakRow = RowOverlay;
	RowOverlay->AddSlot()
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Fill)
	.Padding(-ControlsReach, 0, 0, 0)
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetNoBrush())
		.Padding(FMargin(0, 0, ControlsGap + StatementIndent, 0))
		.Cursor(EMouseCursor::Default)
		.Visibility_Lambda([WeakRow]()
		{
			// Shown while the node is selected (as Yap's), or while the pointer's over the statement or the controls
			// (they're in its overlay); not while a game plays in the editor (as Yap's).
			const TSharedPtr<SOverlay> Pinned = WeakRow.Pin();
			const bool bPlaying = GEditor && GEditor->PlayWorld;
			const bool bShown = Pinned.IsValid() && (Pinned->IsHovered() || BangoYapGraphNodeAccess::IsOwningNodeSelected(Pinned));
			return bShown && !bPlaying ? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(ControlsWidth)
				[
					Tools
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Fill)
			.Padding(GripGap, 0, 0, 0)
			[
				SNew(SBox)
				.WidthOverride(ButtonSize)
				.HAlign(HAlign_Center)
				.Padding(0, 8, 0, 8)
				[
					SBangoYapDragRow::MakeGrip(WeakRow, bPrompt ? LOCTEXT("Grip_Option", "Drag to move the option") : LOCTEXT("Grip_Line", "Drag to move the line"), /*bFullHeight*/ true)
				]
			]
		]
	];

	// Dragged (from its background) within its entry, into another drawn in its row, or into another node of the
	// same command (moved there by this node, wires, comment and block with it); a line or option dropped on it goes
	// above or below it.
	const TWeakPtr<SBangoYapEntryStatements> WeakDropTarget = SharedThis(this);
	const int32 ThisEntry = Entry;
	const TFunction<bool(int32, int32, UEdGraphNode*, int32, int32, FString&)> MoveToOtherNode = Context.MoveEntryStatementToNode;
	return SNew(SBangoYapDragRow)
		.Kind(FBangoYapRowDragOp::EKind::Statement)
		.Entry(Entry)
		.Index(Index)
		.bLastInList(Index == StatementCounts[Entry] - 1)
		// Its gap rows: one above it (an insert here, before it), and, on the last, one below (after it).
		.GapAbove(MakeInsertHere(Index))
		.GapBelow(Index == StatementCounts[Entry] - 1 ? TSharedPtr<SWidget>(MakeInsertHere(Index + 1)) : TSharedPtr<SWidget>())
		.NodeCommand(bPrompt ? TEXT("Prompt") : TEXT("Speech"))
		.bCanLeaveNode((bool)MoveToOtherNode)
		.MoveToNode([MoveToOtherNode, ThisEntry, Index](UEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, FString& OutError)
		{
			return MoveToOtherNode && MoveToOtherNode(ThisEntry, Index, ToNode, ToEntry, ToIndex, OutError);
		})
		.DragLabel(bPrompt ? LOCTEXT("Drag_Option", "Move option") : LOCTEXT("Drag_Line", "Move line"))
		.MakeDragVisual([LineData]() -> TSharedRef<SWidget>
		{
			// A copy of the line as drawn, with nothing to edit.
			FBangoYapLineData Copy = LineData;
			Copy.SetFieldValue = nullptr;
			Copy.ReplaceStatement = nullptr;
			return SNew(SBangoYapLineRow).Data(Copy);
		})
		.CanDrop([ThisEntry, Index](const FBangoYapRowDragOp& Op, bool bAbove)
		{
			if (Op.Kind != FBangoYapRowDragOp::EKind::Statement)
			{
				return false;
			}
			// Not onto itself, nor where it already is (in the node it came from).
			const bool bSame = Op.bOverSourceNode && Op.Entry == ThisEntry
				&& (Op.Index == Index || (bAbove && Op.Index == Index - 1) || (!bAbove && Op.Index == Index + 1));
			return !bSame;
		})
		.OnDrop([WeakDropTarget, Index](const FBangoYapRowDragOp& Op, bool bAbove)
		{
			if (const TSharedPtr<SBangoYapEntryStatements> This = WeakDropTarget.Pin())
			{
				if (Op.bOverSourceNode)
				{
					This->DropStatement(Op.Entry, Op.Index, bAbove ? Index : Index + 1);
				}
				else
				{
					MoveFromOtherNode(This->GraphNode.Get(), This->Entry, bAbove ? Index : Index + 1, Op);
				}
			}
		})
		[
			Row
		];
}

TSharedRef<SWidget> SBangoYapEntryStatements::MakeInsertHere(int32 At)
{
	// A gap row (RowGapSpace tall, kept by the drag row): its + outside the node at the left, under the statements'
	// grab handles, InsertButtonHeight tall and centred on the gap (negative padding: it asks for no room, and a graph
	// node doesn't clip). Shown while the pointer's over the entry's statements (or it), or the node is selected; not
	// while a row's dragged (the drop gaps show then), nor while a game plays in the editor.
	constexpr float ButtonSize = 16.0f;
	const float Overhang = (InsertButtonHeight - SBangoYapDragRow::RowGapSpace) * 0.5f;
	const TWeakPtr<SBangoYapEntryStatements> WeakThis = SharedThis(this);
	const TCHAR* InsertCommand = bPrompt ? TEXT("AddPrompt") : TEXT("Say");
	return SNew(SBox)
		.HeightOverride(SBangoYapDragRow::RowGapSpace)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Fill)
			.Padding(-(ButtonSize + ControlsGap + StatementIndent), -Overhang, 0, -Overhang)
			[
				SNew(SBox)
				.WidthOverride(ButtonSize)
				.HeightOverride(InsertButtonHeight)
				.Visibility_Lambda([WeakThis]()
				{
					const TSharedPtr<SBangoYapEntryStatements> This = WeakThis.Pin();
					const bool bPlaying = GEditor && GEditor->PlayWorld;
					const bool bShown = This.IsValid() && (This->IsHovered() || BangoYapGraphNodeAccess::IsOwningNodeSelected(This));
					return bShown && !bPlaying && !FSlateApplication::Get().IsDragDropping() ? EVisibility::Visible : EVisibility::Hidden;
				})
				[
					MakeRowControl(TEXT("Icons.Plus"), bPrompt ? LOCTEXT("Statement_InsertHereOption", "Insert an option here") : LOCTEXT("Statement_InsertHere", "Insert a line here"),
						[WeakThis, InsertCommand, At]() { if (TSharedPtr<SBangoYapEntryStatements> This = WeakThis.Pin()) { This->Insert(InsertCommand, At); } }, true,
						InsertButtonHeight, FMargin(0))
				]
			]
		];
}

TSharedRef<SWidget> SBangoYapEntryStatements::MakeRowControl(const FName& Icon, const FText& ToolTipText, TFunction<void()> OnClicked, bool bEnabled, float IconSize, const FMargin& ContentPadding)
{
	// Clicking one selects its node first (as Yap's), so the controls stay shown while the node is drawn again
	// after the change, the pointer no longer over the new row until it moves.
	TSharedPtr<SButton> Button;
	SAssignNew(Button, SButton)
		.Cursor(EMouseCursor::Default)
		.ButtonStyle(FBangoYapEditorStyle::Get(), FBangoYapEditorStyle::ButtonStyle_RowControls)
		.ContentPadding(0)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.IsEnabled(bEnabled)
		.ToolTipText(ToolTipText)
		[
			SNew(SImage)
			.Image(FAppStyle::GetBrush(Icon))
			.DesiredSizeOverride(FVector2D(IconSize, IconSize))
			.ColorAndOpacity(FSlateColor::UseForeground())
		];

	const TWeakPtr<SButton> WeakButton = Button;
	Button->SetOnClicked(FOnClicked::CreateLambda([OnClicked, WeakButton]()
	{
		BangoYapGraphNodeAccess::SelectOwningNode(WeakButton.Pin());
		OnClicked();
		return FReply::Handled();
	}));
	return Button.ToSharedRef();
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

TFunction<void()> SBangoYapEntryStatements::MakeAppendAction(const FBangoNodeDecoratorContext& Context, int32 InEntry)
{
	if (!Context.InsertEntryStatement)
	{
		return nullptr;
	}
	// Everything taken now: the context is gone by the time it's clicked.
	const TCHAR* Command = Context.CommandName == TEXT("Prompt") ? TEXT("AddPrompt") : TEXT("Say");
	const int32 Count = Context.EntryStatements.IsValidIndex(InEntry) ? Context.EntryStatements[InEntry].Num() : 0;
	const FString Target = FindNewTarget(Context, InEntry);
	TFunction<bool(int32, int32, const FString&, FString&)> Insert = Context.InsertEntryStatement;
	return [Insert, InEntry, Count, Target, Command]()
	{
		FString Error;
		Report(Insert(InEntry, Count, MakeStatementText(Command, Target), Error), Error);
	};
}

FString SBangoYapEntryStatements::MakeNewStatement(const TCHAR* Command, int32 Index) const
{
	// Said by the speaker of the statement before it, else the one after it, else the nearest in the node.
	FString Target = StatementTargets.IsValidIndex(Index - 1) ? StatementTargets[Index - 1] : FString();
	if (Target.IsEmpty() && StatementTargets.IsValidIndex(Index))
	{
		Target = StatementTargets[Index];
	}
	if (Target.IsEmpty())
	{
		Target = NewTarget;
	}
	return MakeStatementText(Command, Target);
}

void SBangoYapEntryStatements::Insert(const TCHAR* Command, int32 Index)
{
	if (!InsertEntryStatement)
	{
		return;
	}
	// Kept alive while the node is drawn again.
	const TSharedRef<SWidget> Self = AsShared();
	FString Error;
	const int32 Count = StatementCounts.IsValidIndex(Entry) ? StatementCounts[Entry] : 0;
	const int32 At = FMath::Clamp(Index, 0, Count);
	// Clicking selects the node (as the row controls do), so they stay shown on the node drawn again.
	BangoYapGraphNodeAccess::SelectOwningNode(Self);
	Report(InsertEntryStatement(Entry, At, MakeNewStatement(Command, At), Error), Error);
}

void SBangoYapEntryStatements::MoveFromOtherNode(UEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, const FBangoYapRowDragOp& Op)
{
	if (!ToNode || !Op.MoveToNode)
	{
		return;
	}
	FString Error;
	Report(Op.MoveToNode(ToNode, ToEntry, ToIndex, Error), Error);
}

void SBangoYapEntryStatements::DropStatement(int32 FromEntry, int32 FromIndex, int32 ToIndex)
{
	if (!MoveEntryStatement)
	{
		return;
	}
	// ToIndex is counted with the moved one still there; MoveEntryStatement counts without it.
	int32 To = ToIndex;
	if (FromEntry == Entry && FromIndex < To)
	{
		--To;
	}
	if (FromEntry == Entry && FromIndex == To)
	{
		return;
	}
	const TSharedRef<SWidget> Self = AsShared();
	BangoYapGraphNodeAccess::SelectOwningNode(Self);
	FString Error;
	Report(MoveEntryStatement(FromEntry, FromIndex, Entry, To, Error), Error);
}

void SBangoYapEntryStatements::Remove(int32 Index)
{
	if (!RemoveEntryStatement)
	{
		return;
	}
	const TSharedRef<SWidget> Self = AsShared();
	FString Error;
	Report(RemoveEntryStatement(Entry, Index, Error), Error);
}

void SBangoYapEntryStatements::SetDisabled(int32 Index, bool bDisabled)
{
	if (!SetEntryStatementDisabled)
	{
		return;
	}
	const TSharedRef<SWidget> Self = AsShared();
	FString Error;
	Report(SetEntryStatementDisabled(Entry, Index, bDisabled, Error), Error);
}

void SBangoYapEntryStatements::Report(bool bDone, const FString& Error)
{
	if (!bDone && !Error.IsEmpty())
	{
		FFieldWriter::ReportError(Error);
	}
}

#undef LOCTEXT_NAMESPACE
