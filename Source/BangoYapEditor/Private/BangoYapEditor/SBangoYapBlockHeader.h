#pragma once

#include "CoreMinimal.h"
#include "BangoYapFieldWriter.h"
#include "BangoYapNodeFields.h"
#include "Widgets/SCompoundWidget.h"

class SComboButton;
class UEdGraphNode;
struct FBangoNodeDecoratorContext;

/**
 * An entry with no condition whose Say: / Show: button was clicked: its row reads Skip if / Hide if while its condition
 * box is typed in, and what's typed is written wrapped in !( ). Nothing is written until then (BangoScripts refuses an
 * empty `!()`), so leaving the box empty leaves the entry with no condition. Shared by the row's button and its
 * condition box's writer.
 */
struct FBangoYapPendingSense
{
	bool bSkip = false;
	/** Whether the box has had keyboard focus since the click (it gets it a frame later); once it loses it, bSkip is off. */
	bool bSawFocus = false;
	double ClickTime = 0.0;
};

/** Which block command a header is for. */
enum class EBangoYapBlockKind : uint8
{
	Speech,
	Prompt,
	Conversation,
};

/** What a block command's node says, read from its fields. */
struct FBangoYapBlockData
{
	EBangoYapBlockKind Kind = EBangoYapBlockKind::Speech;
	bool bDisabled = false;

	/** Prompts: written as Prompts(DEFERRED): it queues its options for RunQueuedPrompts(). */
	bool bDeferred = false;
	/** Prompts: its Mode is something the header can't show (a variable, an expression). */
	bool bModeExpression = false;

	/** Speech: RunMode, Interruptible, Advance. */
	BangoYapEditor::FSettingValue RunMode;
	BangoYapEditor::FSettingValue Interruptible;
	BangoYapEditor::FSettingValue Advance;

	/**
	 * Speech and Prompt: Config. Conversation: Name. A string's value (bNameIsLiteral), or the expression as written;
	 * empty: not there or nil (the project's default config, no name).
	 */
	FString Name;
	bool bNameIsLiteral = true;

	BangoYapEditor::FFieldWriter Writer;

	/** Speech, Prompt or Conversation (other commands: unset). */
	static TOptional<EBangoYapBlockKind> GetKind(const FString& CommandName);

	static FBangoYapBlockData FromContext(const FBangoNodeDecoratorContext& Context);

	/** Whether the header shows (and edits) a field, so the node can leave its own row out. */
	static bool HeaderCoversField(const FBangoNodeDecoratorContext& Context, int32 FieldIndex);

	/** The field Name is read from: "Config", or "Name" for a Conversation. */
	const TCHAR* GetNameLabel() const;
};

/**
 * The header of Yap's Flow dialogue node (SFlowGraphNode_YapDialogueWidget::CreateContentHeader), for BangoYap's
 * block commands, under their fields:
 *
 * - Speech: "Talk" (Yap's talk mode title), the sequencing button (Run All / Select One / Select Random: click to
 *   go on to the next), the config on the right (Yap's group label; click for the project's speech configs), and
 *   the progression toggles for the speech's interruptible and advance settings.
 * - Prompts: "Prompts" and its config.
 * - Conversation: "Conversation" and its name (click to type it).
 *
 * Fields written as expressions are shown (in yellow) but left for the node's own fields to edit.
 */
class SBangoYapBlockHeader : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoYapBlockHeader) {}
		SLATE_ARGUMENT(FBangoYapBlockData, Data)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** As the line rows (SBangoYapLineRow::RowWidth). */
	static constexpr int32 HeaderWidth = 360;

private:
	TSharedRef<SWidget> MakeKindLabel();
	TSharedRef<SWidget> MakeSequencingButton();
	TSharedRef<SWidget> MakeConfigButton();
	TSharedRef<SWidget> MakeConfigMenu();
	TSharedRef<SWidget> MakeNameBox();

	bool SetFields(const TArray<BangoYapEditor::FFieldChange>& Changes);

	FBangoYapBlockData Data;
	TSharedPtr<SComboButton> ConfigCombo;
};

/**
 * One slot entry's row of a Speech or Prompts (Bango v0.156: `01 @Santa Say(TEXT("XMS040", ...)) -> label if (cond) <once>`;
 * its rows, v0.157), on Yap's dark rounded panel: the slot's number in a badge (in the run mode's colour; a prompt's
 * in Yap's title colour; a fallback's grey; fainter for an alternate in the same slot as the entry above; type in it
 * to move the entry to another slot), the Say if / Skip if button and the condition box (the graph editor's own, from
 * FBangoNodeDecoratorContext::MakeEntryConditionWidget: typing, Tab, the hint Always, the red outline for an error);
 * under them, the entry's ID (its line's text key; faint, selectable to copy), its jump (`-> label`, typed) and its flags (once, show once,
 * fallback: click to toggle). The entry's line is drawn under the row (SBangoYapEntryStatements).
 *
 * While the debugger follows a copy of the script with the block open: a row whose entry didn't pass is dimmed, and
 * the running one has Yap's fragment highlight. A disabled entry is dimmed too.
 */
class SBangoYapEntryRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoYapEntryRow)
		: _Entry(0)
		, _Slot(1)
		, _bContinuesSlot(false)
		, _Flags(0)
		, _bDisabled(false)
		, _bHasDebug(false)
		, _bDebugPassed(true)
		, _bDebugRunning(false)
	{}
		SLATE_ARGUMENT(FBangoYapBlockData, Data)
		SLATE_ARGUMENT(int32, Entry)
		/** Its slot's number; whether the entry above is in the same slot (this one's an alternate). */
		SLATE_ARGUMENT(int32, Slot)
		SLATE_ARGUMENT(bool, bContinuesSlot)
		/**
		 * Its ID as shown: its line's text key (an entry keyed by its text, Bango request 19), else `ID:number`; empty
		 * for a line with no key (shown red: it needs one). Then its `-> label` (empty for none) and its flags
		 * (Bango::GraphEntryOnce, ...).
		 */
		SLATE_ARGUMENT(FString, IdText)
		SLATE_ARGUMENT(FString, Goto)
		SLATE_ARGUMENT(uint8, Flags)
		SLATE_ARGUMENT(TSharedPtr<SWidget>, ConditionWidget)
		/** Its line's progression toggles (SBangoYapLineRow::MakeProgressionFor), beside the condition; null: none. */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, ProgressionWidget)
		/** The condition as written (empty: always), for the Say if / Skip if button. */
		SLATE_ARGUMENT(FString, ConditionText)
		/** Each one undoable change (a refused one says why); unbound: not editable here. */
		SLATE_ARGUMENT(TFunction<void(const FString&)>, SetCondition)
		/** With no condition: what the button's click sets, and the condition box's writer reads; null: the click does nothing. */
		SLATE_ARGUMENT(TSharedPtr<FBangoYapPendingSense>, PendingSense)
		/** Sets the slot; false if it's refused. */
		SLATE_ARGUMENT(TFunction<bool(int32)>, SetSlot)
		/** Its node, so Enter in its slot badge can go on to the next entry's (unset: it doesn't). */
		SLATE_ARGUMENT(TWeakObjectPtr<UEdGraphNode>, GraphNode)
		SLATE_ARGUMENT(TFunction<void(const FString&)>, SetGoto)
		SLATE_ARGUMENT(TFunction<void(uint8, bool)>, SetFlag)
		SLATE_ARGUMENT(bool, bDisabled)
		SLATE_ARGUMENT(bool, bHasDebug)
		SLATE_ARGUMENT(bool, bDebugPassed)
		SLATE_ARGUMENT(bool, bDebugRunning)
		/**
		 * Whether the graph is zoomed out (the context's IsZoomedOut, Bango v0.247): the slot number, condition and
		 * progression are drawn plainly, and the Say if / Skip if button is left out (its space kept). Unset: never.
		 */
		SLATE_ARGUMENT(TFunction<bool()>, IsZoomedOut)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** How a condition reads to the Say if / Skip if button: wrapped whole in ( ), and with a leading ! on that. */
	enum class EConditionSense : uint8 { None, SayIf, SkipIf };
	/**
	 * `!( ... )`: SkipIf; `( ... )`: SayIf (the parentheses wrapping the whole condition, ignoring spaces around it and
	 * after the !); anything else: None (no button).
	 */
	static EConditionSense GetConditionSense(const FString& Condition);
	/** The condition with its sense switched: the leading ! taken off a SkipIf, put on a SayIf. Unchanged for None. */
	static FString ToggleConditionSense(const FString& Condition);
	/** What's inside the parentheses of a SayIf or SkipIf condition (trimmed); the condition itself for None. */
	static FString GetConditionInner(const FString& Condition);
	/** The Say if / Skip if button for Condition (a Prompt's option: Show if / Hide if; the null widget when it reads as neither). */
	static TSharedRef<SWidget> MakeSenseButton(const FString& Condition, const TFunction<void(const FString&)>& SetCondition, bool bPrompt, const TSharedPtr<SWidget>& ConditionWidget = nullptr, const TSharedPtr<FBangoYapPendingSense>& PendingSense = nullptr);

	/**
	 * A Speech's or Prompts' rows area (IBangoNodeDecorator::MakeRowsArea): a row per entry (MakeRow), then a button
	 * to add an entry with a new line. Must be made in MakeRowsArea.
	 */
	static TSharedRef<SWidget> MakeRowsArea(const struct FBangoNodeDecoratorContext& Context);

	/**
	 * Entry Entry's row, the rows area's whole width, in one of BangoScripts' drag rows (SBangoEntryDragRow): its header
	 * (an SBangoYapEntryRow; the drag row puts the entry's controls on it, outside the node: its disable toggle and grab
	 * handle), then its line (SBangoYapEntryStatements). An entry that isn't one line (drawn as nodes) keeps its pin.
	 */
	static TSharedRef<SWidget> MakeRow(const struct FBangoNodeDecoratorContext& Context, int32 Entry);

	/** The badge and condition alone. */
	static TSharedRef<SWidget> Make(const struct FBangoNodeDecoratorContext& Context, int32 Entry);

	/** Makes an entry's line's ID badge around its ID text (SBangoYapLineRow's MakeIDTag). */
	using FMakeLineBadge = TFunction<TSharedRef<SWidget>(const TSharedRef<SWidget>& IDText)>;

	/**
	 * For its line's ID badge: the ID, the entry's flags (once, show once, fallback: `...`, `once | fallback`) and its
	 * jump (`->` and the label's box), the whole badge a button opening the flags' dropdown. Each change is the
	 * context's SetEntryFlag or SetEntryGoto.
	 */
	static FMakeLineBadge MakeLineBadgeMaker(const struct FBangoNodeDecoratorContext& Context, int32 Entry);

	/**
	 * The entry's jump: BangoScripts' jump tag (`Context.MakeEntryJumpTag`, as a Then pin's), to put at the right end of
	 * its header row: it hangs outside the node's right edge (GotoOutsideGap past it), growing rightwards with longer
	 * labels, and its goto line starts at it. A Speech's entry with no jump: the null widget (one is written in the
	 * text editor); a Prompts' option always has one (empty: the faint pill, to type a label into).
	 */
	static TSharedRef<SWidget> MakeGotoBadge(const struct FBangoNodeDecoratorContext& Context, int32 Entry);

	/**
	 * The entry's flag toggles (once, the command's own flags, fallback where the entry can be one), one under another,
	 * as BangoScripts' once badge on a call's node: a small dark badge with the flag's icon, bright when on, dim when
	 * off; click to turn it on or off. To put at the right end of its line, its top at the line's: they hang outside the
	 * node's right edge (GotoOutsideGap past it), in line with the jump's tag. One that's on always shows; one that's
	 * off only while the node is selected.
	 */
	static TSharedRef<SWidget> MakeFlagBadges(const struct FBangoNodeDecoratorContext& Context, int32 Entry);

	/**
	 * Content, hung outside the right end of the area it's put in (fill the slot with it): its left edge GotoOutsideGap
	 * past that end, growing rightwards; vertically at the area's top (VerticalAnchor 0) or middle (0.5).
	 */
	static TSharedRef<SWidget> HangOutside(const TSharedRef<SWidget>& Content, float VerticalAnchor);

	/** How far outside the node's right edge the jump's badge starts. */
	static constexpr float GotoOutsideGap = 3.0f;

	/** What's shown under the pointer while entry Entry is dragged: its header (the condition as text) and its line. */
	static TFunction<TSharedRef<SWidget>()> MakeDragVisual(const struct FBangoNodeDecoratorContext& Context, int32 Entry);
};
