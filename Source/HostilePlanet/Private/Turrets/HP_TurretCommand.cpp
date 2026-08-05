#include "Turrets/HP_TurretCommand.h"

#include "Turrets/HP_TurretComponent.h"
#include "Turrets/HP_TurretSchematic.h"
#include "Turrets/HP_BuildableTurret.h"
#include "FGInventoryComponent.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "FGCharacterPlayer.h"
#include "FGSchematicManager.h"
#include "Buildables/FGBuildable.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

AHP_TurretCommand::AHP_TurretCommand()
{
	CommandName = TEXT("turret");
	Usage = FText::FromString(TEXT("/turret | /turret unlock | /turret ammo [n] | /turret off [all] | /turret stats | /turret set <range|dmg|rate|debug> <v>"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = true;
}

namespace
{
	/** Bâtiment visé par le joueur (line trace caméra), ou null. */
	AFGBuildable* TraceAimedBuildable(const AFGPlayerController* PlayerController, float Reach)
	{
		const AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
		if (!Player)
		{
			return nullptr;
		}

		const UWorld* World = Player->GetWorld();
		if (!World)
		{
			return nullptr;
		}

		const FVector Start = Player->GetCameraComponentWorldLocation();
		const FVector End = Start + Player->GetCameraComponentForwardVector() * Reach;

		FCollisionQueryParams QueryParams;
		QueryParams.AddIgnoredActor(Player);

		FHitResult Hit;
		World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

		return Cast<AFGBuildable>(Hit.GetActor());
	}
}

EExecutionStatus AHP_TurretCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// /turret unlock -> debloque la recette de tourelle dans le menu de construction.
	//
	// Un schematic enregistre n'est PAS debloque tout seul : sa recette reste verrouillee tant que
	// le joueur n'a pas recu "acces" au schematic. EST_Custom n'est dans aucun arbre de milestone,
	// donc rien ne le debloque naturellement -> on le donne ici. C'est session-wide ET sauvegarde :
	// a lancer une seule fois par partie, la tourelle reste ensuite dans le menu pour toujours.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("unlock"), ESearchCase::IgnoreCase))
	{
		AFGSchematicManager* SchematicManager = AFGSchematicManager::Get(PlayerController->GetWorld());
		if (!SchematicManager)
		{
			Sender->SendChatMessage(TEXT("Gestionnaire de schematics introuvable."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		if (SchematicManager->IsSchematicPurchased(UHP_TurretSchematic::StaticClass()))
		{
			Sender->SendChatMessage(
				TEXT("Tourelle deja debloquee. Menu de construction > Organisation > Tours."),
				FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}

		AFGCharacterPlayer* AccessInstigator = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
		SchematicManager->GiveAccessToSchematic(UHP_TurretSchematic::StaticClass(), AccessInstigator);

		Sender->SendChatMessage(
			TEXT("Tourelle debloquee. Menu de construction (Q) > Organisation > Tours."),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// /turret ammo [n] -> charge n munitions dans la tourelle visee (defaut 50).
	//
	// Cheat de test : prouver la boucle munition -> tir -> douille SANS avoir a brancher un tapis.
	// N'a d'effet que sur une vraie "Tourelle de defense" (celle qui a un inventaire) ; sur un
	// batiment quelconque arme par /turret (munitions infinies), il n'y a rien a charger.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("ammo"), ESearchCase::IgnoreCase))
	{
		const int32 Count = Arguments.Num() >= 2 ? FCString::Atoi(*Arguments[1]) : 50;

		AFGBuildable* Buildable = TraceAimedBuildable(PlayerController, AimReach);
		if (!Buildable)
		{
			Sender->SendChatMessage(TEXT("Aucun batiment vise."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		// Les munitions vivent dans l'inventaire d'entrée natif du manufacturer : seule la vraie
		// AHP_BuildableTurret en a un (un /turret sur un bâtiment quelconque tire en munitions infinies).
		AHP_BuildableTurret* TurretBuilding = Cast<AHP_BuildableTurret>(Buildable);
		if (!TurretBuilding)
		{
			Sender->SendChatMessage(
				TEXT("Vise une vraie Tourelle de defense (les autres tirent en munitions infinies)."),
				FLinearColor::Yellow);
			return EExecutionStatus::UNCOMPLETED;
		}

		UFGInventoryComponent* Input = TurretBuilding->GetInputInventory();
		if (!Input || !TurretBuilding->AmmoItemClass)
		{
			Sender->SendChatMessage(
				TEXT("Inventaire d'entree indisponible (recette pas encore initialisee ?)."),
				FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		const int32 Added = Input->AddStack(
			FInventoryStack(Count, TurretBuilding->AmmoItemClass), /*allowPartialAdd=*/true);

		Sender->SendChatMessage(
			FString::Printf(TEXT("%d munition(s) chargee(s). Stock : %d."), Added, TurretBuilding->GetAmmoCount()),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// /turret stats -> etat de toutes les tourelles.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("stats"), ESearchCase::IgnoreCase))
	{
		const TArray<UHP_TurretComponent*> Turrets = UHP_TurretComponent::GetAllTurrets();
		if (Turrets.Num() == 0)
		{
			Sender->SendChatMessage(TEXT("Aucune tourelle. Vise un batiment et tape /turret."), FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}

		Sender->SendChatMessage(FString::Printf(TEXT("%d tourelle(s) :"), Turrets.Num()), FLinearColor::Green);
		for (const UHP_TurretComponent* Turret : Turrets)
		{
			Sender->SendChatMessage(Turret->GetDebugLine(), FLinearColor::Yellow);
		}
		return EExecutionStatus::COMPLETED;
	}

	// /turret set <range|dmg|rate|debug> <v> -> reglage a chaud sur toutes les tourelles.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("set"), ESearchCase::IgnoreCase))
	{
		if (Arguments.Num() < 3)
		{
			Sender->SendChatMessage(TEXT("Usage : /turret set <range|dmg|rate|debug> <valeur>"), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		const FString& Key = Arguments[1];
		const float Value = FCString::Atof(*Arguments[2]);

		const TArray<UHP_TurretComponent*> Turrets = UHP_TurretComponent::GetAllTurrets();
		if (Turrets.Num() == 0)
		{
			Sender->SendChatMessage(TEXT("Aucune tourelle a regler."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		for (UHP_TurretComponent* Turret : Turrets)
		{
			if (Key.Equals(TEXT("range"), ESearchCase::IgnoreCase))
			{
				// Saisie en metres, stockage en cm (unite Unreal).
				Turret->Range = Value * 100.f;
			}
			else if (Key.Equals(TEXT("dmg"), ESearchCase::IgnoreCase))
			{
				Turret->Damage = Value;
			}
			else if (Key.Equals(TEXT("rate"), ESearchCase::IgnoreCase))
			{
				Turret->SetFireInterval(Value);
			}
			else if (Key.Equals(TEXT("debug"), ESearchCase::IgnoreCase))
			{
				Turret->bDrawDebug = !FMath::IsNearlyZero(Value);
			}
			else
			{
				Sender->SendChatMessage(TEXT("Cle inconnue. Attendu : range|dmg|rate|debug"), FLinearColor::Red);
				return EExecutionStatus::UNCOMPLETED;
			}
		}

		Sender->SendChatMessage(
			FString::Printf(TEXT("%s = %g sur %d tourelle(s)."), *Key, Value, Turrets.Num()),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// /turret off [all] -> retire la tourelle visee, ou toutes.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("off"), ESearchCase::IgnoreCase))
	{
		if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			const TArray<UHP_TurretComponent*> Turrets = UHP_TurretComponent::GetAllTurrets();
			for (UHP_TurretComponent* Turret : Turrets)
			{
				Turret->DestroyComponent();
			}

			Sender->SendChatMessage(
				FString::Printf(TEXT("%d tourelle(s) retiree(s)."), Turrets.Num()), FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		AFGBuildable* Buildable = TraceAimedBuildable(PlayerController, AimReach);
		if (!Buildable)
		{
			Sender->SendChatMessage(TEXT("Aucun batiment vise."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		if (UHP_TurretComponent::RemoveFrom(Buildable))
		{
			Sender->SendChatMessage(TEXT("Tourelle retiree."), FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		Sender->SendChatMessage(TEXT("Ce batiment n'est pas une tourelle."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// /turret -> transforme le batiment vise en tourelle.
	AFGBuildable* Buildable = TraceAimedBuildable(PlayerController, AimReach);
	if (!Buildable)
	{
		Sender->SendChatMessage(TEXT("Aucun batiment vise. Regarde une structure et reessaie."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Buildable->FindComponentByClass<UHP_TurretComponent>())
	{
		Sender->SendChatMessage(TEXT("Ce batiment est deja une tourelle."), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	const UHP_TurretComponent* Turret = UHP_TurretComponent::FindOrAdd(Buildable);
	if (!Turret)
	{
		Sender->SendChatMessage(TEXT("Impossible d'armer ce batiment."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("Tourelle armee : %.0f dmg / %.2fs, portee %.0fm."),
			Turret->Damage, Turret->FireInterval, Turret->Range / 100.f),
		FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}
