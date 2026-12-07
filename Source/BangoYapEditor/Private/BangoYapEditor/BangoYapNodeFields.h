#pragma once

#include "CoreMinimal.h"
#include "BangoGraphLayout.h"
#include "GameplayTagContainer.h"

struct FBangoNodeLayout;
struct FBangoNodeDecoratorContext;
class UYapCharacterAsset;

/**
 * Reading BangoYap's commands from a graph node: its fields hold script text (`@hojo`, `TEXT("XMS010", "Hello")`,
 * `"Happy"`, `MANUAL_TIME`), and these helpers turn that into what the node draws.
 */
namespace BangoYapEditor
{
	/** How a character is written in a field. */
	enum class ECharacterRefKind : uint8
	{
		/** Not there, or `nil`. */
		None,
		/** A character: `@HoJo` (a Yap character's ID) or `@elf` (an actor's Bango ID). Value is the name, without the @. */
		Entity,
		/** A variable (`hojo`): its value isn't known in the editor. */
		Variable,
		/** Anything else (an expression, or a string: characters aren't named by strings). */
		Other,
	};

	struct FCharacterRef
	{
		ECharacterRefKind Kind = ECharacterRefKind::None;
		/** The ID, the entity's name, the variable's name, or the expression as written. */
		FString Value;

		bool IsSet() const { return Kind != ECharacterRefKind::None; }
		/** How to show it when there's no character asset: `@elf`, `hojo`. */
		FString ToDisplayString() const;
	};

	/** A line's target: its speaker (who it's said to is the speaker's speech focus, set by SetSpeechFocus). */
	struct FSpeakerTarget
	{
		FCharacterRef Speaker;
		/** False if the text couldn't be read as a target at all (an array, say). */
		bool bValid = true;
	};

	/** Reads a target field's text. */
	FSpeakerTarget ParseSpeakerTarget(const FString& Text);

	/** Reads one character: `@elf`, `hojo`, `nil`. */
	FCharacterRef ParseCharacterRef(const FString& Text);

	/** Reads a string literal (`"Happy"`), with its escapes. False if Text isn't one. */
	bool ParseStringLiteral(const FString& Text, FString& OutValue);

	/** The index of the layout's field with this label ("Target", "Text", "Mood", ...), or INDEX_NONE. */
	int32 FindField(const FBangoNodeLayout& Layout, const TCHAR* Label);

	/** That field's text, trimmed, or empty if it isn't there (an optional argument not passed). */
	FString GetFieldText(const FBangoNodeLayout& Layout, const TCHAR* Label);

	/**
	 * A text field, read: the literal's source text and key, or the expression as written. A formatted line,
	 * `FormatText(TEXT("UXA010", "You have {0} coins."), _coins)`, reads as its pattern (bLiteral and bFormatted): its
	 * source and key are the pattern's (its key is the line's ID, as Bango::GetTextKey gives it while playing), and
	 * FormatValues keeps the values after it, so a change to the pattern is written back inside the same FormatText.
	 */
	struct FTextValue
	{
		/** The field has something in it. */
		bool bPresent = false;
		/** It's a text literal (TEXT, TEXT_NS, TEXT_INV), or FormatText of one; otherwise Source is the expression as written. */
		bool bLiteral = false;
		/** FormatText(literal, values...): Source and Key are the pattern's, and its placeholders are filled while playing. */
		bool bFormatted = false;
		/** TEXT_INV: no key, so no line ID and no audio. */
		bool bInvariant = false;
		FString Source;
		FString Key;
		/** The literal as read (its namespace and notes), to write back changed. */
		FBangoTextLiteral Literal;
		/** For bFormatted: the values after the pattern as written (`_coins, _total`), without the comma before them. */
		FString FormatValues;

		/** Script text for this field with its literal replaced by LiteralScript: inside FormatText(..., values) if it was formatted. */
		FString WrapLiteral(const FString& LiteralScript) const;
	};
	FTextValue ReadTextField(const FBangoNodeLayout& Layout, const TCHAR* Label);

	/**
	 * Reads `FormatText(<text literal>, values...)`: the literal as script text, and the values after it as written
	 * (without the comma). False if Text isn't a FormatText call whose first argument is a text literal.
	 */
	bool ParseFormatTextCall(const FString& Text, FBangoTextLiteral& OutPattern, FString& OutValues);

	/** The project's character with this ID (its Character ID, or its asset's name), loading it if need be. */
	UYapCharacterAsset* FindCharacter(FName CharacterID);

	/**
	 * The project character a reference names: the one on the Yap Character component of the open level's actor with
	 * that name, else the character asset with that ID (an actor with a Yap Character is named by its character ID,
	 * unless it has a Bango ID name; a name no actor has is a character ID while playing).
	 */
	UYapCharacterAsset* FindCharacter(const FCharacterRef& Ref);

	/**
	 * A speaker a line can name: a project character (`@HoJo`), or an actor in the editor's level with a Yap Character
	 * component, named as Bango names it (its Bango ID name, else its character ID).
	 */
	struct FLevelSpeaker
	{
		/** The name scripts write after the @. */
		FString EntityName;
		/** Its project character, if it has one (an NPC with a custom ID has none). */
		TWeakObjectPtr<UYapCharacterAsset> Character;
		/** For an actor in the level: its label in the editor; empty for a project character. */
		FString ActorLabel;
	};

	/** The level's actors that can speak (found again at most once a second). */
	TArray<FLevelSpeaker> GetLevelSpeakers();

	/** The level's speaker with this entity name, if there is one. */
	const FLevelSpeaker* FindLevelSpeaker(const FString& EntityName);

	/** Every speaker a line can name: the project's characters, then the level's other speakers, each name once. */
	TArray<FLevelSpeaker> GetSpeakerChoices();

	// ---- Writing (stage 2): what a field is set to, as script text

	/** Script text for a string: `"Hello \"you\""`. */
	FString MakeStringLiteral(const FString& Value);

	/** Script text for one character: `@elf`, a variable's name, or the expression as it was. */
	FString CharacterRefToScript(const FCharacterRef& Ref);

	/** Script text for a target: its speaker. */
	FString MakeTargetScript(const FSpeakerTarget& Target);

	/** True if the target can be shown and edited by the row alone (an entity, or nothing; no variables or expressions). */
	bool IsTargetEditableInRow(const FSpeakerTarget& Target);

	/**
	 * What to set an optional field to so that it's cleared: empty (which removes it, with its separators) if no field
	 * after it is there, otherwise `nil` (an argument can't be left out from the middle).
	 */
	FString GetClearValue(const FBangoNodeLayout& Layout, int32 FieldIndex);

	/** Every character asset in the project, by name. */
	TArray<UYapCharacterAsset*> GetAllCharacters();

	/**
	 * A new line ID in the project's form (Project Settings > Plugins > Yap > Line ID Format): `*` a random capital
	 * letter, `?` a random letter or digit, `#` a random digit (a node can't see the script's other IDs, so it can't
	 * count on from them).
	 */
	FString MakeLineID();

	/** The mood tag for a mood as scripts write it (the tag's last part under a speech config's mood root, or its full name). */
	FGameplayTag FindMoodTag(const FString& Mood);

	// ---- Line settings (stage 3): TimeMode, Padding, Interruptible and Advance

	/** A line's numbered settings, as Say takes them. */
	enum class ELineSetting : uint8
	{
		/** 1 text, 2 audio, 3 manual (the padding is the time), 4 none. */
		TimeMode,
		/** 1 interruptible, 2 forced. */
		Interruptible,
		/** 1 auto advance, 2 manual advance. */
		Advance,
		/** Speech's: 1 run all, 2 select one, 3 select random. */
		RunMode,
	};

	/** The field's label for a setting ("TimeMode", "Interruptible", "Advance", "RunMode"). */
	const TCHAR* GetSettingLabel(ELineSetting Setting);

	/** The highest value a setting takes (its values are 1 to this). */
	int32 GetSettingMax(ELineSetting Setting);

	/** A numbered setting as written in a field. */
	struct FSettingValue
	{
		enum class EKind : uint8
		{
			/** Not there, or nil: the speech's (or the speech config's). */
			Default,
			/** A number, or one of BangoYap's defines for one (Project Settings > Plugins > Bango Yap). */
			Value,
			/** Anything else (a variable, an expression, a name that isn't a define): only known while playing. */
			Expression,
		};
		EKind Kind = EKind::Default;
		/** 1.., for Value. */
		int32 Value = 0;
		/** The field's text as written. */
		FString Text;

		bool IsDefault() const { return Kind == EKind::Default; }
		bool Is(int32 InValue) const { return Kind == EKind::Value && Value == InValue; }
	};

	/** Reads a numbered setting's field: `TEXT_TIME`, `1`, `nil`, or an expression. */
	FSettingValue ReadSetting(const FBangoNodeLayout& Layout, ELineSetting Setting);

	/** Script text for a setting's value: its define's name (`FORCED`) if the project has one, else the number; 0: `nil`. */
	FString MakeSettingScript(ELineSetting Setting, int32 Value);

	/** The define's name for a setting's value, or empty if the project has none. */
	FString GetSettingDefineName(ELineSetting Setting, int32 Value);

	/** A line's Padding, as written in its field. */
	struct FPaddingValue
	{
		/** Not there, or nil: the speech config's. */
		bool bSet = false;
		/** Written as something other than a number (only known while playing). */
		bool bExpression = false;
		float Value = 0.0f;
		/** The field's text as written. */
		FString Text;
	};
	FPaddingValue ReadPadding(const FBangoNodeLayout& Layout);

	/** Script text for a number of seconds: `0.5`, `-0.25`, `2.0` (always with a decimal point: Padding is a double). */
	FString MakeSecondsScript(float Seconds);
}
