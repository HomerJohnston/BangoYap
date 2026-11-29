#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UEdGraphNode;

struct FBangoNodeDecoratorContext;

/**
 * The lines or options of one entry of a Speech or Prompt, drawn in the entry's row (Bango v0.143,
 * IBangoNodeDecorator::DrawsEntryStatements) rather than as nodes wired from its pin: each statement is an
 * SBangoYapLineRow, as its own node would be (it edits the line in place), with, on hover (or while the node is selected),
 * buttons hanging outside the node at its left (as Yap's fragment controls): the grab
 * handle, as tall as the row, with the disable toggle on its middle (moving is by dragging its top or bottom third; dropping it on the trash that shows at its left while it's dragged removes it). Below each statement is a gap
 * row, each with its own + (insert here) under the grab handles; an AddPrompt's output pin (to its
 * block) is at its right end, on the node's edge (Bango v0.144, MakePinWidget). A line (Say) or an option (AddPrompt) is added with a gap row's + (the first place's gap row is under the entry's condition row); a line's child-safe toggle (in its row) makes it a SayM.
 *
 * A disabled statement is faded; a statement's comment is its tooltip; an error gives it a red outline (the error's
 * in the tooltip). While the debugger follows a copy of the script at one of them, it has Yap's fragment highlight; a
 * statement just added or moved flashes.
 *
 * Every change is one undoable change made by the graph editor, which draws the node again after it.
 */
class SBangoYapEntryStatements : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoYapEntryStatements) {}
	SLATE_END_ARGS()

	/** How far a statement row starts in from the rows area's left (past half a pin, which is the node's edge). */
	static constexpr float StatementIndent = 12.0f;
	/** The gap between the controls hanging outside the node and the node's edge. */
	static constexpr float ControlsGap = 6.0f;
	/** The size of every hover control outside the node (a line's, an entry's: buttons and grab handle alike): its icon fills it. */
	static constexpr float RowButtonSize = 16.0f;
	/** The room between hover controls. */
	static constexpr float RowButtonSpacing = 2.0f;

	/**
	 * One of the buttons that hang outside a row, left of the node (as Yap's fragment controls): Yap's dark button,
	 * the icon IconSize square, in ContentPadding.
	 */
	static TSharedRef<SWidget> MakeRowControl(const FName& Icon, const FText& ToolTipText, TFunction<void()> OnClicked, bool bEnabled, float IconSize, const FMargin& ContentPadding = FMargin(3.0f));

	/**
	 * Adds a line (Say) or, in a Prompt, an option (AddPrompt) before At in entry Entry (its end: INDEX_NONE), said by
	 * the speaker of the nearest line. Null if statements can't be added.
	 */
	static TFunction<void()> MakeInsertAction(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 At = INDEX_NONE);

	/**
	 * A gap row (RowGapSpace tall) with its insert here: a + outside the node at the left, under the statements' grab
	 * handles (the row it's put in starts where the statements do), that calls OnInsert. Shown while the pointer's over
	 * the widget GetHoverOwner gives, or its node is selected; not while a row's dragged, nor while a game plays.
	 */
	static TSharedRef<SWidget> MakeInsertHereRow(TFunction<TSharedPtr<SWidget>()> GetHoverOwner, bool bInPrompt, TFunction<void()> OnInsert);

	/**
	 * A line or option dragged from another node of the same command, dropped before ToIndex in entry ToEntry of
	 * ToNode (this one): moved by its own node (MoveEntryStatementToNode), as one undoable change, its comment, block
	 * and wires going with it.
	 */
	static void MoveFromOtherNode(UEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, const class FBangoYapRowDragOp& Op);

	/** Must be made in MakeRowsArea (the statements' pins are placed there, at the rows' right ends: the node's edge). */
	void Construct(const FArguments& InArgs, const FBangoNodeDecoratorContext& Context, int32 InEntry);

private:
	TSharedRef<SWidget> MakeStatement(const FBangoNodeDecoratorContext& Context, int32 Index);
	/** A gap row's insert here: a + that inserts a statement before At (in the gap below statement At - 1). */
	TSharedRef<SWidget> MakeInsertHere(int32 At);
	/** The gap rows' + height (it overhangs the gap evenly, taking no room). */
	static constexpr float InsertButtonHeight = 12.0f;

	/** A new statement's text: a new line ID, said by the speaker of the line before it (or of any line in the node). */
	FString MakeNewStatement(const TCHAR* Command, int32 Index) const;
	/** A new statement's text: a new line ID, said by Target ("" when there's none, to be picked from the portrait). */
	static FString MakeStatementText(const TCHAR* Command, const FString& Target);
	/** The speaker to give a statement added to entry Entry: its last line's, else the nearest entry's. */
	static FString FindNewTarget(const FBangoNodeDecoratorContext& Context, int32 Entry);
	void Insert(const TCHAR* Command, int32 Index);
	void Remove(int32 Index);
	/** A line or option dragged here (from this entry or another of the node's): dropped before ToIndex in this entry (counted with it still where it was). */
	void DropStatement(int32 FromEntry, int32 FromIndex, int32 ToIndex);
	void SetDisabled(int32 Index, bool bDisabled);
	static void Report(bool bDone, const FString& Error);

	int32 Entry = 0;
	bool bPrompt = false;
	/** Statements in each entry (0 for entries not drawn in their rows), to move a statement across entries. */
	TArray<int32> StatementCounts;
	TArray<bool> EntryDraws;
	/** The speaker to give a new line: the last line's target as written. */
	FString NewTarget;
	/** Each statement's target as written (in this entry), for a statement inserted beside it. */
	TArray<FString> StatementTargets;

	TFunction<bool(int32, int32, const FString&, FString&)> InsertEntryStatement;
	TFunction<bool(int32, int32, FString&)> RemoveEntryStatement;
	TFunction<bool(int32, int32, int32, int32, FString&)> MoveEntryStatement;
	TFunction<bool(int32, int32, bool, FString&)> SetEntryStatementDisabled;
	/** The node it's in, for a line or option dragged here from another node. */
	TWeakObjectPtr<UEdGraphNode> GraphNode;
};
