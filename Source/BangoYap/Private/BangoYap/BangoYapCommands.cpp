// BangoYap's Bango commands (BangoYap Design, in the project): dialogue written in scripts, played by YapBase.
//
//   Speech(RunMode, Config, Interruptible, Advance) { 01 @Guy Say(TEXT("AAA001", "Hi.")); ... }   lines, by slot entries
//   @speaker Say(Text, Mood, TimeMode, Padding, Interruptible, Advance, TitleText);       an entry's line (its text's
//       key is the entry's ID), in a Speech's or Prompts' entries; or in an ordinary Speech block, or on its own
//   Conversation(Name) { ... }                                      speech in it is the conversation's
//   Prompts(Mode, Config) { 01 @Guy Say(TEXT("AAA002", "Who are you?")) -> who; ... }   the player picks one of its slots' lines
//   Prompts(DEFERRED) { ... } ... RunQueuedPrompts();             several blocks queue options; then one prompt shows them all
//
// Slot entries (Bango v0.156): an entry is one line, `<slot> Speaker Say(TEXT("KEY", ...)) [-> label] [if (...)] [<once>]`,
// its ID its text's key (Bango request 19: no `ID:`, and an entry's text must have a key); each slot's candidate
// is its first eligible entry. A Speech plays each slot's candidate in turn (run all), the
// first (select one), or one eligible entry at random (select random); Prompts shows each slot's candidate, watched,
// and runs the one picked: its speaker says it, then its `->` jumps.
//   @character SetSpeechFocus(@other);                              who the character talks to (saved)
//   @character ClearSpeechFocus();                                  they talk to no one
//   GetSpeechFocus(@character) -> entity                            who they talk to (nil: no one)
//
// A character is an entity: an actor with a Yap Character component (@HoJo: named by its character ID, or by its
// Bango ID name if it has one), or a name no actor has, looked up as a character's ID (a narrator).
// A line is directed at its speaker's speech focus (SetSpeechFocus), taken when the line starts and kept with it. There's one text per line: a child-safe version
// is a localization (English to a child-safe English, say), not a second text. Numbered settings start at 1; nil or
// left out is the default, and 0 is an error.
//
// Everything a command needs after its Start is kept as Bango values (its latent state, or its block's state), so a
// script saved in the middle of a line, a prompt or a conversation carries on from there when it's loaded: the line
// starts again from how far it had played. Those values are texts, one per field (a localized text stays one, so it
// still translates; everything else is a culture-invariant text of its string).

#include "BangoYapCommands.h"

#include "Bango.h"
#include "BangoCommand.h"
#include "BangoGlobalsSubsystem.h"
#include "BangoLog.h"
#include "BangoText.h"
#include "BangoTypes.h"
#include "BangoYap/BangoYapLog.h"
#include "YapBase/YapCharacterComponent.h"
#include "BangoYap/BangoYapSubsystem.h"
#include "Engine/World.h"
#include "Internationalization/Text.h"
#include "BangoActorRegistry.h"
#include "GameFramework/Actor.h"
#include "YapBase/YapCharacterAsset.h"
#include "YapBase/YapCharacterManager.h"
#include "YapBase/YapSettings.h"
#include "YapBase/YapSpeechConfig.h"
#include "YapBase/YapSubsystem.h"

namespace BangoYapPrivate
{
	static const TCHAR* Category = TEXT("Yap");

	enum class ERunMode : int32
	{
		RunAll = 1,
		SelectOne = 2,
		SelectRandom = 3,
	};

	// ============================================================================================
	// Fields: a record kept as a Bango text[]

	using FFields = TArray<FText>;

	static FText ToField(const FString& String) { return FText::FromString(String); }
	static FText ToField(int32 Number) { return FText::FromString(FString::FromInt(Number)); }
	static FText ToField(float Number) { return FText::FromString(FString::SanitizeFloat(Number)); }
	static FText ToField(bool bValue) { return FText::FromString(bValue ? TEXT("1") : TEXT("0")); }

	static FString FieldString(const FFields& Fields, int32 Index) { return Fields.IsValidIndex(Index) ? Fields[Index].ToString() : FString(); }
	static FText FieldText(const FFields& Fields, int32 Index) { return Fields.IsValidIndex(Index) ? Fields[Index] : FText::GetEmpty(); }
	static int32 FieldInt(const FFields& Fields, int32 Index) { return FCString::Atoi(*FieldString(Fields, Index)); }
	static float FieldFloat(const FFields& Fields, int32 Index) { return FCString::Atof(*FieldString(Fields, Index)); }
	static bool FieldBool(const FFields& Fields, int32 Index) { return FieldInt(Fields, Index) != 0; }

	static FBangoValue FieldsToValue(const FFields& Fields)
	{
		TArray<FBangoValue> Values;
		Values.Reserve(Fields.Num());
		for (const FText& Field : Fields)
		{
			Values.Add(FBangoValue::MakeText(Field));
		}
		return FBangoValue::MakeArray(FBangoType::Text(), Values);
	}

	static bool ValueToFields(const FBangoValue& Value, FFields& OutFields)
	{
		OutFields.Reset();
		if (Value.IsNil() || !(Value.GetType() == FBangoType::ArrayOf(EBangoBaseType::Text)))
		{
			return false;
		}
		for (const FBangoValue& Element : Value.GetArray())
		{
			OutFields.Add(Element.IsNil() ? FText::GetEmpty() : Element.GetText());
		}
		return true;
	}

	/** A block's state: rows of fields (a text[][]). Row 0 is the block's own; the rest are its lines or entries. */
	static FBangoValue RowsToValue(const TArray<FFields>& Rows)
	{
		TArray<FBangoValue> Values;
		Values.Reserve(Rows.Num());
		for (const FFields& Row : Rows)
		{
			Values.Add(FieldsToValue(Row));
		}
		return FBangoValue::MakeArray(FBangoType::ArrayOf(EBangoBaseType::Text), Values);
	}

	static bool ValueToRows(const FBangoValue& Value, TArray<FFields>& OutRows)
	{
		OutRows.Reset();
		if (Value.IsNil() || !(Value.GetType() == FBangoType::ArrayOf(EBangoBaseType::Text, 2)))
		{
			return false;
		}
		for (const FBangoValue& Element : Value.GetArray())
		{
			FFields& Row = OutRows.AddDefaulted_GetRef();
			ValueToFields(Element, Row);
		}
		return OutRows.Num() > 0;
	}

	// ============================================================================================
	// A line (a speech line, or a prompt entry)

	struct FLineRecord
	{
		/** The speaker's entity name, and who it's said to (the speaker's focus when it started), as entity names. */
		FString Speaker;
		FString DirectedAt;
		FString LineID;
		FText Text;
		FText TitleText;
		FString Mood;
		int32 TimeMode = 0;
		bool bHasPadding = false;
		float Padding = 0.0f;
		int32 Interruptible = 0;
		int32 Advance = 0;
		FString ConfigName;
		FString ConversationID;
		FString ConversationName;
		/** Set once YapBase is playing it. */
		FString SpeechHandle;
		float Elapsed = 0.0f;

		FFields ToFields() const
		{
			return {
				ToField(Speaker), ToField(DirectedAt), ToField(LineID), Text, TitleText, ToField(Mood),
				ToField(TimeMode), ToField(bHasPadding), ToField(Padding), ToField(Interruptible), ToField(Advance),
				ToField(ConfigName), ToField(ConversationID), ToField(ConversationName), ToField(SpeechHandle),
				ToField(Elapsed),
			};
		}

		void FromFields(const FFields& Fields)
		{
			Speaker = FieldString(Fields, 0);
			DirectedAt = FieldString(Fields, 1);
			LineID = FieldString(Fields, 2);
			Text = FieldText(Fields, 3);
			TitleText = FieldText(Fields, 4);
			Mood = FieldString(Fields, 5);
			TimeMode = FieldInt(Fields, 6);
			bHasPadding = FieldBool(Fields, 7);
			Padding = FieldFloat(Fields, 8);
			Interruptible = FieldInt(Fields, 9);
			Advance = FieldInt(Fields, 10);
			ConfigName = FieldString(Fields, 11);
			ConversationID = FieldString(Fields, 12);
			ConversationName = FieldString(Fields, 13);
			SpeechHandle = FieldString(Fields, 14);
			Elapsed = FieldFloat(Fields, 15);
		}
	};

	/** A Speech block's own row. */
	struct FSpeechHeader
	{
		int32 RunMode = (int32)ERunMode::RunAll;
		FString ConfigName;
		int32 Interruptible = 0;
		int32 Advance = 0;
		FString ConversationID;
		FString ConversationName;
		/** Select random: the row of the line chosen to play, or 0. */
		int32 RunningRow = 0;
		/** The block is a list of slot entries: the Speech chooses them, and their lines just play. */
		bool bEntries = false;

		FFields ToFields() const
		{
			return { ToField(RunMode), ToField(ConfigName), ToField(Interruptible), ToField(Advance), ToField(ConversationID), ToField(ConversationName), ToField(RunningRow), ToField(bEntries) };
		}

		void FromFields(const FFields& Fields)
		{
			RunMode = FieldInt(Fields, 0);
			ConfigName = FieldString(Fields, 1);
			Interruptible = FieldInt(Fields, 2);
			Advance = FieldInt(Fields, 3);
			ConversationID = FieldString(Fields, 4);
			ConversationName = FieldString(Fields, 5);
			RunningRow = FieldInt(Fields, 6);
			bEntries = FieldBool(Fields, 7);
		}
	};

	/** A Prompts block's state (its only row). */
	struct FPromptHeader
	{
		FString ConfigName;
		FString ConversationID;
		FString ConversationName;
		FString PromptHandle;
		/** 0: not shown yet. 1: waiting for the player. 2: the picked entry runs (its Say sees this). */
		int32 Phase = 0;
		int32 ChosenRow = 0;
		/** Not used since slot entries (kept so older saves read). */
		bool bEntries = false;

		FFields ToFields() const
		{
			return { ToField(ConfigName), ToField(ConversationID), ToField(ConversationName), ToField(PromptHandle), ToField(Phase), ToField(ChosenRow), ToField(bEntries) };
		}

		void FromFields(const FFields& Fields)
		{
			ConfigName = FieldString(Fields, 0);
			ConversationID = FieldString(Fields, 1);
			ConversationName = FieldString(Fields, 2);
			PromptHandle = FieldString(Fields, 3);
			Phase = FieldInt(Fields, 4);
			ChosenRow = FieldInt(Fields, 5);
			bEntries = FieldBool(Fields, 6);
		}
	};

	// ============================================================================================
	// Helpers

	static UYapSubsystem* GetYap(const FBangoCommandCall& Call)
	{
		return Call.WorldContext ? UYapSubsystem::Get(Call.WorldContext) : nullptr;
	}

	static UBangoYapSubsystem* GetBangoYap(const FBangoCommandCall& Call)
	{
		return Call.WorldContext ? UBangoYapSubsystem::Get(Call.WorldContext) : nullptr;
	}

	static const TCHAR* NoYapError = TEXT("Yap isn't running here (it only runs in game and Play In Editor worlds).");

	/** Argument Index, or null if it wasn't given or is nil. */
	static const FBangoValue* Arg(const FBangoCommandCall& Call, int32 Index)
	{
		return (Call.Args.IsValidIndex(Index) && !Call.Args[Index].IsNil()) ? &Call.Args[Index] : nullptr;
	}

	/** A numbered setting: nil or left out is 0 (the default); otherwise it must be from 1 to Max. */
	static bool ReadSetting(const FBangoCommandCall& Call, int32 Index, int32 Max, const TCHAR* Name, int32& OutValue, FString& OutError)
	{
		OutValue = 0;
		const FBangoValue* Value = Arg(Call, Index);
		if (!Value)
		{
			return true;
		}

		const int32 Number = Value->GetInt();
		if (Number < 1 || Number > Max)
		{
			OutError = FString::Printf(TEXT("%s must be from 1 to %d, or nil for the default, but it's %d."), Name, Max, Number);
			return false;
		}

		OutValue = Number;
		return true;
	}

	static FString ReadString(const FBangoCommandCall& Call, int32 Index)
	{
		const FBangoValue* Value = Arg(Call, Index);
		return Value ? Value->GetString() : FString();
	}

	/**
	 * The line's ID: its text's key, or for a formatted text (FormatText(TEXT("UXA010", "{0} coins"), _coins)) its
	 * pattern's key. Empty for a text with no key (TEXT_INV, ToText, or formatted from one).
	 */
	static FString GetLineID(const FText& Text)
	{
		FString Key;
		Bango::GetTextKey(Text, Key);
		return Key;
	}

	// ---- Characters: entities
	//
	// A speaker is an entity (@HoJo): an actor with a Yap Character component (YapBase's UYapCharacterComponent; named
	// by its character ID unless it has a Bango ID name: BangoYapEntities.h), or a name no actor has, looked up as a
	// character ID (a narrator, a voice on the phone). Kept (in a line's saved state, and in speech focus) by entity name, which Bango
	// keeps through saving and loading; found again, as a character ID and an actor, each time a line starts.

	/** A speaker found: its character ID, and its actor (null for a character with none). */
	struct FResolvedSpeaker
	{
		FName CharacterID;
		AActor* Actor = nullptr;
	};

	/** The entity name in a value that should be a character (What says which, for errors: "The speaker"). */
	static bool ValueToEntityName(const FBangoValue& Value, const TCHAR* What, FName& OutName, FString& OutError)
	{
		if (Value.IsNil())
		{
			OutError = FString::Printf(TEXT("%s is nil."), What);
			return false;
		}
		if (Value.GetType() != FBangoType::Entity())
		{
			OutError = FString::Printf(TEXT("%s is a %s: it should be a character (an entity, @name)."), What, *Value.GetType().ToString());
			return false;
		}
		OutName = Value.GetEntity();
		return true;
	}

	/** The character and actor an entity name stands for now (None: no one). */
	static bool ResolveSpeaker(const FBangoCommandCall& Call, FName EntityName, const TCHAR* What, FResolvedSpeaker& OutSpeaker, FString& OutError)
	{
		OutSpeaker = FResolvedSpeaker();
		if (EntityName.IsNone())
		{
			return true;
		}

		UBangoActorRegistry* Registry = Call.WorldContext ? UBangoActorRegistry::Get(Call.WorldContext) : nullptr;
		if (UObject* Object = Registry ? Registry->FindEntity(EntityName) : nullptr)
		{
			AActor* Actor = Cast<AActor>(Object);
			if (!Actor)
			{
				if (const UActorComponent* Component = Cast<UActorComponent>(Object))
				{
					Actor = Component->GetOwner();
				}
			}
			UYapCharacterComponent* Character = UYapCharacterComponent::FindOn(Actor);
			if (!Character)
			{
				OutError = FString::Printf(TEXT("%s (%s) has no Yap Character component, so it isn't a character."), What, *Bango::GetEntityDisplayName(EntityName));
				return false;
			}
			// An identity with no ID of its own (an NPC with only a Character Definition) is the character its entity name names.
			OutSpeaker.CharacterID = Character->EnsureRegistered(EntityName);
			if (OutSpeaker.CharacterID.IsNone())
			{
				OutError = FString::Printf(TEXT("%s (%s) has no character ID: give its Yap Character a character or a custom ID."), What, *Bango::GetEntityDisplayName(EntityName));
				return false;
			}
			OutSpeaker.Actor = Actor;
			return true;
		}

		// No actor: a character with that ID can still speak (a narrator, a voice on the phone).
		UYapCharacterManager* Characters = Call.WorldContext ? UYapCharacterManager::Get(Call.WorldContext) : nullptr;
		FString LookUpError;
		if (const UYapCharacterAsset* Character = Characters ? Characters->LookUpCharacter(EntityName, LookUpError) : nullptr)
		{
			OutSpeaker.CharacterID = Character->GetCharacterID();
			return true;
		}

		OutError = FString::Printf(TEXT("%s (%s) isn't here, and isn't a Yap character's ID, so it can't speak."), What, *Bango::GetEntityDisplayName(EntityName));
		return false;
	}

	/** The speaker (the line's target, an entity), and who it's said to: the speaker's speech focus, as it is now. */
	static bool ReadSpeaker(const FBangoCommandCall& Call, FLineRecord& Line, FString& OutError)
	{
		if (!Call.bHasTarget)
		{
			OutError = TEXT("The line has no speaker.");
			return false;
		}

		FName Speaker;
		FResolvedSpeaker Resolved;
		if (!ValueToEntityName(Call.Target, TEXT("The speaker"), Speaker, OutError)
			|| !ResolveSpeaker(Call, Speaker, TEXT("The speaker"), Resolved, OutError))
		{
			return false;
		}
		Line.Speaker = Speaker.ToString();

		// Kept with the line, so a saved line keeps it.
		UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
		const FName Focus = BangoYap ? BangoYap->GetSpeechFocus(Speaker) : NAME_None;
		Line.DirectedAt = Focus.IsNone() ? FString() : Focus.ToString();
		return true;
	}

	/** Mood, TimeMode, Padding, Interruptible and Advance, from argument First on. */
	static bool ReadLineSettings(const FBangoCommandCall& Call, int32 First, FLineRecord& Line, FString& OutError)
	{
		Line.Mood = ReadString(Call, First);

		if (!ReadSetting(Call, First + 1, 4, TEXT("TimeMode (1 text, 2 audio, 3 manual, 4 none)"), Line.TimeMode, OutError))
		{
			return false;
		}

		if (const FBangoValue* Padding = Arg(Call, First + 2))
		{
			Line.bHasPadding = true;
			Line.Padding = (float)Padding->GetNumberAsDouble();
		}

		return ReadSetting(Call, First + 3, 2, TEXT("Interruptible (1 interruptible, 2 forced)"), Line.Interruptible, OutError)
			&& ReadSetting(Call, First + 4, 2, TEXT("Advance (1 auto, 2 manual)"), Line.Advance, OutError);
	}

	static EYapToggle ToToggle(int32 Setting)
	{
		return Setting == 1 ? EYapToggle::Yes : (Setting == 2 ? EYapToggle::No : EYapToggle::Default);
	}

	/**
	 * The YapBase request for a line. bOutWaiting: its conversation isn't open yet (it's queued, or opening, or being
	 * opened again after a load): try again next frame.
	 */
	static bool BuildRequest(const FBangoCommandCall& Call, const FLineRecord& Line, FYapLineRequest& OutRequest, bool& bOutWaiting, FString& OutError)
	{
		bOutWaiting = false;

		UYapSubsystem* Yap = GetYap(Call);
		UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
		if (!Yap || !BangoYap)
		{
			OutError = NoYapError;
			return false;
		}

		UYapSpeechConfig* Config = Yap->FindSpeechConfig(Line.ConfigName.IsEmpty() ? NAME_None : FName(*Line.ConfigName), OutError);
		if (!Config)
		{
			return false;
		}

		OutRequest = FYapLineRequest();
		OutRequest.Config = Config;

		if (!Line.ConversationID.IsEmpty())
		{
			OutRequest.Conversation = BangoYap->EnsureConversation(Line.ConversationID, FName(*Line.ConversationName));
			if (Yap->GetConversationState(OutRequest.Conversation) != EYapConversationState::Open)
			{
				bOutWaiting = true;
				return true;
			}
		}

		// Found again now: who an entity is can change between plays, and after a load.
		FResolvedSpeaker Speaker;
		FResolvedSpeaker DirectedAt;
		if (!ResolveSpeaker(Call, Line.Speaker.IsEmpty() ? NAME_None : FName(*Line.Speaker), TEXT("The speaker"), Speaker, OutError)
			|| !ResolveSpeaker(Call, Line.DirectedAt.IsEmpty() ? NAME_None : FName(*Line.DirectedAt), TEXT("Who it's said to"), DirectedAt, OutError))
		{
			return false;
		}
		OutRequest.Speaker = Speaker.CharacterID;
		OutRequest.SpeakerActor = Speaker.Actor;
		OutRequest.DirectedAt = DirectedAt.CharacterID;
		OutRequest.DirectedAtActor = DirectedAt.Actor;
		OutRequest.LineID = Line.LineID.IsEmpty() ? NAME_None : FName(*Line.LineID);
		// One text: a child-safe version is a localization of it (YapBase uses the mature text when there's no child-safe one).
		OutRequest.MatureText = Line.Text;
		OutRequest.TitleText = Line.TitleText;
		OutRequest.Mood = Line.Mood.IsEmpty() ? NAME_None : FName(*Line.Mood);
		OutRequest.TimeMode = static_cast<EYapTimeMode>(Line.TimeMode);
		OutRequest.bHasPadding = Line.bHasPadding;
		OutRequest.Padding = Line.Padding;
		OutRequest.Interruptible = ToToggle(Line.Interruptible);
		OutRequest.AutoAdvance = ToToggle(Line.Advance);
		OutRequest.StartOffset = Line.Elapsed;
		return true;
	}

	// ---- Lines said (Said, SaidCount) ----
	//
	// How many times each line (by its key, its line ID) has been said this playthrough: a persistent int in Bango's
	// global store, under a name no script can write. So it's saved and loaded with the persistent globals, kept across
	// levels, and cleared by Reset Bango State, with no save code of BangoYap's own.

	static FString SaidKey(const FString& LineID)
	{
		return TEXT("%yap.said ") + LineID;
	}

	static FBangoGlobalStore* GetGlobalStore(const FBangoCommandCall& Call)
	{
		UBangoGlobalsSubsystem* Globals = Call.WorldContext ? UBangoGlobalsSubsystem::Get(Call.WorldContext) : nullptr;
		return Globals ? &Globals->GetStore() : nullptr;
	}

	static int32 GetSaidCount(const FBangoCommandCall& Call, const FString& LineID)
	{
		const FBangoGlobalStore* Store = GetGlobalStore(Call);
		const FBangoValue* Value = Store && !LineID.IsEmpty() ? Store->Find(SaidKey(LineID)) : nullptr;
		return (Value && !Value->IsNil() && Value->GetType().Base == EBangoBaseType::Int) ? Value->GetInt() : 0;
	}

	/** A line started: count it (a line with no key can't be). */
	static void NoteSaid(const FBangoCommandCall& Call, const FString& LineID)
	{
		FBangoGlobalStore* Store = GetGlobalStore(Call);
		if (!Store || LineID.IsEmpty())
		{
			return;
		}
		const FString Key = SaidKey(LineID);
		Store->DeclarePersistentLocal(Key, FBangoType::Int());
		const int32 Count = GetSaidCount(Call, LineID);
		FString Error;
		if (!Store->Set(Key, FBangoValue::MakeInt(Count + 1), Error))
		{
			UE_LOG(LogBangoYap, Warning, TEXT("Couldn't count line %s as said: %s"), *LineID, *Error);
		}
	}

	/**
	 * Plays a line to where what follows it may start: starts it in YapBase (or again, from how far it had played, if
	 * YapBase doesn't have it: after a load), then waits. Line is updated (its handle and how far it's played) for
	 * saving.
	 */
	static EBangoCommandResult DriveLine(FBangoCommandCall& Call, FLineRecord& Line)
	{
		UYapSubsystem* Yap = GetYap(Call);
		if (!Yap)
		{
			return Call.Fail(NoYapError);
		}

		FYapSpeechHandle Speech = FYapSpeechHandle::FromString(Line.SpeechHandle);
		EYapLineState State = Speech.IsValid() ? Yap->GetLineState(Speech) : EYapLineState::Unknown;

		if (State == EYapLineState::Unknown)
		{
			FYapLineRequest Request;
			bool bWaiting = false;
			FString Error;
			if (!BuildRequest(Call, Line, Request, bWaiting, Error))
			{
				return Call.Fail(Error);
			}
			if (bWaiting)
			{
				return EBangoCommandResult::Pending;
			}
			if (!Yap->RunLine(Request, Speech, Error))
			{
				return Call.Fail(Error);
			}
			// Said once it starts (skipped or interrupted still counts). Not again when a loaded save starts it again:
			// it had a handle then.
			if (Line.SpeechHandle.IsEmpty())
			{
				NoteSaid(Call, Line.LineID);
			}
			Line.SpeechHandle = Speech.ToString();
			State = Yap->GetLineState(Speech);
		}

		if (State == EYapLineState::Finished)
		{
			Yap->ReleaseLine(Speech);
			return EBangoCommandResult::Done;
		}

		Line.Elapsed = FMath::Max(Yap->GetLineElapsed(Speech), 0.0f);
		return EBangoCommandResult::Pending;
	}

	static void CancelLine(const FBangoCommandCall& Call, const FLineRecord& Line)
	{
		UYapSubsystem* Yap = GetYap(Call);
		const FYapSpeechHandle Speech = FYapSpeechHandle::FromString(Line.SpeechHandle);
		if (Yap && Speech.IsValid())
		{
			Yap->CancelSpeech(Speech);
			Yap->ReleaseLine(Speech);
		}
	}

	/** A Conversation block's state: [ID, Name]. */
	static bool ReadConversationFields(const FBangoValue* State, FString& OutID, FString& OutName)
	{
		FFields Fields;
		if (!State || !ValueToFields(*State, Fields) || Fields.Num() < 2)
		{
			return false;
		}
		OutID = Fields[0].ToString();
		OutName = Fields[1].ToString();
		return true;
	}

	/**
	 * The innermost Conversation block open in the calling script, through the functions it's in (not a spawn copy's
	 * or another script's): its ID and name, empty if there's none.
	 */
	static void GetCurrentConversation(const FBangoCommandCall& Call, FString& OutID, FString& OutName)
	{
		OutID.Reset();
		OutName.Reset();
		if (!ReadConversationFields(Call.FindOpenBlock(TEXT("Conversation")), OutID, OutName))
		{
			OutID.Reset();
			OutName.Reset();
		}
	}

	static bool CheckConfigExists(const FBangoCommandCall& Call, const FString& ConfigName, FString& OutError)
	{
		UYapSubsystem* Yap = GetYap(Call);
		if (!Yap)
		{
			OutError = NoYapError;
			return false;
		}
		return Yap->FindSpeechConfig(ConfigName.IsEmpty() ? NAME_None : FName(*ConfigName), OutError) != nullptr;
	}

	static void Register(const FBangoCommand& Command)
	{
		FBangoModule& Bango = FBangoModule::Get();
		if (Bango.GetCommands().FindCommand(Command.Signature.Name))
		{
			return; // Already registered (the module was started again, e.g. by Live Coding). Commands can't be removed.
		}
		if (!Bango.RegisterCommand(Command))
		{
			UE_LOG(LogBangoYap, Error, TEXT("Couldn't register the Bango command '%s'."), *Command.Signature.Name);
		}
	}

	/** The optional settings every line and entry ends with. */
	static FBangoCommandSignature& AddLineSettings(FBangoCommandSignature& Signature)
	{
		return Signature
			.Param(TEXT("Mood"), FBangoType::String(), TEXT("The mood's name under the config's mood root (\"Happy\"); nil: the default mood")).MayBeNil()
			.Param(TEXT("TimeMode"), FBangoType::Int(), TEXT("1 text, 2 audio, 3 manual (the padding is the time), 4 none (until advanced); nil: the config's")).MayBeNil()
			.Param(TEXT("Padding"), FBangoType::Double(), TEXT("Seconds after the line; negative: what follows starts before it ends; nil: the config's")).MayBeNil()
			.Param(TEXT("Interruptible"), FBangoType::Int(), TEXT("Conversations: 1 interruptible, 2 forced; nil: the speech's")).MayBeNil()
			.Param(TEXT("Advance"), FBangoType::Int(), TEXT("Conversations: 1 auto, 2 manual; nil: the speech's")).MayBeNil();
	}

	// ============================================================================================
	// Speech(RunMode, Config, Interruptible, Advance) { ... }

	/** The candidate (first eligible entry) of the first slot after the entry After's slot (-1: from the first slot) that has one, or INDEX_NONE. */
	static int32 NextSlotCandidate(const FBangoCommandCall& Call, int32 After)
	{
		const int32 FirstSlot = After == INDEX_NONE ? 0 : Call.GetEntrySlot(After) + 1;
		for (int32 Slot = FMath::Max(FirstSlot, 0); Slot < Call.GetSlotCount(); ++Slot)
		{
			const int32 Candidate = Call.GetSlotCandidate(Slot);
			if (Candidate != INDEX_NONE)
			{
				return Candidate;
			}
		}
		return INDEX_NONE;
	}

	/** One of the eligible entries, at random, or INDEX_NONE. */
	static int32 PickRandomEligibleEntry(const FBangoCommandCall& Call)
	{
		TArray<int32> Eligible;
		for (int32 Index = 0; Index < Call.GetEntryCount(); ++Index)
		{
			if (Call.IsEntryEligible(Index))
			{
				Eligible.Add(Index);
			}
		}
		return Eligible.Num() > 0 ? Eligible[FMath::RandRange(0, Eligible.Num() - 1)] : INDEX_NONE;
	}

	static void RegisterSpeech()
	{
		FBangoCommand Command;
		Command.Signature = FBangoCommandSignature::Make(TEXT("Speech"))
			.Optional()
			.Param(TEXT("RunMode"), FBangoType::Int(), TEXT("1 run all, 2 select one (the first reached), 3 select random; nil: run all")).MayBeNil()
			.Param(TEXT("Config"), FBangoType::String(), TEXT("The speech config's name; nil: the project's default")).MayBeNil()
			.Param(TEXT("Interruptible"), FBangoType::Int(), TEXT("Conversations: 1 interruptible, 2 forced; nil: the config's")).MayBeNil()
			.Param(TEXT("Advance"), FBangoType::Int(), TEXT("Conversations: 1 auto, 2 manual; nil: the config's")).MayBeNil()
			.Block()
			.Entries(/*bOptional*/ true)
			.EntriesHold(TEXT("Say"))
			.InCategory(Category)
			.Describe(TEXT("A group of lines, said one after another (run all), or one of them (select one, select random). In a Conversation block, they're part of the conversation; otherwise free speech. Its block is a list of slot entries, one line each (01 @Guybrush Say(TEXT(\"AAA001\", \"Hi.\")) if (...) <once>;): run all says each slot's candidate (its first eligible entry) in turn, checked again after each, select one the first slot's that has one, select random one eligible entry. An ordinary block of Say lines works too."));

		Command.Start = [](FBangoCommandCall& Call)
		{
			FSpeechHeader Header;
			FString Error;
			if (!ReadSetting(Call, 0, 3, TEXT("RunMode (1 run all, 2 select one, 3 select random)"), Header.RunMode, Error)
				|| !ReadSetting(Call, 2, 2, TEXT("Interruptible (1 interruptible, 2 forced)"), Header.Interruptible, Error)
				|| !ReadSetting(Call, 3, 2, TEXT("Advance (1 auto, 2 manual)"), Header.Advance, Error))
			{
				return Call.Fail(Error);
			}
			if (Header.RunMode == 0)
			{
				Header.RunMode = (int32)ERunMode::RunAll;
			}

			Header.ConfigName = ReadString(Call, 1);
			if (!CheckConfigExists(Call, Header.ConfigName, Error))
			{
				return Call.Fail(Error);
			}

			GetCurrentConversation(Call, Header.ConversationID, Header.ConversationName);

			// Slot entries: the speech picks them, and their lines play as they come (none: the block goes on to its close).
			if (Call.HasEntries())
			{
				Header.bEntries = true;
				const int32 Entry = Header.RunMode == (int32)ERunMode::SelectRandom ? PickRandomEligibleEntry(Call) : NextSlotCandidate(Call, INDEX_NONE);
				if (Entry != INDEX_NONE)
				{
					Call.RunEntry(Entry);
				}
			}

			*Call.BlockState = RowsToValue({ Header.ToFields() });
			return EBangoCommandResult::Done;
		};

		// Run all goes on to the next slot's candidate, the entries checked again so that what this one did counts.
		// Select one and select random play only the one.
		Command.EntryEnded = [](FBangoCommandCall& Call)
		{
			TArray<FFields> Rows;
			if (!ValueToRows(*Call.BlockState, Rows))
			{
				return EBangoCommandResult::Done;
			}
			FSpeechHeader Header;
			Header.FromFields(Rows[0]);
			if (Header.RunMode != (int32)ERunMode::RunAll)
			{
				return EBangoCommandResult::Done;
			}
			Call.RecheckEntries();
			return EBangoCommandResult::Pending; // Poll comes straight away, with the new answers
		};

		// Select random: the lines reached were gathered in the block's state; one plays now.
		Command.Close = [](FBangoCommandCall& Call)
		{
			TArray<FFields> Rows;
			if (Call.bLeftEarly || !ValueToRows(*Call.BlockState, Rows))
			{
				return EBangoCommandResult::Done;
			}

			FSpeechHeader Header;
			Header.FromFields(Rows[0]);
			if (Header.bEntries || Header.RunMode != (int32)ERunMode::SelectRandom || Rows.Num() < 2)
			{
				return EBangoCommandResult::Done;
			}

			Header.RunningRow = FMath::RandRange(1, Rows.Num() - 1);
			FLineRecord Line;
			Line.FromFields(Rows[Header.RunningRow]);

			const EBangoCommandResult Result = DriveLine(Call, Line);
			Rows[0] = Header.ToFields();
			Rows[Header.RunningRow] = Line.ToFields();
			*Call.BlockState = RowsToValue(Rows);
			return Result;
		};

		Command.Poll = [](FBangoCommandCall& Call)
		{
			// Run all, after an entry's re-check: the candidate of the next slot after it that has one now. (A fallback is
			// eligible only while nothing in the block has run, so once a line has played, it isn't.)
			if (Call.bEntryEnding)
			{
				const int32 Next = NextSlotCandidate(Call, Call.EntryNumber);
				if (Next != INDEX_NONE)
				{
					Call.RunEntry(Next);
				}
				return EBangoCommandResult::Done;
			}

			TArray<FFields> Rows;
			if (!Call.bClosing || !ValueToRows(*Call.BlockState, Rows))
			{
				return EBangoCommandResult::Done;
			}

			FSpeechHeader Header;
			Header.FromFields(Rows[0]);
			if (!Rows.IsValidIndex(Header.RunningRow) || Header.RunningRow == 0)
			{
				return EBangoCommandResult::Done;
			}

			FLineRecord Line;
			Line.FromFields(Rows[Header.RunningRow]);
			const EBangoCommandResult Result = DriveLine(Call, Line);
			Rows[Header.RunningRow] = Line.ToFields();
			*Call.BlockState = RowsToValue(Rows);
			return Result;
		};

		Command.Abandoned = [](FBangoCommandCall& Call)
		{
			TArray<FFields> Rows;
			if (Call.bBlockAbandoned || !Call.BlockState || !ValueToRows(*Call.BlockState, Rows))
			{
				return EBangoCommandResult::Done;
			}

			FSpeechHeader Header;
			Header.FromFields(Rows[0]);
			if (Rows.IsValidIndex(Header.RunningRow) && Header.RunningRow > 0)
			{
				FLineRecord Line;
				Line.FromFields(Rows[Header.RunningRow]);
				CancelLine(Call, Line);
			}
			return EBangoCommandResult::Done;
		};

		Register(Command);
	}

	// ============================================================================================
	// @speaker Say(ID, Text, ...);

	/**
	 * A Say's line from its speaker (LineCall's target) and arguments (LineCall's: the text, the settings, and the
	 * title, for a prompt's option). Used for a Say's own call, and for a Prompts' entries (a copy of
	 * its call with the entry's worked-out target and arguments).
	 */
	static bool ReadLine(const FBangoCommandCall& LineCall, FLineRecord& Line, FString& OutError)
	{
		if (!ReadSpeaker(LineCall, Line, OutError))
		{
			return false;
		}

		const FBangoValue* Text = Arg(LineCall, 0);
		if (!Text)
		{
			OutError = TEXT("The line's text is nil.");
			return false;
		}
		Line.Text = Text->GetText();
		// The line's ID (for voice-over) is its text's key, which is its entry's ID too (an invariant text has none:
		// it can't be an entry).
		Line.LineID = GetLineID(Line.Text);

		if (!ReadLineSettings(LineCall, 1, Line, OutError))
		{
			return false;
		}

		// The title (what the player picks, as a prompt's option).
		if (const FBangoValue* Title = Arg(LineCall, 6))
		{
			Line.TitleText = Title->GetText();
		}
		return true;
	}

	static void RegisterSay()
	{
		FBangoCommandSignature Signature = FBangoCommandSignature::Make(TEXT("Say"))
			.Target(FBangoType::Entity())
			.Param(TEXT("Text"), FBangoType::Text(), TEXT("What's said; its key is the line's ID (and, as an entry, the entry's ID)"))
			.Optional();
		AddLineSettings(Signature);
		Signature
			.Param(TEXT("TitleText"), FBangoType::Text(), TEXT("As a prompt's option: what the player picks; nil: the text")).MayBeNil()
			.Inside(TEXT("Speech"), /*bOptional*/ true)
			// As an entry, its text's key is the entry's ID (no ID:), so an entry's line needs a keyed text.
			.EntryIdFromTextKey(TEXT("Text"))
			.InCategory(Category)
			.Describe(TEXT("A line said by a character (@HoJo), to whoever they're talking to (SetSpeechFocus). An entry of a Speech (one of its lines) or of Prompts (one of its options, said when picked), its text's key its ID; also in an ordinary Speech block, or on its own, as if in Speech(RUN_ALL)."));

		FBangoCommand Command;
		Command.Signature = Signature;

		Command.Start = [](FBangoCommandCall& Call)
		{
			TArray<FFields> Rows;
			FSpeechHeader Header;
			FString Error;

			// A Prompts' option, picked: said with the prompt's config, in its conversation.
			bool bPromptPick = false;
			FPromptHeader Prompt;
			if (!Call.BlockState)
			{
				TArray<FFields> PromptRows;
				const FBangoValue* PromptState = Call.FindOpenBlock(TEXT("Prompts"));
				if (PromptState && ValueToRows(*PromptState, PromptRows))
				{
					Prompt.FromFields(PromptRows[0]);
					bPromptPick = Prompt.Phase == 2;
				}
			}

			if (Call.BlockState)
			{
				// One of a Speech block's lines.
				if (!ValueToRows(*Call.BlockState, Rows))
				{
					return Call.Fail(TEXT("The Speech block this line is in has no state."));
				}
				Header.FromFields(Rows[0]);
			}
			else if (bPromptPick)
			{
				Header.RunMode = (int32)ERunMode::RunAll;
				Header.ConfigName = Prompt.ConfigName;
				Header.ConversationID = Prompt.ConversationID;
				Header.ConversationName = Prompt.ConversationName;
			}
			else
			{
				// On its own: as if in Speech(RUN_ALL), with the default config, in the conversation it's in (if any).
				Header.RunMode = (int32)ERunMode::RunAll;
				if (!CheckConfigExists(Call, Header.ConfigName, Error))
				{
					return Call.Fail(Error);
				}
				GetCurrentConversation(Call, Header.ConversationID, Header.ConversationName);
			}

			FLineRecord Line;
			if (!ReadLine(Call, Line, Error))
			{
				return Call.Fail(Error);
			}

			// The speech's settings, where the line has none of its own.
			Line.ConfigName = Header.ConfigName;
			Line.ConversationID = Header.ConversationID;
			Line.ConversationName = Header.ConversationName;
			if (Line.Interruptible == 0)
			{
				Line.Interruptible = Header.Interruptible;
			}
			if (Line.Advance == 0)
			{
				Line.Advance = Header.Advance;
			}

			// A picked option advances at once, if the config says so.
			if (bPromptPick)
			{
				UYapSubsystem* Yap = GetYap(Call);
				UYapSpeechConfig* Config = Yap ? Yap->FindSpeechConfig(Header.ConfigName.IsEmpty() ? NAME_None : FName(*Header.ConfigName), Error) : nullptr;
				if (Config && Config->bPromptAdvancesImmediately)
				{
					Line.Advance = 1;
				}
			}

			// In a Speech whose block is a list of entries, the speech chose the entry, and its lines just play. Otherwise
			// (an ordinary block) the line is one of the speech's choices.
			const bool bSpeechChooses = Call.BlockState && !Header.bEntries;

			// Select random: gather it; the Speech block's Close plays one.
			if (bSpeechChooses && Header.RunMode == (int32)ERunMode::SelectRandom)
			{
				Rows.Add(Line.ToFields());
				*Call.BlockState = RowsToValue(Rows);
				return EBangoCommandResult::Done;
			}

			const EBangoCommandResult Result = DriveLine(Call, Line);
			if (Result == EBangoCommandResult::Pending)
			{
				Call.LatentState = { FieldsToValue(Line.ToFields()) };
			}
			else if (Result == EBangoCommandResult::Done && bSpeechChooses && Header.RunMode == (int32)ERunMode::SelectOne)
			{
				Call.EndBlock();
			}
			return Result;
		};

		Command.Poll = [](FBangoCommandCall& Call)
		{
			FFields Fields;
			if (Call.LatentState.Num() < 1 || !ValueToFields(Call.LatentState[0], Fields))
			{
				return Call.Fail(TEXT("The line's saved state is missing."));
			}

			FLineRecord Line;
			Line.FromFields(Fields);
			const EBangoCommandResult Result = DriveLine(Call, Line);
			Call.LatentState[0] = FieldsToValue(Line.ToFields());

			if (Result == EBangoCommandResult::Done)
			{
				TArray<FFields> Rows;
				if (Call.BlockState && ValueToRows(*Call.BlockState, Rows))
				{
					FSpeechHeader Header;
					Header.FromFields(Rows[0]);
					if (!Header.bEntries && Header.RunMode == (int32)ERunMode::SelectOne)
					{
						Call.EndBlock();
					}
				}
			}
			return Result;
		};

		Command.Abandoned = [](FBangoCommandCall& Call)
		{
			FFields Fields;
			if (Call.LatentState.Num() > 0 && ValueToFields(Call.LatentState[0], Fields))
			{
				FLineRecord Line;
				Line.FromFields(Fields);
				CancelLine(Call, Line);
			}
			return EBangoCommandResult::Done;
		};

		Register(Command);
	}

	// ============================================================================================
	// Conversation(Name) { ... }

	static bool ReadConversationState(const FBangoCommandCall& Call, FString& OutID, FString& OutName)
	{
		return ReadConversationFields(Call.BlockState, OutID, OutName);
	}

	/** Waits for the block's conversation to be open (opening it again after a load). */
	static EBangoCommandResult WaitForOpen(FBangoCommandCall& Call)
	{
		UYapSubsystem* Yap = GetYap(Call);
		UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
		if (!Yap || !BangoYap)
		{
			return Call.Fail(NoYapError);
		}

		FString ID;
		FString Name;
		if (!ReadConversationState(Call, ID, Name))
		{
			return Call.Fail(TEXT("The Conversation block has no state."));
		}

		const FYapConversationHandle Handle = BangoYap->EnsureConversation(ID, Name.IsEmpty() ? NAME_None : FName(*Name));
		return Yap->GetConversationState(Handle) == EYapConversationState::Open ? EBangoCommandResult::Done : EBangoCommandResult::Pending;
	}

	static EBangoCommandResult WaitForClosed(FBangoCommandCall& Call)
	{
		UYapSubsystem* Yap = GetYap(Call);
		UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
		FString ID;
		FString Name;
		if (!Yap || !BangoYap || !ReadConversationState(Call, ID, Name))
		{
			return EBangoCommandResult::Done;
		}

		const FYapConversationHandle Handle = BangoYap->FindConversation(ID);
		if (Yap->GetConversationState(Handle) == EYapConversationState::None)
		{
			BangoYap->ForgetConversation(ID);
			return EBangoCommandResult::Done;
		}
		return EBangoCommandResult::Pending;
	}

	static void RegisterConversation()
	{
		FBangoCommand Command;
		Command.Signature = FBangoCommandSignature::Make(TEXT("Conversation"))
			.Optional()
			.Param(TEXT("Name"), FBangoType::String(), TEXT("The conversation's name, for the game; nil: none")).MayBeNil()
			.Block()
			.InCategory(Category)
			.Describe(TEXT("Opens a conversation for its block: the speech and prompts the script runs in it (in functions it calls too) are the conversation's. Waits here while another conversation is open."));

		Command.Start = [](FBangoCommandCall& Call)
		{
			const FString Name = ReadString(Call, 0);
			const FString ID = FGuid::NewGuid().ToString(EGuidFormats::Digits);
			*Call.BlockState = FieldsToValue({ ToField(ID), ToField(Name) });
			return WaitForOpen(Call);
		};

		Command.Poll = [](FBangoCommandCall& Call)
		{
			return Call.bClosing ? WaitForClosed(Call) : WaitForOpen(Call);
		};

		Command.Close = [](FBangoCommandCall& Call)
		{
			UYapSubsystem* Yap = GetYap(Call);
			UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
			FString ID;
			FString Name;
			if (!Yap || !BangoYap || !ReadConversationState(Call, ID, Name))
			{
				return EBangoCommandResult::Done;
			}

			Yap->CloseConversation(BangoYap->FindConversation(ID));
			return WaitForClosed(Call);
		};

		Command.Abandoned = [](FBangoCommandCall& Call)
		{
			UYapSubsystem* Yap = GetYap(Call);
			UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
			FString ID;
			FString Name;
			if (!Yap || !BangoYap || !ReadConversationState(Call, ID, Name))
			{
				return EBangoCommandResult::Done;
			}

			Yap->CloseConversation(BangoYap->FindConversation(ID), true);
			BangoYap->ForgetConversation(ID);
			return EBangoCommandResult::Done;
		};

		Register(Command);
	}

	// ============================================================================================
	// Prompts(Config) { 01 @Guybrush Say(TEXT("AAA001", "Hi.")) -> hi if (...) <once>; ... }

	/** Prompts' own entry flag, declared on its signature: used up when the option is shown. */
	static const FString ShowOnceFlag(TEXT("showOnce"));

	/** An option has been shown to the player: a <showOnce> one is used up (from the block's next opening). */
	static void UseUpIfShowOnce(FBangoCommandCall& Call, int32 Entry)
	{
		if (Call.IsEntryFlagSet(Entry, ShowOnceFlag))
		{
			Call.UseUpEntry(Entry);
		}
	}

	/** Prompts' Mode (its first argument): nil or 1 shows the options now; DEFERRED (2) queues them. */
	enum class EPromptMode : int32
	{
		Now = 1,
		Deferred = 2,
	};

	/** The unbroken run a deferred Prompts opens and RunQueuedPrompts closes (Bango v0.206): nothing may wait in between. */
	static const FString PromptRun(TEXT("Yap.Prompt"));

	/** A kept jump's or entry's value (a string) as a field, and back. */
	static FString KeptValueToString(const FBangoValue& Value)
	{
		return (!Value.IsNil() && Value.GetType().Base == EBangoBaseType::String) ? Value.GetString() : FString();
	}

	/**
	 * One queued option (a row of the instance's queue, UBangoYapSubsystem::GetPromptQueue): its slot's number as
	 * written, its entry's kept jump and kept entry (empty: none), then its line. The queue's first row is the prompt's
	 * own: [config, conversation ID, conversation name], from the first deferred Prompts.
	 */
	struct FQueuedOption
	{
		int32 SlotNumber = 0;
		FString Jump;
		FString KeptEntry;
		FLineRecord Line;

		FFields ToFields() const
		{
			FFields Fields = { ToField(SlotNumber), ToField(Jump), ToField(KeptEntry) };
			Fields.Append(Line.ToFields());
			return Fields;
		}

		void FromFields(const FFields& Fields)
		{
			SlotNumber = FieldInt(Fields, 0);
			Jump = FieldString(Fields, 1);
			KeptEntry = FieldString(Fields, 2);
			FFields LineFields;
			for (int32 Index = 3; Index < Fields.Num(); ++Index)
			{
				LineFields.Add(Fields[Index]);
			}
			Line.FromFields(LineFields);
		}
	};

	/**
	 * A deferred Prompts, as it opens: each slot's candidate (what the block would show now; a <fallback> only when
	 * nothing else in this block is eligible) is queued for this instance, unless an earlier block already queued that
	 * slot's number (the first queued wins). <showOnce> is used up now (it's about to be shown); <once> is kept, to be
	 * used up if it's picked. Opens the "no waiting" run and ends: the block runs none of its entries.
	 */
	static EBangoCommandResult QueueDeferredPrompts(FBangoCommandCall& Call, const FPromptHeader& Header)
	{
		UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
		if (!BangoYap)
		{
			return Call.Fail(NoYapError);
		}

		TArray<FFields>& Queue = BangoYap->GetPromptQueue(Call.InstanceId);
		if (Queue.Num() == 0)
		{
			Queue.Add({ ToField(Header.ConfigName), ToField(Header.ConversationID), ToField(Header.ConversationName) });
		}
		else if (FieldString(Queue[0], 1) != Header.ConversationID)
		{
			return Call.Fail(TEXT("Prompts(DEFERRED): options are already queued in another Conversation. Call RunQueuedPrompts() in the conversation that queued them first."));
		}

		TSet<int32> Taken;
		for (int32 Row = 1; Row < Queue.Num(); ++Row)
		{
			Taken.Add(FieldInt(Queue[Row], 0));
		}

		TArray<FFields> Added;
		for (int32 Slot = 0; Slot < Call.GetSlotCount(); ++Slot)
		{
			const int32 Entry = Call.GetSlotCandidate(Slot);
			const int32 Number = Call.GetSlotNumber(Slot);
			if (Entry == INDEX_NONE || Taken.Contains(Number))
			{
				continue;
			}
			// <fallback> in a deferred prompt: only when nothing has been queued before it, by this block or an earlier
			// one (so a fallback block goes last). Its block already offers it only when nothing else in it is eligible.
			if (Call.IsEntryFallback(Entry) && Taken.Num() > 0)
			{
				continue;
			}

			// The entry's line as its Say would get it: a copy of this call with its target and arguments.
			FBangoCommandCall LineCall = Call;
			const FBangoValue* Target = Call.GetEntryTarget(Entry);
			LineCall.bHasTarget = Target != nullptr;
			LineCall.Target = Target ? *Target : FBangoValue();
			LineCall.Args = Call.GetEntryArgs(Entry);

			FQueuedOption Option;
			FString Error;
			if (!ReadLine(LineCall, Option.Line, Error))
			{
				return Call.Fail(FString::Printf(TEXT("Prompts(DEFERRED), entry %s: %s"), *Call.GetEntryKey(Entry), *Error));
			}
			Option.SlotNumber = Number;
			Option.Line.ConfigName = Header.ConfigName;
			Option.Line.ConversationID = Header.ConversationID;
			Option.Line.ConversationName = Header.ConversationName;
			if (const TOptional<FBangoKeptJump> Jump = Call.GetEntryJump(Entry))
			{
				Option.Jump = KeptValueToString(Jump->ToValue());
			}
			if (Call.IsEntryOnce(Entry))
			{
				Option.KeptEntry = KeptValueToString(Call.KeepEntry(Entry).ToValue());
			}
			UseUpIfShowOnce(Call, Entry);

			Added.Add(Option.ToFields());
			Taken.Add(Number);
		}

		// Looked up again: nothing above touches the map, but a reference into it is kept no longer than needed.
		BangoYap->GetPromptQueue(Call.InstanceId).Append(Added);
		Call.OpenUnbrokenRun(PromptRun);
		*Call.BlockState = RowsToValue({ Header.ToFields() });
		return EBangoCommandResult::Done;
	}

	/** Whether an entry of a Prompts is one of its options now: its slot's candidate. */
	static bool IsShownOption(const FBangoCommandCall& Call, int32 Entry)
	{
		return Entry != INDEX_NONE && Call.GetSlotCandidate(Call.GetEntrySlot(Entry)) == Entry;
	}

	/**
	 * Shows the prompt (again, after a load or a pick that was no longer its slot's candidate) or keeps it up to date
	 * while the player chooses, and waits; once one is picked that's still its slot's candidate, runs that entry (its
	 * speaker says it; then its `->`). Every entry is in YapBase's prompt, in order, each but its slot's candidate
	 * hidden, so a slot's next candidate steps in by being shown. Header is updated (for saving).
	 */
	static EBangoCommandResult DrivePrompts(FBangoCommandCall& Call, FPromptHeader& Header)
	{
		UYapSubsystem* Yap = GetYap(Call);
		UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
		if (!Yap || !BangoYap)
		{
			return Call.Fail(NoYapError);
		}

		FYapPromptHandle Prompt = FYapPromptHandle::FromString(Header.PromptHandle);
		int32 Chosen = INDEX_NONE;
		const bool bShowing = Prompt.IsValid() && Yap->GetPromptChoice(Prompt, Chosen);

		// The options changed while the player chooses: a slot's candidate came, went or changed.
		if (bShowing && Chosen == INDEX_NONE && Call.bEntriesChanged)
		{
			for (int32 Entry = 0; Entry < Call.GetEntryCount(); ++Entry)
			{
				const bool bShown = IsShownOption(Call, Entry);
				Yap->SetPromptEntryShown(Prompt, Entry, bShown);
				if (bShown)
				{
					UseUpIfShowOnce(Call, Entry); // from the block's next opening
				}
			}
		}

		if (!bShowing)
		{
			// Show it: every entry, read when the block opened (GetEntryArgs), its slot's candidate shown.
			FString Error;
			UYapSpeechConfig* Config = Yap->FindSpeechConfig(Header.ConfigName.IsEmpty() ? NAME_None : FName(*Header.ConfigName), Error);
			if (!Config)
			{
				return Call.Fail(Error);
			}

			FYapPromptRequest Request;
			Request.Config = Config;
			Request.Conversation = BangoYap->EnsureConversation(Header.ConversationID, Header.ConversationName.IsEmpty() ? NAME_None : FName(*Header.ConversationName));
			if (Yap->GetConversationState(Request.Conversation) != EYapConversationState::Open)
			{
				return EBangoCommandResult::Pending;
			}

			for (int32 Entry = 0; Entry < Call.GetEntryCount(); ++Entry)
			{
				// The entry's line as its Say will get it: a copy of this call with its target and arguments.
				FBangoCommandCall LineCall = Call;
				const FBangoValue* Target = Call.GetEntryTarget(Entry);
				LineCall.bHasTarget = Target != nullptr;
				LineCall.Target = Target ? *Target : FBangoValue();
				LineCall.Args = Call.GetEntryArgs(Entry);
				FLineRecord Line;
				if (!ReadLine(LineCall, Line, Error))
				{
					return Call.Fail(FString::Printf(TEXT("Prompts, entry %s: %s"), *Call.GetEntryKey(Entry), *Error));
				}
				Line.ConfigName = Header.ConfigName;
				if (!IsShownOption(Call, Entry))
				{
					Request.HiddenEntries.Add(Entry);
				}

				FYapLineRequest& EntryRequest = Request.Entries.AddDefaulted_GetRef();
				bool bWaiting = false;
				if (!BuildRequest(Call, Line, EntryRequest, bWaiting, Error))
				{
					return Call.Fail(FString::Printf(TEXT("Prompts, entry %s: %s"), *Call.GetEntryKey(Entry), *Error));
				}
			}

			if (!Yap->StartPrompt(Request, Prompt, Error))
			{
				return Call.Fail(Error);
			}
			Header.PromptHandle = Prompt.ToString();
			Header.Phase = 1;
			for (int32 Entry = 0; Entry < Call.GetEntryCount(); ++Entry)
			{
				if (IsShownOption(Call, Entry))
				{
					UseUpIfShowOnce(Call, Entry);
				}
			}
			Yap->GetPromptChoice(Prompt, Chosen);
		}

		if (Chosen == INDEX_NONE)
		{
			return EBangoCommandResult::Pending;
		}

		// Picked, but no longer its slot's candidate (it changed in the same frame): show the prompt again.
		Yap->ReleasePrompt(Prompt);
		Header.PromptHandle.Reset();
		if (!IsShownOption(Call, Chosen))
		{
			Header.Phase = 0;
			return EBangoCommandResult::Pending;
		}

		// Picked: its speaker says it (Say sees Phase 2: the prompt's config, in its conversation), then its `->`.
		Header.Phase = 2;
		Header.ChosenRow = Chosen;
		Call.WatchEntries(false);
		Call.RunEntry(Chosen);
		return EBangoCommandResult::Done;
	}

	static void RegisterPrompts()
	{
		FBangoCommand Command;
		Command.Signature = FBangoCommandSignature::Make(TEXT("Prompts"))
			.Optional()
			.Param(TEXT("Mode"), FBangoType::Int(), TEXT("nil (or 1): show the options now and wait for the pick; DEFERRED: queue them for RunQueuedPrompts()")).MayBeNil()
			.Param(TEXT("Config"), FBangoType::String(), TEXT("The speech config's name; nil: the project's default")).MayBeNil()
			.Block()
			.Entries()
			.EntriesHold(TEXT("Say"))
			.ReadsEntryArgs()
			// Deferred prompts (Bango v0.206): queued options can't wait to be shown, and their jumps are taken later,
			// by RunQueuedPrompts (so the graph places their sections in the command block around the Prompts).
			.OpensUnbrokenRun(PromptRun)
			.EntryJumpsKeptWhen(TEXT("Mode"), TEXT("DEFERRED"))
			// Prompts' own entry flag (BangoScripts v0.171): used up when it's shown, which only Prompts knows.
			.EntryFlag(ShowOnceFlag, INVTEXT("Show once"), INVTEXT("<showOnce>: used up when it's shown as an option (from the prompt's next opening), or picked."),
				FName(TEXT("BangoYapEditorStyle")), FName(TEXT("BangoYap.Flag.ShowOnce")), { FString(TEXT("once")) })
			.InCategory(Category)
			.Describe(TEXT("Shows the player one option per slot (its candidate: its first eligible entry, a Say line), and waits for their pick: its speaker says it, then its -> jumps (without one, the script goes on after the block). Watched while the player chooses: a slot's options come, go and step in as conditions change. Must be in a conversation. With no option, does nothing. <once> uses an option up when it's picked, <showOnce> when it's shown, <fallback> offers it only when nothing else is (\"Well, goodbye.\"). Prompts(DEFERRED) { ... } shows nothing: it queues each slot's option, for RunQueuedPrompts() to show with every other queued one."));

		Command.Start = [](FBangoCommandCall& Call)
		{
			FPromptHeader Header;
			FString Error;
			int32 Mode = 0;
			if (!ReadSetting(Call, 0, (int32)EPromptMode::Deferred, TEXT("Mode"), Mode, Error))
			{
				return Call.Fail(Error);
			}
			Header.ConfigName = ReadString(Call, 1);
			if (!CheckConfigExists(Call, Header.ConfigName, Error))
			{
				return Call.Fail(Error);
			}

			GetCurrentConversation(Call, Header.ConversationID, Header.ConversationName);
			if (Header.ConversationID.IsEmpty())
			{
				return Call.Fail(TEXT("Prompts must be in a Conversation block."));
			}

			if (Mode == (int32)EPromptMode::Deferred)
			{
				return QueueDeferredPrompts(Call, Header);
			}

			// No option at all: nothing to show (the block closes).
			bool bAny = false;
			for (int32 Slot = 0; Slot < Call.GetSlotCount() && !bAny; ++Slot)
			{
				bAny = Call.GetSlotCandidate(Slot) != INDEX_NONE;
			}
			if (!bAny)
			{
				*Call.BlockState = RowsToValue({ Header.ToFields() });
				return EBangoCommandResult::Done;
			}

			// Watched while the player chooses, and waited on here (it works with watching, saving and the debugger).
			Call.WatchEntries(true);
			const EBangoCommandResult Result = DrivePrompts(Call, Header);
			*Call.BlockState = RowsToValue({ Header.ToFields() });
			return Result;
		};

		Command.Poll = [](FBangoCommandCall& Call)
		{
			TArray<FFields> Rows;
			if (Call.bClosing || Call.bEntryEnding || !ValueToRows(*Call.BlockState, Rows))
			{
				return EBangoCommandResult::Done;
			}
			FPromptHeader Header;
			Header.FromFields(Rows[0]);
			if (Header.Phase == 2)
			{
				return EBangoCommandResult::Done;
			}
			const EBangoCommandResult Result = DrivePrompts(Call, Header);
			*Call.BlockState = RowsToValue({ Header.ToFields() });
			return Result;
		};

		Command.Abandoned = [](FBangoCommandCall& Call)
		{
			TArray<FFields> Rows;
			if (!Call.BlockState || !ValueToRows(*Call.BlockState, Rows))
			{
				return EBangoCommandResult::Done;
			}
			FPromptHeader Header;
			Header.FromFields(Rows[0]);
			UYapSubsystem* Yap = GetYap(Call);
			if (Yap && Header.Phase == 1)
			{
				Yap->CancelPrompt(FYapPromptHandle::FromString(Header.PromptHandle));
			}
			return EBangoCommandResult::Done;
		};

		// The script ended (or failed) with options queued and no RunQueuedPrompts: drop them.
		Command.UnbrokenRunEnded = [](FBangoCommandCall& Call)
		{
			if (UBangoYapSubsystem* BangoYap = GetBangoYap(Call))
			{
				BangoYap->DropPromptQueue(Call.InstanceId);
			}
			return EBangoCommandResult::Done;
		};

		Register(Command);
	}

	// ============================================================================================
	// RunQueuedPrompts();

	/** Whether the speech config makes a picked option advance at once (as a Prompts' pick does, in Say). */
	static bool PromptAdvancesImmediately(UYapSubsystem* Yap, const FString& ConfigName)
	{
		FString Error;
		const UYapSpeechConfig* Config = Yap ? Yap->FindSpeechConfig(ConfigName.IsEmpty() ? NAME_None : FName(*ConfigName), Error) : nullptr;
		return Config && Config->bPromptAdvancesImmediately;
	}

	/** RunQueuedPrompts' own state (LatentState[0]); [1] is the queue it took, [2] the picked line while it's said. */
	struct FRunQueuedState
	{
		FString PromptHandle;
		/** 0: not shown yet. 1: waiting for the player. 2: the picked option is said. */
		int32 Phase = 0;
		/** The picked option: its index in the queue's options (row Chosen + 1). */
		int32 Chosen = INDEX_NONE;

		FFields ToFields() const { return { ToField(PromptHandle), ToField(Phase), ToField(Chosen) }; }

		void FromFields(const FFields& Fields)
		{
			PromptHandle = FieldString(Fields, 0);
			Phase = FieldInt(Fields, 1);
			Chosen = FieldInt(Fields, 2);
		}
	};

	/**
	 * Shows the queued options as one prompt (again, after a load) and waits for the pick; then its speaker says it,
	 * then the picked option's <once> is used up and its kept `->` taken (none: the script goes on). Saved as it goes.
	 */
	static EBangoCommandResult DriveQueuedPrompts(FBangoCommandCall& Call)
	{
		UYapSubsystem* Yap = GetYap(Call);
		UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
		if (!Yap || !BangoYap)
		{
			return Call.Fail(NoYapError);
		}

		FFields StateFields;
		TArray<FFields> Queue;
		if (Call.LatentState.Num() < 2 || !ValueToFields(Call.LatentState[0], StateFields) || !ValueToRows(Call.LatentState[1], Queue) || Queue.Num() < 2)
		{
			return Call.Fail(TEXT("RunQueuedPrompts' saved state is missing."));
		}
		FRunQueuedState State;
		State.FromFields(StateFields);
		const auto Save = [&Call, &State]() { Call.LatentState[0] = FieldsToValue(State.ToFields()); };

		const FString ConfigName = FieldString(Queue[0], 0);
		FString Error;

		if (State.Phase < 2)
		{
			FYapPromptHandle Prompt = FYapPromptHandle::FromString(State.PromptHandle);
			int32 Chosen = INDEX_NONE;
			const bool bShowing = Prompt.IsValid() && Yap->GetPromptChoice(Prompt, Chosen);

			if (!bShowing)
			{
				FYapPromptRequest Request;
				Request.Config = Yap->FindSpeechConfig(ConfigName.IsEmpty() ? NAME_None : FName(*ConfigName), Error);
				if (!Request.Config)
				{
					return Call.Fail(Error);
				}
				const FString ConversationName = FieldString(Queue[0], 2);
				Request.Conversation = BangoYap->EnsureConversation(FieldString(Queue[0], 1), ConversationName.IsEmpty() ? NAME_None : FName(*ConversationName));
				if (Yap->GetConversationState(Request.Conversation) != EYapConversationState::Open)
				{
					return EBangoCommandResult::Pending;
				}

				for (int32 Row = 1; Row < Queue.Num(); ++Row)
				{
					FQueuedOption Option;
					Option.FromFields(Queue[Row]);
					FYapLineRequest& EntryRequest = Request.Entries.AddDefaulted_GetRef();
					bool bWaiting = false;
					if (!BuildRequest(Call, Option.Line, EntryRequest, bWaiting, Error))
					{
						return Call.Fail(FString::Printf(TEXT("RunQueuedPrompts, option %s: %s"), *Option.Line.LineID, *Error));
					}
				}

				if (!Yap->StartPrompt(Request, Prompt, Error))
				{
					return Call.Fail(Error);
				}
				State.PromptHandle = Prompt.ToString();
				State.Phase = 1;
				Yap->GetPromptChoice(Prompt, Chosen);
			}

			if (Chosen == INDEX_NONE || !Queue.IsValidIndex(Chosen + 1))
			{
				Save();
				return EBangoCommandResult::Pending;
			}

			// Picked: said with the prompt's config, in its conversation; it advances at once if the config says so.
			Yap->ReleasePrompt(Prompt);
			State.PromptHandle.Reset();
			State.Phase = 2;
			State.Chosen = Chosen;

			FQueuedOption Option;
			Option.FromFields(Queue[Chosen + 1]);
			FLineRecord Line = Option.Line;
			Line.ConfigName = ConfigName;
			Line.SpeechHandle.Reset();
			Line.Elapsed = 0.0f;
			if (PromptAdvancesImmediately(Yap, ConfigName))
			{
				Line.Advance = 1;
			}
			Call.LatentState.SetNum(3);
			Call.LatentState[2] = FieldsToValue(Line.ToFields());
		}

		FFields LineFields;
		if (Call.LatentState.Num() < 3 || !ValueToFields(Call.LatentState[2], LineFields) || !Queue.IsValidIndex(State.Chosen + 1))
		{
			return Call.Fail(TEXT("RunQueuedPrompts' saved state is missing the picked line."));
		}
		FLineRecord Line;
		Line.FromFields(LineFields);
		const EBangoCommandResult Result = DriveLine(Call, Line);
		Call.LatentState[2] = FieldsToValue(Line.ToFields());
		Save();
		if (Result != EBangoCommandResult::Done)
		{
			return Result;
		}

		// Said: use it up if it's <once>, then its `->` (none: carry on after RunQueuedPrompts).
		FQueuedOption Option;
		Option.FromFields(Queue[State.Chosen + 1]);
		FBangoKeptEntry Kept;
		if (!Option.KeptEntry.IsEmpty() && FBangoKeptEntry::FromValue(FBangoValue::MakeString(Option.KeptEntry), Kept))
		{
			Call.UseUpKeptEntry(Kept);
		}
		FBangoKeptJump Jump;
		if (!Option.Jump.IsEmpty() && FBangoKeptJump::FromValue(FBangoValue::MakeString(Option.Jump), Jump))
		{
			Call.TakeJump(Jump);
		}
		return EBangoCommandResult::Done;
	}

	static void RegisterRunQueuedPrompts()
	{
		FBangoCommand Command;
		Command.Signature = FBangoCommandSignature::Make(TEXT("RunQueuedPrompts"))
			.ClosesUnbrokenRun(PromptRun)
			.InCategory(Category)
			.Describe(TEXT("Shows every option queued by Prompts(DEFERRED) blocks since the last one (each slot's first), as one prompt, and waits for the pick: its speaker says it, then its -> jumps (without one, the script goes on). Nothing may wait between a deferred Prompts and this. With nothing queued, does nothing."));

		Command.Start = [](FBangoCommandCall& Call)
		{
			UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
			if (!BangoYap)
			{
				return Call.Fail(NoYapError);
			}

			TArray<FFields> Queue = BangoYap->TakePromptQueue(Call.InstanceId);
			if (Queue.Num() < 2)
			{
				return EBangoCommandResult::Done; // nothing queued
			}

			// Shown in slot order, whichever block queued them.
			TArray<FFields> Options(Queue.GetData() + 1, Queue.Num() - 1);
			Options.StableSort([](const FFields& A, const FFields& B) { return FieldInt(A, 0) < FieldInt(B, 0); });
			TArray<FFields> Sorted = { Queue[0] };
			Sorted.Append(Options);

			Call.LatentState = { FieldsToValue(FRunQueuedState().ToFields()), RowsToValue(Sorted) };
			return DriveQueuedPrompts(Call);
		};

		Command.Poll = [](FBangoCommandCall& Call)
		{
			return DriveQueuedPrompts(Call);
		};

		Command.Abandoned = [](FBangoCommandCall& Call)
		{
			FFields StateFields;
			if (Call.LatentState.Num() < 1 || !ValueToFields(Call.LatentState[0], StateFields))
			{
				return EBangoCommandResult::Done;
			}
			FRunQueuedState State;
			State.FromFields(StateFields);
			UYapSubsystem* Yap = GetYap(Call);
			if (Yap && State.Phase == 1)
			{
				Yap->CancelPrompt(FYapPromptHandle::FromString(State.PromptHandle));
			}
			FFields LineFields;
			if (State.Phase == 2 && Call.LatentState.Num() > 2 && ValueToFields(Call.LatentState[2], LineFields))
			{
				FLineRecord Line;
				Line.FromFields(LineFields);
				CancelLine(Call, Line);
			}
			return EBangoCommandResult::Done;
		};

		Register(Command);
	}
}

namespace BangoYapPrivate
{
	// ============================================================================================
	// @character SetSpeechFocus(@other);, @character ClearSpeechFocus(); and GetSpeechFocus(@character) -> entity

	/** A focus command's character: its entity name, checked to be a character. */
	static bool ReadFocusCharacter(const FBangoCommandCall& Call, const FBangoValue& Value, const TCHAR* What, FName& OutName, FString& OutError)
	{
		FResolvedSpeaker Resolved;
		return ValueToEntityName(Value, What, OutName, OutError) && ResolveSpeaker(Call, OutName, What, Resolved, OutError);
	}

	static void RegisterSpeechFocus()
	{
		{
			FBangoCommand Command;
			Command.Signature = FBangoCommandSignature::Make(TEXT("SetSpeechFocus"))
				.Target(FBangoType::Entity())
				.Param(TEXT("Character"), FBangoType::Entity(), TEXT("Who the target character talks to (@name)"))
				.InCategory(Category)
				.Describe(TEXT("Sets who a character (@name) is talking to: their lines are directed at them, until it's changed (or ClearSpeechFocus)."));

			Command.Start = [](FBangoCommandCall& Call)
			{
				UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
				if (!BangoYap)
				{
					return Call.Fail(NoYapError);
				}

				FName CharacterKey;
				FString Error;
				if (!ReadFocusCharacter(Call, Call.Target, TEXT("The character"), CharacterKey, Error))
				{
					return Call.Fail(Error);
				}

				const FBangoValue* Focus = Arg(Call, 0);
				if (!Focus)
				{
					return Call.Fail(TEXT("Who they talk to is nil. To have them talk to no one, use ClearSpeechFocus."));
				}

				FName FocusKey;
				if (!ReadFocusCharacter(Call, *Focus, TEXT("Who they talk to"), FocusKey, Error))
				{
					return Call.Fail(Error);
				}
				if (FocusKey == CharacterKey)
				{
					return Call.Fail(TEXT("A character can't talk to themselves (SetSpeechFocus)."));
				}

				BangoYap->SetSpeechFocus(CharacterKey, FocusKey);
				return EBangoCommandResult::Done;
			};

			Register(Command);
		}

		{
			FBangoCommand Command;
			Command.Signature = FBangoCommandSignature::Make(TEXT("ClearSpeechFocus"))
				.Target(FBangoType::Entity())
				.InCategory(Category)
				.Describe(TEXT("The character talks to no one: their lines aren't directed at anyone (SetSpeechFocus)."));

			Command.Start = [](FBangoCommandCall& Call)
			{
				UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
				if (!BangoYap)
				{
					return Call.Fail(NoYapError);
				}
				if (Call.Target.IsNil() || Call.Target.GetType() != FBangoType::Entity())
				{
					return Call.Fail(TEXT("The character is nil."));
				}

				// Not checked to be here: clearing a focus that isn't there does nothing.
				BangoYap->SetSpeechFocus(Call.Target.GetEntity(), NAME_None);
				return EBangoCommandResult::Done;
			};

			Register(Command);
		}

		{
			FBangoCommand Command;
			Command.Signature = FBangoCommandSignature::Make(TEXT("GetSpeechFocus"))
				.Param(TEXT("Character"), FBangoType::Entity(), TEXT("The character (@name)"))
				.Returns(FBangoType::Entity())
				.InCategory(Category)
				.Describe(TEXT("Who a character is talking to, or nil if no one (SetSpeechFocus)."));

			Command.Start = [](FBangoCommandCall& Call)
			{
				UBangoYapSubsystem* BangoYap = GetBangoYap(Call);
				if (!BangoYap)
				{
					return Call.Fail(NoYapError);
				}

				const FBangoValue* Character = Arg(Call, 0);
				if (!Character || Character->GetType() != FBangoType::Entity())
				{
					return Call.Fail(TEXT("The character is nil."));
				}

				const FName Focus = BangoYap->GetSpeechFocus(Character->GetEntity());
				Call.Result = Focus.IsNone() ? FBangoValue::MakeNil(FBangoType::Entity()) : FBangoValue::MakeEntity(Focus);
				return EBangoCommandResult::Done;
			};

			Register(Command);
		}
	}
	// ============================================================================================
	// QueuedPromptCount() -> int

	static void RegisterQueuedPromptCount()
	{
		FBangoCommand Command;
		Command.Signature = FBangoCommandSignature::Make(TEXT("QueuedPromptCount"))
			.Returns(FBangoType::Int())
			.InCategory(Category)
			.Describe(TEXT("How many options Prompts(DEFERRED) blocks have queued so far for RunQueuedPrompts() (one per slot number). 0 when nothing is queued. For a deferred block's entry condition: `if (QueuedPromptCount() > 0)` offers an option only when another one was queued before it."));
		// Not Pure: the answer changes as blocks queue options.

		Command.Start = [](FBangoCommandCall& Call)
		{
			int32 Count = 0;
			if (UBangoYapSubsystem* BangoYap = GetBangoYap(Call))
			{
				Count = BangoYap->GetQueuedPromptCount(Call.InstanceId);
			}
			Call.Result = FBangoValue::MakeInt(Count);
			return EBangoCommandResult::Done;
		};

		Register(Command);
	}

	// ============================================================================================
	// Said("GJU356") -> bool, SaidCount("GJU356") -> int

	static void RegisterSaid()
	{
		for (const bool bCount : { false, true })
		{
			FBangoCommand Command;
			Command.Signature = FBangoCommandSignature::Make(bCount ? TEXT("SaidCount") : TEXT("Said"))
				.Param(TEXT("ID"), FBangoType::String(), TEXT("The line's ID: its text's key (TEXT(\"GJU356\", ...))"))
				.Returns(bCount ? FBangoType::Int() : FBangoType::Bool())
				.InCategory(Category)
				.Describe(bCount
					? TEXT("How many times the line with this ID has been said this playthrough (counted as it starts; a prompt option only when it's picked). Saved with the game; cleared by Reset Bango State.")
					: TEXT("Whether the line with this ID has been said this playthrough (counted as it starts, so a skipped line counts; a prompt option only when it's picked). Saved with the game; cleared by Reset Bango State."));
			// Not Pure: the answer changes as lines are said, so a condition or waitUntil calling it is checked each frame.

			Command.Start = [bCount](FBangoCommandCall& Call)
			{
				const FString ID = ReadString(Call, 0);
				if (ID.IsEmpty())
				{
					return Call.Fail(TEXT("Said needs a line's ID (its text's key)."));
				}
				const int32 Count = GetSaidCount(Call, ID);
				Call.Result = bCount ? FBangoValue::MakeInt(Count) : FBangoValue::MakeBool(Count > 0);
				return EBangoCommandResult::Done;
			};

			Register(Command);
		}
	}
}

void BangoYap::RegisterCommands()
{
	using namespace BangoYapPrivate;

	RegisterSpeech();
	RegisterSay();
	RegisterConversation();
	RegisterPrompts();
	RegisterRunQueuedPrompts();
	RegisterSpeechFocus();
	RegisterSaid();
	RegisterQueuedPromptCount();
}
