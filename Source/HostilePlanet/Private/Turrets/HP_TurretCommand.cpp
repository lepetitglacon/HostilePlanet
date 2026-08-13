#include "Turrets/HP_TurretCommand.h"

#include "Turrets/HP_TargetingSubsystem.h"
#include "Turrets/HP_CrankTurret.h"
#include "Turrets/HP_TurretComponent.h"
#include "Turrets/HP_TurretSchematic.h"
#include "Turrets/HP_BuildableTurret.h"
#include "Turrets/HP_TurretBench.h"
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
	Usage = FText::FromString(TEXT("/turret | /turret unlock | /turret ammo [n] | /turret off [all] | /turret stats | /turret set <range|dmg|rate|debug> <v> | /turret targeting [set <cle> <v>] | /turret bench <T> [vague] [s] | bench ramp <T> [vague] | bench sim <T> <M> [s] | bench off"));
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

	// /turret targeting [set <cle> <valeur>] -> etat du ciblage partage (#54, lot 1).
	//
	// Le seul moyen de verifier que le registre ne ment pas : il doit lister TOUTES les tourelles
	// vivantes, y compris les tourelles-machines que l'ancien registre `ActiveTurrets` ratait.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("targeting"), ESearchCase::IgnoreCase))
	{
		AHP_TargetingSubsystem* Targeting = AHP_TargetingSubsystem::Get(PlayerController->GetWorld());
		if (!Targeting)
		{
			Sender->SendChatMessage(TEXT("Ciblage introuvable (subsystem non enregistre ?)."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("set"), ESearchCase::IgnoreCase))
		{
			if (Arguments.Num() < 4)
			{
				Sender->SendChatMessage(
					TEXT("Usage : /turret targeting set <tickhz|cellsize|maxtraces|losttl|losmove|losgrace|presentation|maxpertarget|asynclos> <valeur>"),
					FLinearColor::Red);
				return EExecutionStatus::UNCOMPLETED;
			}

			const float Value = FCString::Atof(*Arguments[3]);
			if (!Targeting->SetSetting(Arguments[2], Value))
			{
				Sender->SendChatMessage(
					FString::Printf(TEXT("Reglage inconnu : %s"), *Arguments[2]), FLinearColor::Red);
				return EExecutionStatus::UNCOMPLETED;
			}

			// On reaffiche la ligne complete : le clamp a pu corriger la valeur saisie, et le voir
			// vaut mieux que de le decouvrir au banc.
			for (const FString& Line : Targeting->GetSettingsReport())
			{
				Sender->SendChatMessage(Line, FLinearColor::Green);
			}
			return EExecutionStatus::COMPLETED;
		}

		for (const FString& Line : Targeting->GetReport())
		{
			Sender->SendChatMessage(Line, FLinearColor::Yellow);
		}
		return EExecutionStatus::COMPLETED;
	}

	// /turret bench ... -> le banc de defense (#81) : vagues sans fin contre un anneau de tourelles.
	//
	// C'est la commande qui remplit la carte benchmark : une ligne de log par vague, et en mode
	// ramp le point de rupture se trouve tout seul. `sim` joue la MEME bataille en pur calcul
	// (l'axe C : ce que coutera la resolution hors champ de #57).
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("bench"), ESearchCase::IgnoreCase))
	{
		// /turret bench off
		if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("off"), ESearchCase::IgnoreCase))
		{
			if (AHP_TurretBench* Bench = AHP_TurretBench::Get())
			{
				Bench->StopBench(TEXT("arrete par /turret bench off"));
				Sender->SendChatMessage(TEXT("Banc arrete. Bilan dans FactoryGame.log ([HP][bench])."), FLinearColor::Green);
			}
			else
			{
				Sender->SendChatMessage(TEXT("Aucun banc en cours."), FLinearColor::Yellow);
			}
			return EExecutionStatus::COMPLETED;
		}

		// /turret bench sim <T> <M> [s_simulees] -> la bataille en pur calcul, resultat immediat.
		if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("sim"), ESearchCase::IgnoreCase))
		{
			if (Arguments.Num() < 4)
			{
				Sender->SendChatMessage(TEXT("Usage : /turret bench sim <tourelles> <mobs> [s_simulees]"), FLinearColor::Red);
				return EExecutionStatus::BAD_ARGUMENTS;
			}

			const int32 SimTurrets = FCString::Atoi(*Arguments[2]);
			const int32 SimMobs = FCString::Atoi(*Arguments[3]);
			const float SimSeconds = Arguments.Num() >= 5 ? FCString::Atof(*Arguments[4]) : 120.f;

			const FString Report = AHP_TurretBench::RunNumericSim(SimTurrets, SimMobs, SimSeconds);
			Sender->SendChatMessage(Report, FLinearColor::Green);
			UE_LOG(LogTemp, Log, TEXT("[HP][bench] %s"), *Report);
			return EExecutionStatus::COMPLETED;
		}

		// /turret bench ramp <T> [vague]  |  /turret bench assault <T> <M> [dist_m]
		//                                 |  /turret bench <T> [vague] [intervalle_s]
		const bool bRamp = Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("ramp"), ESearchCase::IgnoreCase);
		const bool bAssault = Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("assault"), ESearchCase::IgnoreCase);
		const int32 ArgBase = (bRamp || bAssault) ? 2 : 1;

		// Sans argument chiffre : etat du banc en cours.
		if (Arguments.Num() <= ArgBase)
		{
			if (const AHP_TurretBench* Bench = AHP_TurretBench::Get())
			{
				TArray<FString> Lines;
				Bench->GetStatusLines(Lines);
				for (const FString& Line : Lines)
				{
					Sender->SendChatMessage(Line, FLinearColor::Yellow);
				}
				return EExecutionStatus::COMPLETED;
			}
			Sender->SendChatMessage(TEXT("Usage : /turret bench <tourelles> [vague] [intervalle_s] | ramp <T> [vague] | assault <T> <M> [dist_m] | sim <T> <M> | off"), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		const int32 TurretCount = FCString::Atoi(*Arguments[ArgBase]);
		const int32 WaveSize = Arguments.Num() > ArgBase + 1 ? FCString::Atoi(*Arguments[ArgBase + 1]) : 50;

		// Troisième chiffre : intervalle entre vagues (mode poches), ou distance de départ de
		// l'assaut en mètres (mode assaut) — l'intervalle y garde son défaut.
		const float Third = Arguments.Num() > ArgBase + 2 ? FCString::Atof(*Arguments[ArgBase + 2]) : 0.f;
		const float Interval = (!bAssault && Third > 0.f) ? Third : 3.f;
		const float AssaultDistM = (bAssault && Third > 0.f) ? Third : 150.f;

		if (TurretCount <= 0 || WaveSize <= 0)
		{
			Sender->SendChatMessage(TEXT("Tourelles et vague doivent etre > 0."), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		const AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
		if (!Player)
		{
			Sender->SendChatMessage(TEXT("Pas de personnage : le banc se pose autour du joueur."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		AHP_TurretBench* Bench = AHP_TurretBench::StartBench(
			PlayerController->GetWorld(), Player->GetActorLocation(), TurretCount, WaveSize, Interval,
			bRamp, bAssault, AssaultDistM);
		if (!Bench)
		{
			Sender->SendChatMessage(
				TEXT("Banc impossible : director de faune introuvable, ou aucun socle posable ici."),
				FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		Sender->SendChatMessage(FString::Printf(
			TEXT("Banc demarre [%s] : %d tourelle(s), vagues de %d%s. /hud pour l'etat, [HP][bench] dans le log, /turret bench off pour finir."),
			bAssault ? TEXT("assauts du director") : TEXT("poches noai"),
			TurretCount, WaveSize, bRamp ? TEXT(" (ramp : ca grossit jusqu'a rupture)") : TEXT("")),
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
		// LE POSTE DE TIR A MANIVELLE (#86) charge des REBARS, pas des munitions de tourelle — et il
		// n'a pas encore d'interface pour le faire à la main. Sans cette branche, son magasin serait
		// impossible à remplir et l'objet intestable.
		if (AHP_CrankTurret* CrankTurret = Cast<AHP_CrankTurret>(Buildable))
		{
			const int32 AddedRebars = CrankTurret->LoadAmmo(Count);
			Sender->SendChatMessage(
				FString::Printf(TEXT("%d rebar(s) charge(s). Magasin : %d."),
					AddedRebars, CrankTurret->GetAmmoCount()),
				AddedRebars > 0 ? FLinearColor::Green : FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}

		AHP_BuildableTurret* TurretBuilding = Cast<AHP_BuildableTurret>(Buildable);
		if (!TurretBuilding)
		{
			Sender->SendChatMessage(
				TEXT("Vise une vraie Tourelle de defense, ou un poste de tir a manivelle."),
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
