#pragma once

#include "CoreMinimal.h"
#include "BangoNodeDecorator.h"

/**
 * Draws BangoYap's block commands' nodes (Speech, Prompts, Conversation) with the header of Yap's Flow dialogue node
 * under their fields (SBangoYapBlockHeader): Speech's run mode, config and progression settings, Prompts' config,
 * Conversation's name. The node leaves out the fields the header covers, but for any written as an expression.
 *
 * A Speech's or Prompts' slot entries (Bango v0.156; their rows, v0.157) are its rows area, under the header, the
 * node's whole width: a row per entry (SBangoYapEntryRow: slot, condition, ID, jump, flags), with its one line drawn
 * in it (SBangoYapEntryStatements), so these replace BangoScripts' own slot entry rows. With a plain block, each line
 * is its own node, wired from the block's Body.
 */
class FBangoYapBlockDecorator : public IBangoNodeDecorator
{
public:
	virtual TOptional<FText> GetTitle(const FBangoNodeDecoratorContext& Context) const override;
	virtual TOptional<FText> GetTooltip(const FBangoNodeDecoratorContext& Context) const override;
	/** The fields the header doesn't cover, then the header (SBangoYapBlockHeader). */
	virtual TSharedPtr<SWidget> MakeFieldsArea(const FBangoNodeDecoratorContext& Context) override;
	virtual bool HidesField(const FBangoNodeDecoratorContext& Context, int32 FieldIndex) const override;
	/** A Speech's or Prompts' entries, a row each (SBangoYapEntryRow::MakeRowsArea), when its block is a list of entries. */
	virtual TSharedPtr<SWidget> MakeRowsArea(const FBangoNodeDecoratorContext& Context) override;
	/** A Speech's and a Prompts' entries each hold one line, drawn in their rows (SBangoYapEntryStatements). */
	virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext& Context, int32 Entry) const override;
	/**
	 * A Speech's and a Prompts' node menu leaves BangoScripts' Entries section out: their rows add, move, disable and
	 * remove entries. The items for the entry right-clicked stay.
	 */
	virtual bool ShowsEntriesMenu(const FBangoNodeDecoratorContext& Context) const override;
	/** Nothing: an entry holds one line, so there's no insert-here + (BangoScripts' drag rows). */
	virtual FString MakeNewStatement(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 Index) const override;
	virtual FText GetInsertStatementTooltip(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 Index) const override;

	/** The commands drawn this way. */
	static const TArray<FString>& GetCommandNames();
};
