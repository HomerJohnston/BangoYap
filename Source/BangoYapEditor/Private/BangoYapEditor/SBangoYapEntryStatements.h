#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

struct FBangoNodeDecoratorContext;

/**
 * The lines or options of one entry of a Speech or Prompt, drawn in the entry's row (Bango v0.143,
 * IBangoNodeDecorator::DrawsEntryStatements) rather than as nodes wired from its pin: each statement is an
 * SBangoYapLineRow, as its own node would be (it edits the line in place), in one of BangoScripts' drag rows
 * (SBangoEntryDragRow), which drags it and draws its controls outside the node at its left while the node is selected
 * (its grab handle, with its disable toggle on its middle) and the insert-here + in the gap below it (what it adds is
 * the decorator's: MakeNewStatementFor). An AddPrompt's output pin (to its block) is at its right end, on the node's
 * edge (Bango v0.144, MakePinWidget). A line's child-safe toggle (in its row) makes it a SayM.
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

	/** How far a statement row starts in from the node's edge (the drag style's StatementIndent: the same). */
	static constexpr float StatementIndent = 12.0f;

	/**
	 * What an insert-here + adds before statement Index of entry Entry (IBangoNodeDecorator::MakeNewStatement): a line
	 * (Say) or, in a Prompt, an option (AddPrompt) with a new line ID, said by the speaker of the statement before it,
	 * else the one after it, else the nearest in the node.
	 */
	static FString MakeNewStatementFor(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 Index);

	/** Must be made in MakeRowsArea (the statements' pins are placed there, at the rows' right ends: the node's edge). */
	void Construct(const FArguments& InArgs, const FBangoNodeDecoratorContext& Context, int32 InEntry);

private:
	TSharedRef<SWidget> MakeStatement(const FBangoNodeDecoratorContext& Context, int32 Index);
	/** A new statement's text: a new line ID, said by Target ("" when there's none, to be picked from the portrait). */
	static FString MakeStatementText(const TCHAR* Command, const FString& Target);
	/** The speaker to give a statement added to entry Entry: its last line's, else the nearest entry's. */
	static FString FindNewTarget(const FBangoNodeDecoratorContext& Context, int32 Entry);

	int32 Entry = 0;
	bool bPrompt = false;
};
