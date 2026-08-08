#include "Nests/HP_NestCommand.h"

#include "Nests/HP_CreatureSpawner.h"
#include "Nests/HP_BuildableNest.h"
#include "Nests/HP_NestComponent.h"
#include "Nests/HP_NestDirector.h"
#include "Nests/HP_NestSchematic.h"
#include "Fauna/HP_FaunaDirector.h"
#include "FGSchematicManager.h"
#include "FGCharacterPlayer.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "FGCreatureSubsystem.h"
#include "Creature/FGCreature.h"
#include "Creature/FGCreatureSpawner.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

AHP_NestCommand::AHP_NestCommand()
{
	CommandName = TEXT("nest");
	Usage = FText::FromString(TEXT("/nest spawn [type] | list | force | clear | unlock | attack | kill | biome | grudge [n] | pop [min] [max] | scan | debug show | director on|off | auto on|off | gate [phase|on|off] | body on|off | strength <n> [all] | faction <f> [all]"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;

	// Mêmes références de créatures que /spawn (ConstructorHelpers : constructeur UNIQUEMENT).
	static ConstructorHelpers::FClassFinder<AFGCreature> HogClass(
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C"));
	if (HogClass.Succeeded())
	{
		CreatureClasses.Add(TEXT("hog"), HogClass.Class);
	}
}

EExecutionStatus AHP_NestCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	const FString SubCommand = Arguments[0].ToLower();

	if (SubCommand == TEXT("spawn")) return HandleSpawn(Sender, Arguments);
	if (SubCommand == TEXT("list"))  return HandleList(Sender);
	if (SubCommand == TEXT("force")) return HandleForce(Sender);
	if (SubCommand == TEXT("clear")) return HandleClear(Sender);
	if (SubCommand == TEXT("unlock")) return HandleUnlock(Sender);
	if (SubCommand == TEXT("attack")) return HandleAttack(Sender);
	if (SubCommand == TEXT("kill"))  return HandleKill(Sender);
	if (SubCommand == TEXT("gate"))  return HandleGate(Sender, Arguments);
	if (SubCommand == TEXT("biome")) return HandleBiome(Sender);
	if (SubCommand == TEXT("grudge")) return HandleGrudge(Sender, Arguments);
	if (SubCommand == TEXT("pop")) return HandlePopulation(Sender, Arguments);
	if (SubCommand == TEXT("scan")) return HandleScan(Sender, Arguments);
	if (SubCommand == TEXT("debug"))
	{
		AHP_NestDirector* Director = AHP_NestDirector::Get(this);
		if (!Director)
		{
			Sender->SendChatMessage(TEXT("Director introuvable."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		// "/nest debug show [on|off]" ; sans argument, bascule.
		const bool bEnable = (Arguments.Num() < 3)
			? !Director->IsNestDebugDrawEnabled()
			: (Arguments[2].ToLower() == TEXT("on") || Arguments[2] == TEXT("1"));

		Director->SetNestDebugDraw(bEnable);
		Sender->SendChatMessage(bEnable
			? FString::Printf(TEXT("Calque nids ON (%.0f m) : boite+mat, couleur = jauge, cercle = territoire. Bleu = spawner vanilla."),
				Director->DebugDrawRange / 100.f)
			: FString(TEXT("Calque nids OFF.")),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}
	if (SubCommand == TEXT("director"))
	{
		AHP_NestDirector* Director = AHP_NestDirector::Get(this);
		if (!Director)
		{
			Sender->SendChatMessage(TEXT("Director introuvable."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		const bool bEnable = (Arguments.Num() < 2) ? !Director->bEnabled
		                                           : (Arguments[1].ToLower() == TEXT("on") || Arguments[1] == TEXT("1"));
		Director->bEnabled = bEnable;
		Sender->SendChatMessage(bEnable
			? TEXT("Attaques automatiques ON : l'orchestrateur (director de faune) relance des qu'un nid est pret.")
			: TEXT("Attaques automatiques COUPEES : les nids n'attaquent plus qu'a la main (/nest attack)."),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}
	if (SubCommand == TEXT("auto"))
	{
		// Figer l'accumulation permet de poser une jauge a la main et de la voir RESTER la, le
		// temps de tester un seuil. Sinon l'accumulation ecrase la valeur forcee entre deux essais.
		const bool bEnable = (Arguments.Num() < 2) ? !UHP_NestComponent::bAccumulationEnabled
		                                           : (Arguments[1].ToLower() == TEXT("on") || Arguments[1] == TEXT("1"));
		UHP_NestComponent::bAccumulationEnabled = bEnable;
		Sender->SendChatMessage(bEnable ? TEXT("Accumulation des nids ON.") : TEXT("Accumulation des nids FIGEE."),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}
	if (SubCommand == TEXT("body"))
	{
		// Le corps frappable des nids (chemin legitime de destruction). OFF n'efface pas les corps
		// deja poses — ils partiront avec leur cellule ; ON les fait reapparaitre au tourniquet de
		// promotion (~5 s).
		const bool bEnable = (Arguments.Num() < 2) ? !UHP_NestComponent::bNestBodiesEnabled
		                                           : (Arguments[1].ToLower() == TEXT("on") || Arguments[1] == TEXT("1"));
		UHP_NestComponent::bNestBodiesEnabled = bEnable;
		Sender->SendChatMessage(bEnable
			? TEXT("Corps de nids ON : chaque nid promu recoit son monticule frappable (~5 s).")
			: TEXT("Corps de nids OFF : plus de nouveaux corps (les poses partiront avec leur cellule)."),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}
	if (SubCommand == TEXT("strength") || SubCommand == TEXT("faction"))
	{
		return HandleNestProperty(Sender, SubCommand, Arguments);
	}

	Sender->SendChatMessage(FString::Printf(TEXT("Sous-commande inconnue '%s'. Usage : %s"),
		*SubCommand, *Usage.ToString()), FLinearColor::Red);
	return EExecutionStatus::BAD_ARGUMENTS;
}

EExecutionStatus AHP_NestCommand::HandleSpawn(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	UWorld* World = GetWorld();
	if (!PlayerController || !World)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// 1) Résoudre le type demandé (défaut : hog)
	const FString RequestedType = Arguments.Num() >= 2 ? Arguments[1].ToLower() : TEXT("hog");
	TSubclassOf<AFGCreature>* FoundClass = CreatureClasses.Find(RequestedType);
	if (!FoundClass || !FoundClass->Get())
	{
		FString Available;
		for (const TPair<FString, TSubclassOf<AFGCreature>>& Pair : CreatureClasses)
		{
			Available += Pair.Key + TEXT(" ");
		}
		Sender->SendChatMessage(FString::Printf(TEXT("Type inconnu '%s'. Disponibles : %s"),
			*RequestedType, *Available), FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	// 2) Position : NestDistance devant le joueur, recalée au sol par un trace vertical
	APawn* Pawn = PlayerController->GetPawn();
	const FVector Forward = Pawn ? Pawn->GetActorForwardVector() : FVector::ForwardVector;
	FVector NestLocation = PlayerController->GetPawnLocation() + Forward * NestDistance;

	FHitResult GroundHit;
	const FVector TraceStart = NestLocation + FVector(0.f, 0.f, 500.f);
	const FVector TraceEnd = NestLocation - FVector(0.f, 0.f, 5000.f);
	if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic))
	{
		NestLocation = GroundHit.ImpactPoint;
	}

	// 3) Spawn différé : ConfigureNest DOIT passer avant BeginPlay (voir doc, étape 1)
	const FTransform SpawnTransform(FRotator::ZeroRotator, NestLocation);
	AHP_CreatureSpawner* Spawner = World->SpawnActorDeferred<AHP_CreatureSpawner>(
		AHP_CreatureSpawner::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Spawner)
	{
		Sender->SendChatMessage(TEXT("Echec du spawn du nid."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}
	Spawner->ConfigureNest(FoundClass->Get(), MinCreatures, MaxCreatures, NestSpawnRadius);
	UGameplayStatics::FinishSpawningActor(Spawner, SpawnTransform);

	// Navmesh autour du nid, sinon les créatures n'ont nulle part où apparaître.
	Spawner->RegisterAsNavigationInvoker(true);

	// 4) Vérifier l'enregistrement au subsystem (le ❓ n°1 du doc, tranché en jeu) :
	// si BeginPlay ne l'a pas fait tout seul, on force et on le dit dans le chat.
	bool bAutoRegistered = false;
	AFGCreatureSubsystem* CreatureSubsystem = AFGCreatureSubsystem::Get(World);
	if (CreatureSubsystem)
	{
		for (const FSpawnerInfo& Info : CreatureSubsystem->GetAllSpawners())
		{
			if (Info.Spawner == Spawner) { bAutoRegistered = true; break; }
		}
		if (!bAutoRegistered)
		{
			CreatureSubsystem->RegisterSpawner(Spawner);
		}
	}

	Sender->SendChatMessage(FString::Printf(
		TEXT("Nid '%s' pose a %.0f m (%d-%d creatures, rayon %.0f m). Subsystem : %s."),
		*RequestedType, NestDistance / 100.f, MinCreatures, MaxCreatures, NestSpawnRadius / 100.f,
		bAutoRegistered ? TEXT("auto-enregistre") : TEXT("enregistrement force")),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleUnlock(UCommandSender* Sender)
{
	// Filet de secours : normalement AHP_DevUnlockSubsystem a déjà tout débloqué au chargement.
	// Reste utile si l'auto-déblocage est coupé, ou pour re-tester la chaîne à la main.
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	AFGSchematicManager* SchematicManager = AFGSchematicManager::Get(PlayerController->GetWorld());
	if (!SchematicManager)
	{
		Sender->SendChatMessage(TEXT("Gestionnaire de schematics introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (SchematicManager->IsSchematicPurchased(UHP_NestSchematic::StaticClass()))
	{
		Sender->SendChatMessage(
			TEXT("Nid deja debloque. Menu de construction (Q) > Organisation > Tours."),
			FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	AFGCharacterPlayer* AccessInstigator = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
	SchematicManager->GiveAccessToSchematic(UHP_NestSchematic::StaticClass(), AccessInstigator);

	Sender->SendChatMessage(
		TEXT("Nid debloque. Menu de construction (Q) > Organisation > Tours."),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleAttack(UCommandSender* Sender)
{
	// Force la decision sur le nid le plus proche, seuil ignore : on teste la CHAINE (choix de
	// cible + spawn + marche) sans attendre que la jauge se remplisse.
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	UHP_NestComponent* Nest = UHP_NestComponent::FindNearest(PlayerController->GetPawnLocation());
	if (!Nest)
	{
		Sender->SendChatMessage(TEXT("Aucun nid pose."), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	const int32 Sent = Nest->TryLaunchAssault(/*bForce=*/true);

	// Plus rien a notifier : l'orchestrateur (director de faune) compte les GROUPES d'assaut
	// eux-memes — un assaut lance a la main est vu comme n'importe quel autre.
	if (Sent <= 0)
	{
		// Deux causes possibles, et les distinguer evite de chercher un bug la ou il n'y en a pas.
		Sender->SendChatMessage(
			TEXT("Aucun assaut : rien a attaquer a portee (construis quelque chose pres du nid), ou plafond de creatures atteint."),
			FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("Assaut lance : %d creature(s) vers la cellule (%d,%d). Force restante %.1f."),
			Sent, Nest->LastTargetCell.X, Nest->LastTargetCell.Y, Nest->GetStrength()),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandlePopulation(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	// `/nest pop` : etat. `/nest pop <min> [max]` : regle et REAPPLIQUE tout de suite a tous les
	// nids charges. Regler sans reappliquer obligerait a recharger la partie entre deux essais,
	// c'est-a-dire a ne jamais comparer deux valeurs dans la meme session.
	AHP_NestDirector* Director = AHP_NestDirector::Get(this);
	if (!Director)
	{
		Sender->SendChatMessage(TEXT("Director introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() >= 2)
	{
		const int32 NewMin = FMath::Max(1, FCString::Atoi(*Arguments[1]));
		const int32 NewMax = (Arguments.Num() >= 3) ? FMath::Max(NewMin, FCString::Atoi(*Arguments[2])) : NewMin;

		// On ecrase l'entree de la phase COURANTE, pas tout le tableau : c'est celle qu'on est en
		// train d'observer en jeu, et les autres phases restent reglables independamment.
		const int32 PhaseIndex = FMath::Clamp(Director->GetGamePhaseIndex(), 0,
			FMath::Max(0, Director->PopulationByPhase.Num() - 1));
		if (Director->PopulationByPhase.IsValidIndex(PhaseIndex))
		{
			Director->PopulationByPhase[PhaseIndex] = FInt32Interval(NewMin, NewMax);
		}
		Director->bReinforceSpawners = true;

		int32 Applied = 0;
		for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
		{
			UHP_NestComponent* Nest = Weak.Get();
			if (IsValid(Nest) && Director->ReinforceSpawner(Nest->GetLinkedSpawner()))
			{
				++Applied;
			}
		}

		Sender->SendChatMessage(
			FString::Printf(TEXT("Population %d-%d pour la phase %d. Applique a %d nid(s) charge(s) sur %d."),
				NewMin, NewMax, PhaseIndex + 1, Applied, UHP_NestComponent::GetAll().Num()),
			FLinearColor::Green);
		Sender->SendChatMessage(
			TEXT("  Les creatures deja apparues ne se dedoublent pas : le renfort se voit au prochain spawn du lieu."),
			FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	const FInt32Interval Target = Director->GetTargetPopulation();
	Sender->SendChatMessage(
		FString::Printf(TEXT("Phase %d -> population %d-%d par spawner | %d renforce(s) cette session | renfort %s"),
			Director->GetGamePhaseIndex() + 1, Target.Min, Target.Max,
			Director->GetReinforcedCount(), Director->bReinforceSpawners ? TEXT("ON") : TEXT("OFF")),
		FLinearColor::White);

	// La table entiere : c'est elle qu'on regle, autant la voir d'un coup d'oeil.
	for (int32 i = 0; i < Director->PopulationByPhase.Num(); ++i)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("  phase %d : %d-%d"), i + 1,
				Director->PopulationByPhase[i].Min, Director->PopulationByPhase[i].Max),
			FLinearColor::White);
	}
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleGrudge(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	// `/nest grudge` seul : etat des rancunes. `/nest grudge <n> [faction]` : en poser une.
	//
	// Le deuxieme est indispensable pour regler GrievancePerNestLost : sans lui, verifier ce que
	// donnent cinq nids perdus demanderait de detruire cinq nids et d'attendre — et une fois
	// detruits, on ne peut plus revenir en arriere pour comparer.
	AHP_NestDirector* Director = AHP_NestDirector::Get(this);
	if (!Director)
	{
		Sender->SendChatMessage(TEXT("Director introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	static const EHP_NestFaction AllFactions[] = {
		EHP_NestFaction::Neutral, EHP_NestFaction::Forest, EHP_NestFaction::Desert,
		EHP_NestFaction::Cave, EHP_NestFaction::Swamp
	};

	if (Arguments.Num() < 2)
	{
		for (const EHP_NestFaction Faction : AllFactions)
		{
			Sender->SendChatMessage(
				FString::Printf(TEXT("%-7s : %d nid(s) perdu(s) -> accumulation x%.2f"),
					*UHP_NestComponent::FactionToString(Faction),
					Director->GetNestsLost(Faction), Director->GetGrievanceMultiplier(Faction)),
				FLinearColor::White);
		}
		return EExecutionStatus::COMPLETED;
	}

	const int32 Count = FCString::Atoi(*Arguments[1]);

	// Sans faction precisee, celle du biome ou l'on se tient : c'est presque toujours celle qu'on
	// veut regler, et ca evite d'avoir a savoir comment le mod a nomme le coin ou l'on est.
	EHP_NestFaction Target = EHP_NestFaction::Neutral;
	if (Arguments.Num() >= 3)
	{
		const FString Wanted = Arguments[2].ToLower();
		if (Wanted == TEXT("foret") || Wanted == TEXT("forest"))      Target = EHP_NestFaction::Forest;
		else if (Wanted == TEXT("desert"))                            Target = EHP_NestFaction::Desert;
		else if (Wanted == TEXT("grottes") || Wanted == TEXT("cave")) Target = EHP_NestFaction::Cave;
		else if (Wanted == TEXT("marais") || Wanted == TEXT("swamp")) Target = EHP_NestFaction::Swamp;
		else if (Wanted != TEXT("neutre") && Wanted != TEXT("neutral"))
		{
			Sender->SendChatMessage(TEXT("Factions : neutre | foret | desert | grottes | marais"), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}
	}
	else if (AFGPlayerController* PlayerController = Sender->GetPlayer())
	{
		Target = Director->ResolveFaction(PlayerController->GetPawnLocation(), nullptr);
	}

	Director->SetNestsLost(Target, Count);
	Sender->SendChatMessage(
		FString::Printf(TEXT("Rancune %s : %d nid(s) perdu(s) -> accumulation x%.2f sur les nids restants."),
			*UHP_NestComponent::FactionToString(Target), Count, Director->GetGrievanceMultiplier(Target)),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleBiome(UCommandSender* Sender)
{
	// Le cheat de verification de #31 : se planter quelque part et lire ce que le mod croit voir.
	// Sans lui, une faction fausse ne se remarquerait qu'en v0.5, quand elle choisira les especes.
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	AHP_NestDirector* Director = AHP_NestDirector::Get(this);
	if (!Director)
	{
		Sender->SendChatMessage(TEXT("Director introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const FVector Location = PlayerController->GetPawnLocation();
	const FString Biome = Director->GetBiomeNameAt(Location);
	const EHP_NestFaction Faction = Director->ResolveFaction(Location, nullptr);

	Sender->SendChatMessage(
		Biome.IsEmpty()
			? FString::Printf(TEXT("Aucun volume d'atmosphere ici : faction par repli = %s."),
				*UHP_NestComponent::FactionToString(Faction))
			: FString::Printf(TEXT("Biome '%s' -> faction %s."),
				*Biome, *UHP_NestComponent::FactionToString(Faction)),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleKill(UCommandSender* Sender)
{
	// Le cheat qui tient lieu d'arme, en attendant que detruire un nid soit un acte de jeu (#65).
	// C'est LUI qui prouve #37 : on tue le nid le plus proche, on regarde le HUD des voisins, et
	// leur gain doit tomber a zero puis remonter lentement.
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	AHP_NestDirector* Director = AHP_NestDirector::Get(this);
	if (!Director)
	{
		Sender->SendChatMessage(TEXT("Director introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	UHP_NestComponent* Nest = UHP_NestComponent::FindNearest(PlayerController->GetPawnLocation());
	if (!Nest)
	{
		Sender->SendChatMessage(TEXT("Aucun nid a portee."), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	// On lit tout AVANT la destruction : apres, le composant est parti.
	const float Distance = FVector::Dist(PlayerController->GetPawnLocation(), Nest->GetNestLocation()) / 100.f;
	const float ReliefRadius = Nest->TerritoryRadius * Director->ReliefRadiusScale / 100.f;
	const bool bFromWorld = Nest->bFromWorldSpawner;
	const EHP_NestFaction Faction = Nest->Faction;

	Director->DestroyNest(Nest);

	Sender->SendChatMessage(
		FString::Printf(TEXT("Nid %s (%s) detruit a %.0f m. Il ne sera pas re-promu."),
			bFromWorld ? TEXT("(spawner de la carte)") : TEXT("(pose)"),
			*UHP_NestComponent::FactionToString(Faction), Distance),
		FLinearColor::Green);

	// Deux lignes, parce que ce sont deux effets OPPOSES et qu'ils doivent etre lus comme tels.
	Sender->SendChatMessage(
		FString::Printf(TEXT("  ici : calme sur %.0f m pendant %.0f min."),
			ReliefRadius, Director->ReliefDuration / 60.f),
		FLinearColor::Green);
	Sender->SendChatMessage(
		FString::Printf(TEXT("  faction %s : %d nid(s) perdu(s), les nids restants du biome accumulent x%.2f."),
			*UHP_NestComponent::FactionToString(Faction),
			Director->GetNestsLost(Faction), Director->GetGrievanceMultiplier(Faction)),
		FLinearColor::Yellow);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleGate(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	AHP_NestDirector* Nests = AHP_NestDirector::Get(this);
	if (!Fauna || !Nests)
	{
		Sender->SendChatMessage(TEXT("Director introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Sans argument : on LIT. C'est le cas le plus frequent — « pourquoi rien ne part ? » se repond
	// sans avoir a modifier quoi que ce soit, et sans ouvrir le verrou par accident.
	if (Arguments.Num() >= 2)
	{
		const FString Value = Arguments[1].ToLower();
		if (Value == TEXT("off") || Value == TEXT("0"))
		{
			Fauna->MinGamePhaseForAssaults = 0;
		}
		else if (Value == TEXT("on"))
		{
			Fauna->MinGamePhaseForAssaults = AHP_FaunaDirector::DefaultMinGamePhaseForAssaults;
		}
		else if (Value.IsNumeric())
		{
			// L'argument est une PHASE telle qu'affichee au joueur (1 = premiere), pas l'indice
			// 0-based du code : le HUD dit « phase 2 requise (actuelle 1) », taper 2 doit rendre ca.
			Fauna->MinGamePhaseForAssaults = FMath::Max(FCString::Atoi(*Value) - 1, 0);
		}
		else
		{
			Sender->SendChatMessage(TEXT("Usage : /nest gate [phase|on|off]  (off = aucune phase requise)."),
				FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}
	}

	const int32 Required = Fauna->MinGamePhaseForAssaults;
	const int32 Current = Nests->GetGamePhaseIndex();

	if (Required <= 0)
	{
		Sender->SendChatMessage(
			TEXT("Verrou de phase OUVERT : l'orchestrateur lance des assauts des qu'un nid est pret."),
			FLinearColor::Green);
	}
	else
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Verrou de phase : %s a partir de la phase %d (actuelle %s)."),
				Fauna->IsAssaultPhaseGateOpen() ? TEXT("OUVERT") : TEXT("FERME"),
				Required + 1,
				Current >= 0 ? *FString::FromInt(Current + 1) : TEXT("illisible")),
			Fauna->IsAssaultPhaseGateOpen() ? FLinearColor::Green : FLinearColor::Yellow);
	}

	// Reglage de SESSION : le dire ici evite le rapport de bug « ca remarche plus apres reload ».
	Sender->SendChatMessage(TEXT("  (reglage de session : un rechargement rend le defaut)"),
		FLinearColor::Gray);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleScan(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	// Compte les spawners de creatures DEJA POSES PAR LE JEU sur la carte.
	//
	// A quoi ca sert : #31 doit decider si "tous les spawners vanilla deviennent des nids" est
	// jouable et payable. A 80 spawners c'est trivial, a 800 il faut parler de plafonds et de
	// cout CPU. Cette commande remplace la discussion par un nombre.
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	UWorld* World = GetWorld();
	if (!PlayerController || !World)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Rayon optionnel en metres : "/nest scan 500" pour ne compter qu'autour de soi.
	const float RadiusM = (Arguments.Num() >= 2) ? FCString::Atof(*Arguments[1]) : 0.f;
	const float RadiusSq = FMath::Square(RadiusM * 100.f);
	const FVector PlayerLocation = PlayerController->GetPawnLocation();

	int32 Total = 0;
	int32 Ours = 0;
	int32 InRadius = 0;
	int32 TotalCreatures = 0;
	float NearestDistSq = TNumericLimits<float>::Max();

	// Espece -> nombre de spawners. La repartition dit quelles factions la carte propose
	// naturellement, ce qui est l'information qui manque a #31 pour attribuer les biomes.
	TMap<FString, int32> BySpecies;

	// Verdict du filtre d'hostilite, par espece. Afficher POURQUOI un spawner sera promu ou non
	// evite de deduire le comportement du filtre en regardant la carte — c'est comme ca qu'un
	// « et » a la place d'un « ou » est passe inapercu.
	TMap<FString, bool> HostileBySpecies;
	int32 Promotable = 0;

	for (TActorIterator<AFGCreatureSpawner> It(World); It; ++It)
	{
		AFGCreatureSpawner* Spawner = *It;
		if (!IsValid(Spawner))
		{
			continue;
		}

		// Les notres sont exclus du compte vanilla : sinon poser des nids fausserait la mesure.
		if (Spawner->IsA<AHP_CreatureSpawner>())
		{
			++Ours;
			continue;
		}

		++Total;
		TotalCreatures += Spawner->GetTotalNumCreatures();

		const float DistSq = FVector::DistSquared(PlayerLocation, Spawner->GetActorLocation());
		NearestDistSq = FMath::Min(NearestDistSq, DistSq);
		if (RadiusM > 0.f && DistSq <= RadiusSq)
		{
			++InRadius;
		}

		FString Species = TEXT("(inconnue)");
		if (const UClass* CreatureClass = Spawner->GetCreatureToSpawn())
		{
			Species = CreatureClass->GetName();
			// "Char_Hog_C" -> "Hog" : le prefixe et le suffixe sont du bruit a l'ecran.
			Species.RemoveFromStart(TEXT("Char_"));
			Species.RemoveFromEnd(TEXT("_C"));
		}
		const bool bHostile = UHP_NestComponent::IsHostileCreatureClass(Spawner->GetCreatureToSpawn());
		HostileBySpecies.FindOrAdd(Species) = bHostile;
		if (bHostile)
		{
			++Promotable;
		}

		BySpecies.FindOrAdd(Species) += 1;
	}

	if (Total == 0)
	{
		Sender->SendChatMessage(
			TEXT("Aucun spawner vanilla trouve. Zone pas encore chargee ? (le streaming ne charge que ce qui est proche)"),
			FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("Spawners vanilla charges : %d  dont %d promouvables  (%d creatures, %d spawners HP)"),
			Total, Promotable, TotalCreatures, Ours),
		FLinearColor::Green);

	Sender->SendChatMessage(
		FString::Printf(TEXT("Le plus proche a %.0f m%s"),
			FMath::Sqrt(NearestDistSq) / 100.f,
			(RadiusM > 0.f) ? *FString::Printf(TEXT("  |  %d dans %.0f m"), InRadius, RadiusM) : TEXT("")),
		FLinearColor::Green);

	// Especes triees par frequence : on veut savoir ce qui domine, pas tout lire.
	BySpecies.ValueSort([](int32 A, int32 B) { return A > B; });
	int32 Shown = 0;
	for (const TPair<FString, int32>& Pair : BySpecies)
	{
		if (Shown++ >= 8)
		{
			break;
		}
		const bool bHostile = HostileBySpecies.FindRef(Pair.Key);
		Sender->SendChatMessage(
			FString::Printf(TEXT("  %-22s %3d  %s"), *Pair.Key, Pair.Value,
				bHostile ? TEXT("HOSTILE -> nid") : TEXT("passif  -> ignore")),
			bHostile ? FLinearColor::Yellow : FLinearColor::Gray);
	}

	// ⚠️ Avertissement volontaire : ce chiffre est un MINORANT. Le world partition ne charge que
	// les cellules proches, donc scanner depuis sa base ne voit pas la carte entiere. Sans cette
	// ligne, on prendrait un compte partiel pour le total et on dimensionnerait #31 dessus.
	Sender->SendChatMessage(
		TEXT("NB : seuls les spawners des zones CHARGEES sont comptes — c'est un minorant, pas le total de la carte."),
		FLinearColor::Gray);

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleNestProperty(UCommandSender* Sender, const FString& Property, const TArray<FString>& Arguments)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() < 2)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Usage : /nest %s <valeur> [all]"), *Property),
			FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	// Par défaut le nid LE PLUS PROCHE : on règle celui qu'on a sous les yeux. `all` pour tous,
	// pratique pour amorcer une carte entière avant de tester les attaques concurrentes (#34).
	const bool bAll = Arguments.Num() >= 3 && Arguments[2].ToLower() == TEXT("all");
	const FVector PlayerLocation = PlayerController->GetPawnLocation();

	TArray<UHP_NestComponent*> Targets;
	if (bAll)
	{
		for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
		{
			if (UHP_NestComponent* Nest = Weak.Get())
			{
				Targets.Add(Nest);
			}
		}
	}
	else if (UHP_NestComponent* Nearest = UHP_NestComponent::FindNearest(PlayerLocation))
	{
		Targets.Add(Nearest);
	}

	if (Targets.Num() == 0)
	{
		Sender->SendChatMessage(TEXT("Aucun nid. Construis-en un, ou approche-toi d'un spawner hostile de la carte."), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	if (Property == TEXT("strength"))
	{
		const float Value = FCString::Atof(*Arguments[1]);
		for (UHP_NestComponent* Nest : Targets)
		{
			Nest->SetStrength(Value);
		}
		Sender->SendChatMessage(
			FString::Printf(TEXT("Force -> %.1f sur %d nid(s)."), Targets[0]->GetStrength(), Targets.Num()),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// faction
	const FString Wanted = Arguments[1].ToLower();
	EHP_NestFaction NewFaction = EHP_NestFaction::Neutral;
	if (Wanted == TEXT("foret") || Wanted == TEXT("forest")) NewFaction = EHP_NestFaction::Forest;
	else if (Wanted == TEXT("desert"))                       NewFaction = EHP_NestFaction::Desert;
	else if (Wanted == TEXT("grottes") || Wanted == TEXT("cave")) NewFaction = EHP_NestFaction::Cave;
	else if (Wanted == TEXT("marais") || Wanted == TEXT("swamp")) NewFaction = EHP_NestFaction::Swamp;
	else if (Wanted != TEXT("neutre") && Wanted != TEXT("neutral"))
	{
		Sender->SendChatMessage(
			TEXT("Factions : neutre | foret | desert | grottes | marais"),
			FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	for (UHP_NestComponent* Nest : Targets)
	{
		Nest->Faction = NewFaction;
	}
	Sender->SendChatMessage(
		FString::Printf(TEXT("Faction -> %s sur %d nid(s)."),
			*UHP_NestComponent::FactionToString(NewFaction), Targets.Num()),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleList(UCommandSender* Sender)
{
	UWorld* World = GetWorld();
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!World || !PlayerController)
	{
		return EExecutionStatus::UNCOMPLETED;
	}
	AFGCreatureSubsystem* CreatureSubsystem = AFGCreatureSubsystem::Get(World);
	const FVector PlayerLocation = PlayerController->GetPawnLocation();

	int32 Index = 0;
	for (TActorIterator<AHP_CreatureSpawner> It(World); It; ++It)
	{
		AHP_CreatureSpawner* Spawner = *It;

		int32 AliveCount = 0;
		for (AFGCreature* Creature : Spawner->GetCreatures())
		{
			if (IsValid(Creature)) { ++AliveCount; }
		}

		bool bRegistered = false;
		if (CreatureSubsystem)
		{
			for (const FSpawnerInfo& Info : CreatureSubsystem->GetAllSpawners())
			{
				if (Info.Spawner == Spawner) { bRegistered = true; break; }
			}
		}

		Sender->SendChatMessage(FString::Printf(
			TEXT("Nid %d : %.0f m, %s, %d creature(s) vivante(s), %d a spawner, subsystem: %s"),
			Index, FVector::Dist(PlayerLocation, Spawner->GetActorLocation()) / 100.f,
			Spawner->IsSpawnerActive() ? TEXT("ACTIF") : TEXT("inactif"),
			AliveCount, Spawner->GetNumUnspawnedCreatures(),
			bRegistered ? TEXT("oui") : TEXT("NON")),
			FLinearColor::White);
		++Index;
	}

	Sender->SendChatMessage(FString::Printf(TEXT("%d nid(s) HP dans le monde."), Index),
		Index > 0 ? FLinearColor::Green : FLinearColor::Yellow);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleForce(UCommandSender* Sender)
{
	AFGCreatureSubsystem* CreatureSubsystem = AFGCreatureSubsystem::Get(GetWorld());
	if (!CreatureSubsystem)
	{
		Sender->SendChatMessage(TEXT("FGCreatureSubsystem introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}
	CreatureSubsystem->ForceTriggerSpawnersInRange();
	Sender->SendChatMessage(TEXT("Spawn force des spawners a portee (nids inclus)."), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_NestCommand::HandleClear(UCommandSender* Sender)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return EExecutionStatus::UNCOMPLETED;
	}
	AFGCreatureSubsystem* CreatureSubsystem = AFGCreatureSubsystem::Get(World);

	int32 Removed = 0;
	for (TActorIterator<AHP_CreatureSpawner> It(World); It; ++It)
	{
		AHP_CreatureSpawner* Spawner = *It;
		Spawner->DestroyCreatures();
		if (CreatureSubsystem)
		{
			// Défensif : si EndPlay ne désenregistre pas, on évite une entrée fantôme.
			CreatureSubsystem->UnregisterSpawner(Spawner);
		}
		Spawner->Destroy();
		++Removed;
	}

	Sender->SendChatMessage(FString::Printf(TEXT("%d nid(s) detruit(s), creatures comprises."), Removed),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}
