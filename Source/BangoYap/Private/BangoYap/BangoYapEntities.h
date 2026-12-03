#pragma once

#include "CoreMinimal.h"

/**
 * Yap characters as Bango entities (BangoYap request 20): an actor with a Yap Character component is @HoJo in scripts,
 * by its character ID, with no Bango ID component needed.
 *
 * - Each Yap Character component, as it's initialized in a game world, has its character ID registered as its actor's
 *   entity name (UBangoActorRegistry::RegisterPluginName), and taken back as it goes. Not for an actor whose Bango ID
 *   component has a name: that name is the actor's (two actors playing Santa in one level each have one).
 * - A namer gives the same name when Bango asks (an actor's entity name made before its component registered; the
 *   editor's level names: completion, the name picker, labels over actors).
 */
namespace BangoYap
{
	/** The source Bango shows for these names: "Yap character". */
	FName GetEntityNameSource();

	/** The name Bango should know Actor by as a Yap character: its Yap Character component's ID, unless its Bango ID component has a name. */
	FName GetCharacterEntityName(const AActor& Actor);

	void RegisterEntityNames();
	void UnregisterEntityNames();
}
