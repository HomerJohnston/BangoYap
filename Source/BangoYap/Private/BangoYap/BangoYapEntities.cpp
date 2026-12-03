#include "BangoYapEntities.h"

#include "BangoActorRegistry.h"
#include "BangoIDActorComponent.h"
#include "BangoYap/BangoYapLog.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "YapBase/YapCharacterComponent.h"

namespace BangoYapEntitiesPrivate
{
	FDelegateHandle InitializedHandle;
	FDelegateHandle UninitializedHandle;
	FDelegateHandle NamerHandle;

	/** The registry for Component's world, if it's a game world. */
	UBangoActorRegistry* GetRegistry(const UYapCharacterComponent& Component)
	{
		const UWorld* World = Component.GetWorld();
		return World && World->IsGameWorld() ? UBangoActorRegistry::Get(World) : nullptr;
	}

	void OnInitialized(UYapCharacterComponent* Component)
	{
		AActor* Actor = Component ? Component->GetOwner() : nullptr;
		const FName Name = Actor ? BangoYap::GetCharacterEntityName(*Actor) : NAME_None;
		UBangoActorRegistry* Registry = Name.IsNone() ? nullptr : GetRegistry(*Component);
		if (!Registry)
		{
			return;
		}

		FString Error;
		if (!Registry->RegisterPluginName(Name, Actor, BangoYap::GetEntityNameSource(), Error))
		{
			UE_LOG(LogBangoYap, Error, TEXT("%s: %s"), *Actor->GetActorNameOrLabel(), *Error);
		}
	}

	void OnUninitialized(UYapCharacterComponent* Component)
	{
		const AActor* Actor = Component ? Component->GetOwner() : nullptr;
		const FName Name = Component ? Component->GetCharacterID() : NAME_None;
		UBangoActorRegistry* Registry = Name.IsNone() ? nullptr : GetRegistry(*Component);
		if (Registry)
		{
			// Only takes back a name this source registered for this actor.
			Registry->UnregisterPluginName(Name, Actor, BangoYap::GetEntityNameSource());
		}
	}
}

FName BangoYap::GetEntityNameSource()
{
	static const FName Source(TEXT("Yap character"));
	return Source;
}

FName BangoYap::GetCharacterEntityName(const AActor& Actor)
{
	const UYapCharacterComponent* Character = UYapCharacterComponent::FindOn(&Actor);
	if (!Character)
	{
		return NAME_None;
	}

	// The actor's Bango ID name, if it has one, is its name (Bango ID names are unique: the way to place a character twice).
	const UBangoIDActorComponent* BangoID = Actor.FindComponentByClass<UBangoIDActorComponent>();
	if (BangoID && !BangoID->BangoName.IsNone())
	{
		return NAME_None;
	}
	return Character->GetCharacterID();
}

void BangoYap::RegisterEntityNames()
{
	using namespace BangoYapEntitiesPrivate;
	InitializedHandle = UYapCharacterComponent::OnInitialized().AddStatic(&OnInitialized);
	UninitializedHandle = UYapCharacterComponent::OnUninitialized().AddStatic(&OnUninitialized);
	NamerHandle = UBangoActorRegistry::AddEntityNamer(GetEntityNameSource(), [](const UObject& Object) -> FName
	{
		const AActor* Actor = Cast<AActor>(&Object);
		return Actor ? GetCharacterEntityName(*Actor) : NAME_None;
	});
}

void BangoYap::UnregisterEntityNames()
{
	using namespace BangoYapEntitiesPrivate;
	UYapCharacterComponent::OnInitialized().Remove(InitializedHandle);
	UYapCharacterComponent::OnUninitialized().Remove(UninitializedHandle);
	UBangoActorRegistry::RemoveEntityNamer(NamerHandle);
	InitializedHandle.Reset();
	UninitializedHandle.Reset();
	NamerHandle.Reset();
}
