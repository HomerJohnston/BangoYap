#pragma once

#include "CoreMinimal.h"
#include "BangoYapNodeFields.h"
#include "Widgets/SCompoundWidget.h"

class SScrollBox;
class SEditableTextBox;
class UYapCharacterAsset;

/**
 * A speaker picker, as Yap's speaker menu: a search box, the project's characters (@HoJo: portrait, name) and the
 * level's other actors that can speak (a Bango Yap Character component, named by its Bango name). At its foot,
 * the speaker as script text, for what the list can't pick (an actor in another level, a variable).
 */
class SBangoYapCharacterPicker : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnPicked, const BangoYapEditor::FCharacterRef& /*Character*/);
	DECLARE_DELEGATE_OneParam(FOnScriptCommitted, const FString& /*Text*/);

	SLATE_BEGIN_ARGS(SBangoYapCharacterPicker) {}
		/** The speaker picked now (highlighted). */
		SLATE_ARGUMENT(BangoYapEditor::FCharacterRef, Current)
		/** The speaker as written, for the script box at the foot. */
		SLATE_ARGUMENT(FString, ScriptText)
		SLATE_EVENT(FOnPicked, OnPicked)
		SLATE_EVENT(FOnScriptCommitted, OnScriptCommitted)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** What the menu should focus when it opens. */
	TSharedPtr<SWidget> GetFocusWidget() const;

private:
	void RefreshList();
	TSharedRef<SWidget> MakeSpeakerRow(const BangoYapEditor::FLevelSpeaker& Speaker);

	BangoYapEditor::FCharacterRef Current;
	FString Filter;
	FOnPicked OnPicked;
	FOnScriptCommitted OnScriptCommitted;

	TSharedPtr<SScrollBox> List;
	TSharedPtr<SWidget> SearchBox;
};

/** Yap's mood menu: a grid of mood icons under each mood root, and Default (no mood). */
class SBangoYapMoodPicker : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnPicked, const FString& /*Mood: the tag's last part, or empty for none*/);

	SLATE_BEGIN_ARGS(SBangoYapMoodPicker) {}
		SLATE_ARGUMENT(FString, Current)
		SLATE_EVENT(FOnPicked, OnPicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeMoodButton(const FString& Mood, const FText& InToolTip);

	FString Current;
	FOnPicked OnPicked;
};
