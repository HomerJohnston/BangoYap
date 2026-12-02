#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

struct FBangoNodeDecoratorContext;

/**
 * The line of one slot entry of a Speech or Prompts (Bango v0.156: an entry is one Say, written on the entry's
 * own line), drawn in the entry's row (Bango v0.157, IBangoNodeDecorator::DrawsEntryStatements): an SBangoYapLineRow,
 * as the line's own node would be (it edits the line in place), a Prompts' option with its title. The entry's row drags it, with its entry.
 *
 * The line's comment is its tooltip; an error gives it a red outline (the error's in the tooltip). While the debugger
 * follows a copy of the script at it, it has Yap's fragment highlight; a line just added flashes. An entry without a
 * line (its command taken out) has a button to add one.
 *
 * Every change is one undoable change made by the graph editor, which draws the node again after it.
 */
class SBangoYapEntryStatements : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoYapEntryStatements) {}
	SLATE_END_ARGS()

	/** How far the line starts in from the node's edge, under its entry's header (the drag style's StatementIndent: the same). */
	static constexpr float StatementIndent = 12.0f;

	/**
	 * A new line for entry Entry: a Say with a new line ID, said by the speaker of the entry's line, else the nearest
	 * entry's before it, else after it. As written in an entry (no ID: the entry's is its first argument).
	 */
	static FString MakeNewStatementFor(const FBangoNodeDecoratorContext& Context, int32 Entry);

	/**
	 * What the rows' add button does: adds an entry (in the next slot, with a new ID: Context.AddEntry) with a new line
	 * in it, as one undoable change. Made now, as the context is gone by the time it's clicked; unbound if the node
	 * can't add entries.
	 */
	static TFunction<void()> MakeAddEntryWithLine(const FBangoNodeDecoratorContext& Context);

	/** Must be made in MakeRowsArea. */
	void Construct(const FArguments& InArgs, const FBangoNodeDecoratorContext& Context, int32 InEntry);

private:
	TSharedRef<SWidget> MakeLine(const FBangoNodeDecoratorContext& Context);
	TSharedRef<SWidget> MakeAddLine(const FBangoNodeDecoratorContext& Context);
	/** A new line's text: a new line ID, said by Target (as written: @name; empty: the level's first speaker, else nil). */
	static FString MakeStatementText(const FString& Target);
	/** The speaker to give a line added to entry Entry: its line's, else the nearest entry's. */
	static FString FindNewTarget(const FBangoNodeDecoratorContext& Context, int32 Entry);

	int32 Entry = 0;
	bool bPrompt = false;
};
