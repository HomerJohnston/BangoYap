#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "YapBase/YapTypes.h"
#include "BangoYapSubsystem.generated.h"

struct FBangoGlobalStore;

/** A character's speech focus changed (SetSpeechFocus): who they talk to (None: no one). Characters are Bango entity names. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBangoYapOnSpeechFocusChanged, FName, Character, FName, OldFocus, FName, NewFocus);

/**
 * BangoYap's bookkeeping for one world: which YapBase conversation each script's Conversation block stands for, and
 * each character's speech focus.
 *
 * A Conversation block has an ID of its own, in its block state, so it's saved with the script. Speech and prompts
 * find the block they're in (FBangoCommandCall::FindOpenBlock), and the YapBase conversation from its ID here; it's
 * opened again if it's gone (after a save is loaded).
 *
 * **Speech focus** is who a character is talking to: their lines are directed at them (taken when a line starts).
 * Characters are named by their Bango entity names (HoJo for @HoJo): an actor's (its Bango ID name, else its Yap character ID), or a
 * character's ID for one with no actor. It's kept in Bango's global variables, under a key scripts can't name, so Save Bango State
 * saves it and Load Bango State brings it back, with nothing more for the game to do. It's cleared when a world starts
 * (before the level's start script) and when it ends. Loading doesn't fire OnSpeechFocusChanged.
 */
UCLASS()
class BANGOYAP_API UBangoYapSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBangoYapSubsystem* Get(const UObject* WorldContext);

	/** The YapBase conversation for a Conversation block's ID, opened (or queued) if there isn't one. */
	FYapConversationHandle EnsureConversation(const FString& ConversationID, FName Name);

	/** The YapBase conversation for a Conversation block's ID, or an unset handle. */
	FYapConversationHandle FindConversation(const FString& ConversationID) const;

	/** The block is done with its conversation. */
	void ForgetConversation(const FString& ConversationID);

	/**
	 * Deferred prompts (`Prompts(DEFERRED) { ... }`, then `RunQueuedPrompts()`): the options queued by a script
	 * instance, as rows of fields (BangoYapCommands.cpp keeps their layout). Never saved: Bango's unbroken run
	 * "Yap.Prompt" keeps the script from waiting (so from being saved) while a queue is here, and RunQueuedPrompts
	 * takes it into its own call state before it waits.
	 */
	TArray<TArray<FText>>& GetPromptQueue(int64 InstanceId) { return PromptQueues.FindOrAdd(InstanceId); }
	/** The instance's queue, taken out (empty if it has none). */
	TArray<TArray<FText>> TakePromptQueue(int64 InstanceId);
	/** How many options the instance has queued so far (0 with no queue). Doesn't make a queue. */
	int32 GetQueuedPromptCount(int64 InstanceId) const
	{
		const TArray<TArray<FText>>* Queue = PromptQueues.Find(InstanceId);
		return Queue ? FMath::Max(Queue->Num() - 1, 0) : 0; // its first row is the prompt's own
	}
	/** Drops the instance's queue (its script ended with the run open). */
	void DropPromptQueue(int64 InstanceId) { PromptQueues.Remove(InstanceId); }

	/** Sets who the character (an entity name) is talking to (None: no one). False if there's no character, or it's themselves. */
	UFUNCTION(BlueprintCallable, Category = "Yap")
	bool SetSpeechFocus(FName Character, FName Focus);

	/** Who the character (an entity name) is talking to, or None. */
	UFUNCTION(BlueprintPure, Category = "Yap")
	FName GetSpeechFocus(FName Character) const;

	/** A character's speech focus was set: turn heads, move cameras. */
	UPROPERTY(BlueprintAssignable, Category = "Yap")
	FBangoYapOnSpeechFocusChanged OnSpeechFocusChanged;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** Bango's global store (on the game instance), or null outside a game. */
	FBangoGlobalStore* GetGlobalStore() const;

	/** Every character's focus, from the store. */
	TMap<FName, FName> ReadSpeechFocus() const;
	void WriteSpeechFocus(const TMap<FName, FName>& Focus);
	void ClearSpeechFocus();

	TMap<FString, FYapConversationHandle> Conversations;

	TMap<int64, TArray<TArray<FText>>> PromptQueues;
};
