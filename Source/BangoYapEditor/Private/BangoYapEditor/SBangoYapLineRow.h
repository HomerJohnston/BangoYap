#pragma once

#include "CoreMinimal.h"
#include "BangoYapFieldWriter.h"
#include "BangoYapLineTiming.h"
#include "BangoYapNodeFields.h"
#include "Widgets/SCompoundWidget.h"

class SComboButton;
struct FYapActiveLine;
class UTexture2D;
class UYapCharacterAsset;

/** What a line's node says, read from its fields (BangoYapNodeFields.h). */
struct FBangoYapLineData
{
	/** Say. */
	FString CommandName;

	/** The speaker (an entity); who it's said to is their speech focus. */
	BangoYapEditor::FSpeakerTarget Target;

	BangoYapEditor::FTextValue Text;
	/** What a prompt's player picks. */
	BangoYapEditor::FTextValue TitleText;

	/** The mood as written: a string's value (`Happy`), or the expression. */
	FString Mood;
	bool bMoodIsLiteral = true;

	/** TimeMode, Padding, Interruptible and Advance (stage 3). */
	BangoYapEditor::FSettingValue TimeMode;
	BangoYapEditor::FPaddingValue Padding;
	BangoYapEditor::FSettingValue Interruptible;
	BangoYapEditor::FSettingValue Advance;

	bool bPrompt = false;
	bool bDisabled = false;
	/** Whether the row draws the progression toggles over its text (an entry's line: no, its entry's header has them). */
	bool bShowsProgression = true;
	/**
	 * Whether the graph is zoomed out to Medium detail or further (the decorator context's IsZoomedOut, Bango v0.247):
	 * the speaker, text column (the ID badge, the play button, the title) and time bar are drawn plainly then. Unset
	 * (a drag picture): from the row's own scale.
	 */
	TFunction<bool()> IsZoomedOut;
	/** An alternate entry's line (the same slot as the entry above): its text and title boxes are darker. */
	bool bAlternate = false;

	/** The text and title boxes' background: darker for an alternate. */
	FLinearColor GetBoxColor() const;

	/** The node's layout and the target's text as written, for writing fields back. */
	FBangoNodeLayout Layout;
	FString TargetText;
	/** Sets a field (FBangoNodeDecoratorContext::SetFieldValue); unbound where the node can't be changed. */
	TFunction<bool(int32 FieldIndex, const FString& Value, FString& OutError)> SetFieldValue;
	/** The statement as written (the layout's fields are offsets into it). */
	FString NodeText;

	/**
	 * A line's node, or a statement's context (an entry's line: BangoScripts lays it out without the ID its entry line
	 * gives it). bPromptOption draws it as a prompt's option (its title shown).
	 */
	static FBangoYapLineData FromContext(const struct FBangoNodeDecoratorContext& Context, bool bPromptOption = false);

	/** Whether the row shows (and edits) a field, so the node can leave its own row out. */
	static bool RowCoversField(const struct FBangoNodeDecoratorContext& Context, int32 FieldIndex);
};

/**
 * A speaker's portrait as Yap's dialogue node draws it: the mood's portrait (or the default one) in a thick rounded
 * border of the character's colour. The character is the one the actor's Bango Yap Character component names, found in the
 * level open in the editor; shows what it can otherwise (@name, a variable).
 */
class SBangoYapPortrait : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoYapPortrait)
		: _PortraitSize(64)
		, _BorderSize(2)
		, _bBorder(true)
		, _bPrompt(false)
		, _bAlternate(false)
	{}
		SLATE_ARGUMENT(BangoYapEditor::FCharacterRef, Character)
		SLATE_ARGUMENT(FString, Mood)
		SLATE_ARGUMENT(int32, PortraitSize)
		SLATE_ARGUMENT(int32, BorderSize)
		/** False for a small portrait (the speaker picker's), with no border of its own. */
		SLATE_ARGUMENT(bool, bBorder)
		/** Prompts show the character's colour at full strength (Yap dims it on other nodes). */
		SLATE_ARGUMENT(bool, bPrompt)
		/** An alternate entry's line (the same slot as the entry above): its border is half as strong and half as saturated. */
		SLATE_ARGUMENT(bool, bAlternate)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	UYapCharacterAsset* GetCharacter() const;
	const FSlateBrush* GetPortraitBrush() const;
	FSlateColor GetBorderColor() const;
	FText GetLabel() const;
	FSlateColor GetLabelColor() const;
	FText GetPortraitToolTip() const;

	BangoYapEditor::FCharacterRef Character;
	/** Found once: looking moods up reads the speech configs. */
	FGameplayTag MoodTag;
	int32 PortraitSize = 64;
	bool bPrompt = false;
	bool bAlternate = false;

	/** The brush for the current portrait texture, kept in step with it as the asset changes. */
	mutable FSlateBrush PortraitBrush;
	mutable TWeakObjectPtr<UTexture2D> BrushTexture;
};

/**
 * One line of dialogue drawn like a fragment of Yap's Flow dialogue node (SFlowGraphNode_YapFragmentWidget): the mood
 * icon on the left, the speaker's portrait, the text box (with the line
 * ID at its foot), and the title text below it for a prompt entry.
 *
 * Stage 2: it edits what it shows: the portrait opens a speaker picker (the level's actors that can speak), the mood
 * icon opens the mood menu, and the text box opens the text editor (text, line ID, title text). Who a line is said to
 * is the speaker's speech focus (SetSpeechFocus), so the row doesn't show it. The node
 * leaves out the fields the row covers (RowCoversField), but keeps any written as an expression the row can't edit.
 *
 * Stage 3: the progression toggles (interruptible, advance) over the text box's top-right corner (the time settings
 * are in the text editor, as in Yap's, and shown by the time bar).
 *
 * Stage 4: under the row, Yap's time bar (SBangoYapTimeBar): the line's speech time and padding to scale, worked out
 * as YapBase will (BangoYapLineTiming), with a handle to drag the padding, and a marker while it plays in the editor.
 *
 * Stage 6: the line playing in a game in the editor is highlighted (as Yap's: white while it plays, yellow while it
 * waits to be advanced, fading after); problems (a speaker that isn't an actor, an unknown mood, a specified time with
 * no time) give the text box a red border, and its tooltip says what they are;
 * the line ID tag says whether the broker finds audio for it (and plays it when clicked); zoomed out, the row is
 * drawn plainly (SBangoYapDetailSwitch), as Yap's is.
 */
class SBangoYapLineRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoYapLineRow) {}
		SLATE_ARGUMENT(FBangoYapLineData, Data)
		/**
		 * Makes the line ID badge around the ID text (null widget for no key): an entry's line's, with its flags and
		 * jump. Unbound: the plain badge.
		 */
		SLATE_ARGUMENT(TFunction<TSharedRef<SWidget>(const TSharedRef<SWidget>&)>, MakeIDTag)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/**
	 * A line's progression toggles (interruptible, advance), on their own: for an entry's header, which shows its
	 * line's (FBangoYapLineData::bShowsProgression false on the line's row). Editable where the line is.
	 */
	static TSharedRef<SWidget> MakeProgressionFor(const FBangoYapLineData& LineData);

	/** Yap's sizes: 64 px portraits with a 2 px border, rows at least 72 px tall (the graph's snapping grid). */
	static constexpr int32 PortraitSize = 64;
	static constexpr int32 PortraitBorder = 2;
	static constexpr int32 RowHeight = 72;
	static constexpr int32 RowWidth = 360;
	/** The mood icon over the portrait's bottom-left corner, and how far it hangs past that corner (left and down). */
	static constexpr int32 MoodIconSize = 16;
	static constexpr int32 MoodIconOverhang = 2;
	/** The time bar's opacity when every time setting is the default (no time mode, no padding): barely there. */
	static constexpr float TimeBarDefaultOpacity = 0.2f;

private:
	/** The speaker's portrait (a button picking the speaker), with the mood icon over its bottom-left corner. */
	TSharedRef<SWidget> MakeSpeaker();
	/** The mood icon (a button picking the mood, when it can be edited). */
	TSharedRef<SWidget> MakeMoodIcon();
	/** The progression toggles (interruptible, advance), over the text box's top-right corner. */
	TSharedRef<SWidget> MakeProgression();
	TSharedRef<SWidget> MakeTextColumn();
	TSharedRef<SWidget> MakeDialogueText();
	TSharedRef<SWidget> MakeTitleText();
	/** The play button (shown only when the line has audio), then the line ID badge (MakeIDTag's, or the plain one). */
	TSharedRef<SWidget> MakeLineIDTag();
	TFunction<TSharedRef<SWidget>(const TSharedRef<SWidget>&)> MakeIDTag;
	TSharedRef<SWidget> MakeTimeBar();

	/** The line's timing. */
	const FBangoYapLineTiming& GetShownTiming() const;
	FLinearColor GetTimeBarColor() const;
	/** Seconds the line has played, if it's playing in a game in the editor (found by its line ID). */
	TOptional<float> GetPlaybackTime() const;

	// ---- Stage 6
	/** The line, if it's running in a game in the editor (found by its line ID). */
	const FYapActiveLine* FindActiveLine() const;
	FSlateColor GetHighlightColor() const;
	TSharedRef<SWidget> MakeHighlight();
	TSharedRef<SWidget> MakeErrorBorder();
	void FindProblems();
	FText GetDialogueToolTip() const;
	/** The line's audio, if the broker finds any. */
	UObject* GetShownAudio() const;
	TSharedRef<SWidget> MakeLowDetailSpeaker() const;

	FText GetDialogueText() const;
	FSlateColor GetDialogueTextColor() const;
	FText GetEmptyText() const;

	// ---- Editing
	bool CanEdit() const;
	/** Sets a field by its label, first filling any optional field before it that isn't there with nil. */
	bool SetField(const TCHAR* Label, const FString& Value);
	/**
	 * Sets several fields (label, script text), in the order they're written, then removes any nil left at the end
	 * (`Say(Text, nil, nil)` becomes `Say(Text)`). Stops at the first that's refused.
	 */
	bool SetFields(const TArray<BangoYapEditor::FFieldChange>& Changes);
	void SetTarget(const BangoYapEditor::FSpeakerTarget& Target);
	void ReportError(const FString& Error) const;

	TSharedRef<SWidget> MakeSpeakerMenu();
	TSharedRef<SWidget> MakeMoodMenu();
	TSharedRef<SWidget> MakeTextMenu();
	void CloseMenus();

	FBangoYapLineData Data;
	/** Writes the node's fields (BangoYapFieldWriter.h). */
	BangoYapEditor::FFieldWriter Writer;

	FBangoYapLineTiming Timing;

	/** What the broker finds for the line ID, when the row is made. */
	TWeakObjectPtr<UObject> LineAudio;

	/** What's wrong with the line, for the red border and the tooltip. */
	TArray<FText> Problems;

	/** When the line was last seen playing (for the highlight's fade). */
	mutable double LastPlayingTime = -1.0;

	TSharedPtr<SComboButton> SpeakerCombo;
	TSharedPtr<SComboButton> MoodCombo;
	TSharedPtr<SComboButton> TextCombo;
};
