#include "Core/HP_DevUnlockSubsystem.h"

#include "FGSchematicManager.h"
#include "FGSchematic.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPDevUnlock, Log, All);

namespace
{
	/** Le schematic vient-il de NOTRE module ? (et pas des 300 du jeu de base) */
	bool IsHostilePlanetClass(const UClass* Class)
	{
		// Les classes C++ vivent toutes dans le package /Script/<Module>. C'est le filtre le plus
		// simple qui ne peut pas se tromper de mod, et il ne demande aucune liste à tenir.
		const UPackage* Package = Class ? Class->GetOuterUPackage() : nullptr;
		return Package && Package->GetName() == TEXT("/Script/HostilePlanet");
	}
}

void AHP_DevUnlockSubsystem::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority() || !bAutoUnlockModSchematics)
	{
		return;
	}

	// Différé d'une seconde, et pas fait ici : au BeginPlay du subsystem, l'AFGSchematicManager
	// peut ne pas être prêt et le joueur pas encore possédé — GiveAccessToSchematic partirait
	// dans le vide. Un petit délai est plus robuste qu'un ordre d'initialisation supposé.
	GetWorld()->GetTimerManager().SetTimer(
		UnlockTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]() { UnlockAllModSchematics(); }),
		1.f, /*bLoop=*/false);
}

int32 AHP_DevUnlockSubsystem::UnlockAllModSchematics()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	AFGSchematicManager* SchematicManager = AFGSchematicManager::Get(World);
	if (!SchematicManager)
	{
		return 0;
	}

	// Instigateur : le joueur local s'il existe. Peut être nul (serveur dédié) — le déblocage
	// reste valide, c'est l'état de la partie qui compte, pas qui l'a déclenché.
	AFGCharacterPlayer* AccessInstigator = nullptr;
	if (const AFGPlayerController* PlayerController = Cast<AFGPlayerController>(World->GetFirstPlayerController()))
	{
		AccessInstigator = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
	}

	int32 Granted = 0;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!Class->IsChildOf(UFGSchematic::StaticClass()) || Class == UFGSchematic::StaticClass())
		{
			continue;
		}
		if (Class->HasAnyClassFlags(CLASS_Abstract) || !IsHostilePlanetClass(Class))
		{
			continue;
		}

		const TSubclassOf<UFGSchematic> SchematicClass(Class);
		if (SchematicManager->IsSchematicPurchased(SchematicClass))
		{
			continue;
		}

		SchematicManager->GiveAccessToSchematic(SchematicClass, AccessInstigator);
		++Granted;

		UE_LOG(LogHPDevUnlock, Log, TEXT("Schematic debloque : %s"), *Class->GetName());
	}

	if (Granted > 0)
	{
		UE_LOG(LogHPDevUnlock, Log, TEXT("%d schematic(s) HostilePlanet debloque(s)."), Granted);
	}

	return Granted;
}
