#include "Integrity/HP_RepairCommand.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"
#include "Integrity/HP_IntegritySubsystem.h"
#include "Integrity/HP_BuildableMaintenanceStation.h"
#include "Integrity/HP_RepairAgentComponent.h"
#include "Integrity/HP_IntegrityVfxComponent.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Resources/FGItemDescriptor.h"
#include "Buildables/FGBuildable.h"
#include "FGBuildableSubsystem.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

AHP_RepairCommand::AHP_RepairCommand()
{
	CommandName = TEXT("repair");
	Usage = FText::FromString(TEXT("/repair - repare le batiment vise (coute des kits) | /repair cheat [all] - gratuit, vise ou toute la carte | /repair cost - le prix | /repair kit [n] - diagnostic de l'item | /repair list - les abimes | /repair auto [on|off] - ronde du poste | /repair vfx [on|off] - fumee"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_RepairCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return EExecutionStatus::UNCOMPLETED;
	}

	// Lecture des mots-cles, dans n'importe quel ordre et a n'importe quelle place : « cheat all »
	// et « all cheat » font la meme chose. Un cheat qu'on tape a la main entre deux essais ne doit
	// pas obliger a se souvenir d'une syntaxe.
	bool bCheat = false;
	bool bAll = false;
	bool bCostOnly = false;
	for (const FString& Argument : Arguments)
	{
		if (Argument.Equals(TEXT("cheat"), ESearchCase::IgnoreCase)) { bCheat = true; }
		else if (Argument.Equals(TEXT("all"), ESearchCase::IgnoreCase)) { bAll = true; }
		else if (Argument.Equals(TEXT("cost"), ESearchCase::IgnoreCase)) { bCostOnly = true; }
	}

	// `all` implique la gratuite : facturer une remise a neuf de toute la carte n'aurait aucun sens
	// a l'echelle d'une usine, et c'est le cheat d'enchainement decrit par #52.
	if (bAll)
	{
		bCheat = true;
	}

	// --- Reparation gratuite de toute la carte (#52) -------------------------
	if (bCheat && bAll)
	{
		AFGBuildableSubsystem* BuildableSub = AFGBuildableSubsystem::Get(World);
		if (!BuildableSub)
		{
			return EExecutionStatus::UNCOMPLETED;
		}

		int32 Repaired = 0;
		for (AFGBuildable* Buildable : BuildableSub->GetAllBuildablesRef())
		{
			// On LIT sans creer : reparer « tout » ne doit pas attacher un composant aux milliers
			// de batiments intacts qui n'en ont jamais eu besoin.
			UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Buildable);
			if (Health && Health->GetIntegrity() < 1.f)
			{
				Health->SetIntegrity(1.f);
				++Repaired;
			}
		}

		Sender->SendChatMessage(
			FString::Printf(TEXT("%d batiment(s) remis a 100 %% (gratuit : cheat)."), Repaired),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// --- /repair kit [n] : diagnostic de l'item lui-meme ---------------------
	//
	// Ecrit parce qu'un craft refuse pour « espace insuffisant » avec des emplacements libres ne
	// laisse RIEN d'exploitable : ni message, ni log. Plutot que de continuer a supposer, on
	// demande au jeu ce qu'il pense de notre item — taille de pile, place disponible — et on tente
	// l'ajout directement, hors de l'etabli. Si l'ajout direct marche, le probleme est dans la
	// recette ou l'atelier ; s'il echoue, il est dans le descripteur.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("kit"), ESearchCase::IgnoreCase))
	{
		AFGCharacterPlayer* KitPlayer = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
		UFGInventoryComponent* KitInventory = KitPlayer ? KitPlayer->GetInventory() : nullptr;
		if (!KitInventory)
		{
			Sender->SendChatMessage(TEXT("Inventaire introuvable (a pied ?)."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		const TSubclassOf<UFGItemDescriptor> KitClass = UHP_MaintenanceKitDescriptor::StaticClass();
		const int32 Wanted = (Arguments.Num() >= 2) ? FMath::Max(1, FCString::Atoi(*Arguments[1])) : 1;

		const int32 StackSize = UFGItemDescriptor::GetStackSize(KitClass);
		const bool bHasSpace = KitInventory->HasEnoughSpaceForStack(FInventoryStack(Wanted, KitClass));

		Sender->SendChatMessage(
			FString::Printf(TEXT("Kit : taille de pile %d | forme %d | place pour %d ? %s | en poche %d"),
				StackSize, (int32)UFGItemDescriptor::GetForm(KitClass), Wanted,
				bHasSpace ? TEXT("OUI") : TEXT("NON"),
				KitInventory->GetNumItems(KitClass)),
			FLinearColor::White);

		const int32 Added = KitInventory->AddStack(FInventoryStack(Wanted, KitClass), /*allowPartialAdd=*/true);
		Sender->SendChatMessage(
			FString::Printf(TEXT("Ajout direct : %d/%d recu(s)."), Added, Wanted),
			Added > 0 ? FLinearColor::Green : FLinearColor::Red);

		// Une taille de pile a 0 est LE symptome a reconnaitre : le jeu ne sait pas combien d'items
		// tiennent dans un emplacement, donc aucun emplacement ne peut en accueillir, donc « espace
		// insuffisant » quoi qu'il y ait de libre.
		if (StackSize <= 0)
		{
			Sender->SendChatMessage(
				TEXT("^ taille de pile a 0 : c'est la cause. Le descripteur n'est pas lu comme le jeu l'attend."),
				FLinearColor::Red);
		}
		return EExecutionStatus::COMPLETED;
	}

	// --- /repair vfx [on|off] : le retour visuel des degats (#44) ------------
	//
	// Purement cosmetique, donc coupable a chaud : c'est la contrainte du ticket (« si ca pese, ca
	// saute »). Sans interrupteur, on ne saurait pas mesurer ce que ca coute.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("vfx"), ESearchCase::IgnoreCase))
	{
		bool bWanted = !UHP_IntegrityVfxComponent::IsEnabledGlobally();
		if (Arguments.Num() >= 2)
		{
			if (Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase)) { bWanted = true; }
			else if (Arguments[1].Equals(TEXT("off"), ESearchCase::IgnoreCase)) { bWanted = false; }
		}

		UHP_IntegrityVfxComponent::SetEnabledGlobally(bWanted);

		// Coupe : on eteint tout de suite ce qui brule deja, sinon les panaches restent figes.
		if (!bWanted)
		{
			if (AHP_IntegritySubsystem* Integrity = AHP_IntegritySubsystem::Get(this))
			{
				for (const TPair<FName, FHP_IntegritySaveData>& Pair : Integrity->GetDamaged())
				{
					if (UHP_IntegrityVfxComponent* Vfx = UHP_IntegrityVfxComponent::Find(Pair.Value.Building))
					{
						Vfx->SetEffectActive(false);
					}
				}
			}
		}

		Sender->SendChatMessage(
			FString::Printf(TEXT("Fumee sur les batiments abimes : %s."), bWanted ? TEXT("ALLUMEE") : TEXT("eteinte")),
			bWanted ? FLinearColor::Green : FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	// --- /repair auto [on|off] : la ronde de transition ----------------------
	//
	// Depuis que le poste ne repare plus lui-meme (la ronde est passee dans l'agent), il faut un
	// moyen de la faire tourner avant que le rumba ait un corps — sinon on perdrait le banc d'essai
	// entre les deux. Le poste porte donc un agent eteint, et ce cheat l'allume.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("auto"), ESearchCase::IgnoreCase))
	{
		AHP_BuildableMaintenanceStation* Station =
			AHP_BuildableMaintenanceStation::FindNearest(this, PlayerController->GetPawnLocation());
		if (!Station)
		{
			Sender->SendChatMessage(TEXT("Aucun poste de maintenance sur la carte. Pose-en un d'abord."), FLinearColor::Red);
			return EExecutionStatus::COMPLETED;
		}

		UHP_RepairAgentComponent* Agent = Station->GetStationAgent();
		if (!Agent)
		{
			Sender->SendChatMessage(TEXT("Ce poste n'a pas d'agent (version du mod incoherente ?)."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		// Sans argument, on bascule : un cheat qu'on tape entre deux essais ne doit pas obliger a se
		// souvenir de l'etat courant.
		bool bWanted = !Agent->IsRoundActive();
		if (Arguments.Num() >= 2)
		{
			if (Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase)) { bWanted = true; }
			else if (Arguments[1].Equals(TEXT("off"), ESearchCase::IgnoreCase)) { bWanted = false; }
		}

		Agent->SetRoundActive(bWanted);

		Sender->SendChatMessage(
			FString::Printf(TEXT("Ronde du poste : %s (rayon %.0f m, un passage toutes les %.0f s). Stock : %d kit(s), %d batterie(s). Repares : %d."),
				bWanted ? TEXT("ALLUMEE") : TEXT("eteinte"),
				Agent->RepairRadius / 100.f, Agent->RepairInterval,
				Station->GetKitCount(), Station->GetBatteryCount(), Station->GetRepairedTotal()),
			bWanted ? FLinearColor::Green : FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	// /repair list -> LA VUE de la carte #60, version texte : ou est le degat, combien ca coute.
	// Lit le registre des abimes (#43) — la meme source que le poste de maintenance, jamais un
	// parcours de tous les buildables.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("list"), ESearchCase::IgnoreCase))
	{
		AHP_IntegritySubsystem* Integrity = AHP_IntegritySubsystem::Get(this);
		if (!Integrity)
		{
			Sender->SendChatMessage(TEXT("Subsystem d'integrite introuvable."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		const FVector Here = PlayerController->GetPawnLocation();

		struct FDamagedLine
		{
			FString Text;
			float Dist = 0.f;
		};
		TArray<FDamagedLine> Entries;

		for (const TPair<FName, FHP_IntegritySaveData>& Pair : Integrity->GetDamaged())
		{
			AActor* Building = Pair.Value.Building;
			if (IsValid(Building))
			{
				const UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Building);
				const float BuildingIntegrity = Health ? Health->GetIntegrity()
					: (Pair.Value.MaxHealth > 0.f ? Pair.Value.Health / Pair.Value.MaxHealth : 0.f);
				const int32 Cost = Health
					? const_cast<UHP_BuildingHealthComponent*>(Health)->GetRepairCostInKits()
					: UHP_BuildingHealthComponent::GetFullRepairCostInKits(Building);

				FDamagedLine Line;
				Line.Dist = FVector::Dist(Here, Building->GetActorLocation());
				Line.Text = FString::Printf(TEXT("  %s : %.0f %%  a %.0f m  (%d kit(s))"),
					*Building->GetName(), BuildingIntegrity * 100.f, Line.Dist / 100.f, Cost);
				Entries.Add(MoveTemp(Line));
			}
			else
			{
				FDamagedLine Line;
				Line.Dist = TNumericLimits<float>::Max(); // en fin de liste : on ne sait pas ou c'est
				Line.Text = FString::Printf(TEXT("  (decharge) %s"), *Pair.Key.ToString());
				Entries.Add(MoveTemp(Line));
			}
		}

		if (Entries.Num() == 0)
		{
			Sender->SendChatMessage(TEXT("Aucun batiment abime : l'usine est saine."), FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		// Le plus proche d'abord : la question du joueur est « ou dois-je aller ? ».
		Entries.Sort([](const FDamagedLine& A, const FDamagedLine& B) { return A.Dist < B.Dist; });

		Sender->SendChatMessage(FString::Printf(TEXT("%d batiment(s) abime(s) :"), Entries.Num()), FLinearColor::Yellow);
		constexpr int32 MaxLines = 12;
		for (int32 Index = 0; Index < Entries.Num() && Index < MaxLines; ++Index)
		{
			Sender->SendChatMessage(Entries[Index].Text, FLinearColor::White);
		}
		if (Entries.Num() > MaxLines)
		{
			Sender->SendChatMessage(FString::Printf(TEXT("  ... et %d autres"), Entries.Num() - MaxLines), FLinearColor::White);
		}
		return EExecutionStatus::COMPLETED;
	}

	// --- Visee ---------------------------------------------------------------
	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
	if (!Player)
	{
		Sender->SendChatMessage(TEXT("Tu dois etre a pied pour viser un batiment."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const FVector Start = Player->GetCameraComponentWorldLocation();
	const FVector End = Start + Player->GetCameraComponentForwardVector() * AimReach;

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Player);

	FHitResult Hit;
	World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

	AFGBuildable* Buildable = Cast<AFGBuildable>(Hit.GetActor());
	if (!Buildable)
	{
		Sender->SendChatMessage(TEXT("Aucun batiment vise. Regarde une structure et reessaie."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Buildable);
	const float Integrity = Health ? Health->GetIntegrity() : 1.f;

	// --- /repair cost : le prix, sans rien payer -----------------------------
	if (bCostOnly || Integrity >= 1.f)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("%s : integrite %.0f %% | remise a neuf complete = %d kit(s) | ici et maintenant = %d kit(s)"),
				*Buildable->GetName(), Integrity * 100.f,
				UHP_BuildingHealthComponent::GetFullRepairCostInKits(Buildable),
				Health ? Health->GetRepairCostInKits() : 0),
			Integrity >= 1.f ? FLinearColor::Yellow : FLinearColor::White);

		if (!bCostOnly)
		{
			Sender->SendChatMessage(TEXT("Ce batiment est intact, rien a reparer."), FLinearColor::Yellow);
		}
		return EExecutionStatus::COMPLETED;
	}

	// --- /repair cheat : le batiment vise, sans payer ------------------------
	// Le pendant de /dmg. Sans lui, regler l'equilibrage demande de fabriquer des kits entre
	// chaque essai — et on finit par tester la chaine de production plutot que l'integrite.
	if (bCheat)
	{
		// Le prix se lit AVANT de reparer : une fois l'integrite a 100 %, il ne manque plus rien et
		// GetRepairCostInKits rendrait son minimum de 1. Le message annoncerait « prix normal :
		// 1 kit » pour une raffinerie a 5 % — un chiffre faux, et faux dans le sens qui rassure.
		const int32 WouldHaveCost = Health->GetRepairCostInKits();

		Health->SetIntegrity(1.f);
		Sender->SendChatMessage(
			FString::Printf(TEXT("%s repare a 100 %% (gratuit : cheat). Il aurait coute %d kit(s)."),
				*Buildable->GetName(), WouldHaveCost),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// --- Paiement ------------------------------------------------------------
	UFGInventoryComponent* Inventory = Player->GetInventory();
	if (!Inventory)
	{
		Sender->SendChatMessage(TEXT("Inventaire introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const int32 Cost = Health->GetRepairCostInKits();
	const int32 Owned = Inventory->GetNumItems(UHP_MaintenanceKitDescriptor::StaticClass());

	if (Owned < Cost)
	{
		// On dit le prix ET ce qu'on a : « pas assez » sans chiffre oblige a aller compter soi-meme.
		Sender->SendChatMessage(
			FString::Printf(TEXT("Il faut %d kit(s) de maintenance, tu en as %d."), Cost, Owned),
			FLinearColor::Red);
		return EExecutionStatus::COMPLETED;
	}

	Inventory->Remove(UHP_MaintenanceKitDescriptor::StaticClass(), Cost);
	Health->SetIntegrity(1.f);

	Sender->SendChatMessage(
		FString::Printf(TEXT("Repare a 100 %% pour %d kit(s). Reste %d."),
			Cost, Owned - Cost),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}
