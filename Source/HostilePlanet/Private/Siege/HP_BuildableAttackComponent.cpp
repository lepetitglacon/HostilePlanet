#include "Siege/HP_BuildableAttackComponent.h"

#include "Siege/HP_BuildingHealthComponent.h"
#include "Creatures/HP_Creature.h"
#include "Nests/HP_BuildableNest.h"
#include "Creature/FGCreature.h"
#include "Creature/FGAction.h"
#include "AI/FGCreatureController.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "FGHealthComponent.h"
#include "FGBuildableSubsystem.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Fauna/HP_MobComponent.h" // l'étiquette qui relie la créature à sa vague (bilan du HUD)
#include "FGCharacterPlayer.h"
#include "EngineUtils.h"
#include "Buildables/FGBuildableConveyorBase.h"
#include "Buildables/FGBuildablePipeBase.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableHubTerminal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

FString UHP_BuildableAttackComponent::GetDebugStatus()
{
	AActor* Target = CurrentTarget.Get();
	return FString::Printf(TEXT("cible: %s"), Target ? *Target->GetName() : TEXT("aucune"));
}

void UHP_BuildableAttackComponent::SetMarchTarget(const FVector& InTarget)
{
	MarchTarget = InTarget;
	bHasMarchTarget = true;
}

void UHP_BuildableAttackComponent::BeginPlay()
{
	Super::BeginPlay();

	// L'IA ne tourne que côté autorité (serveur / solo).
	if (AActor* Owner = GetOwner())
	{
		if (Owner->GetLocalRole() != ROLE_Authority)
		{
			return;
		}
	}

	// La mort doit couper la boucle IMMÉDIATEMENT : le cadavre reste quelques secondes dans le
	// monde (ragdoll) et, sans ça, on continuerait à le piloter -> crash différé.
	if (AFGCreature* Creature = Cast<AFGCreature>(GetOwner()))
	{
		if (UFGHealthComponent* Health = Creature->GetHealthComponent())
		{
			Health->DeathDelegate.AddDynamic(this, &UHP_BuildableAttackComponent::OnCreatureDied);
		}
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			AttackTimerHandle, this, &UHP_BuildableAttackComponent::UpdateAttack,
			UpdateInterval, /*bLoop=*/true, /*FirstDelay=*/0.5f);
	}
}

void UHP_BuildableAttackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AFGCreature* Creature = Cast<AFGCreature>(GetOwner()))
	{
		if (UFGHealthComponent* Health = Creature->GetHealthComponent())
		{
			Health->DeathDelegate.RemoveDynamic(this, &UHP_BuildableAttackComponent::OnCreatureDied);
		}
	}

	StopAttackLoop();
	Super::EndPlay(EndPlayReason);
}

void UHP_BuildableAttackComponent::OnCreatureDied(AActor* DeadActor)
{
	StopAttackLoop();
}

void UHP_BuildableAttackComponent::StopAttackLoop()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackTimerHandle);
	}

	CurrentTarget = nullptr;
}

void UHP_BuildableAttackComponent::UpdateAttack()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}

	// Filet de sécurité si le delegate de mort n'a pas pu être branché : on ne pilote JAMAIS un mort.
	AFGCreature* Creature = Cast<AFGCreature>(Owner);
	if (!Creature || !Creature->IsAliveAndWell())
	{
		StopAttackLoop();
		return;
	}

	// RÉ-ASSERTION, et pas seulement au spawn. Une créature d'assaut n'a pas de spawner : le jeu la
	// considère comme ORPHELINE et arme un timer pour la tuer. On ne sait pas QUAND il l'arme (le
	// stub SML de `AFGCreature` est vide), donc un unique désamorçage au spawn pourrait arriver trop
	// tôt — et la créature disparaîtrait quelques secondes plus tard sans rien laisser à lire.
	// L'appel est idempotent et bon marché ; le refaire ici coûte moins qu'un assaut qui s'évapore.
	AHP_Creature::EnsurePersistent(Creature);

	AFGCreatureController* Controller = EnsureController();
	if (!Controller)
	{
		return; // pas encore possédé : on réessaiera au prochain tick
	}

	// Coupe le Behavior Tree FG — SANS le détruire. Le détruire (version précédente) forçait
	// `ReleaseToVanillaAI` à fabriquer un controller neuf, et les `UFGAction` d'une créature ne se
	// rebranchent jamais sur un second controller : le BT vanilla finissait par exécuter une
	// action au controller mort (crash AIModule des assauts de stingers, 2026-08-09). La règle du
	// FaunaDirector s'applique donc jusqu'ici : le controller — brain compris — vit aussi
	// longtemps que sa créature.
	//
	// `StopLogic` seul ne survit pas à l'aggro (un coup du joueur relance la logique), c'est ce
	// qui justifiait la destruction. À la place on RÉ-ASSERTE à chaque tour : un BT relancé vit au
	// pire un tick de notre boucle, et ses actions restent valides puisque le controller ne change
	// plus jamais.
	if (UBrainComponent* Brain = Controller->GetBrainComponent())
	{
		if (!bBrainStopped || Brain->IsRunning())
		{
			Brain->StopLogic(TEXT("HP_Siege"));
		}
	}
	if (!bBrainStopped)
	{
		bBrainStopped = true;

		// Moitié perception du sommeil (même recette que SleepController) : moins de stimuli,
		// c'est moins d'occasions pour le jeu de relancer la logique dans notre dos.
		if (UAIPerceptionComponent* Perception = Controller->GetPerceptionComponent())
		{
			Perception->SetComponentTickEnabled(false);
		}
	}

	// Prise en main de l'orientation, une seule fois : sans ça le modèle garde le regard hérité
	// du controller et se déplace en crabe pendant l'orbite.
	if (!bRotationConfigured)
	{
		bRotationConfigured = true;

		// Aucun focus : personne ne force le regard vers un acteur.
		Controller->ClearFocus(EAIFocusPriority::Gameplay);

		if (UCharacterMovementComponent* Movement = Creature->GetCharacterMovement())
		{
			if (bOrientToMovement)
			{
				Movement->bOrientRotationToMovement = true;      // le modèle suit sa trajectoire
				Movement->bUseControllerDesiredRotation = false; // ...et non la rotation du controller
				Movement->RotationRate = FRotator(0.f, SiegeRotationRate, 0.f);
			}
		}
	}
	const FVector OwnerLoc = Owner->GetActorLocation();
	const float Now = World->GetTimeSeconds();

	// Garde la cible tant qu'elle est valable ; sinon cherche le bâtiment suivant.
	// La cible n'est PAS lâchée parce qu'elle est loin : une fois engagée, la créature va au bout
	// (sinon, cible détruite + rien à 15 m = créature plantée sur les ruines).
	// Purge de la liste noire : une cible abandonnée redevient attaquable au bout d'un moment.
	IgnoredTargets.RemoveAll([Now](const FIgnoredTarget& Ignored)
	{
		return !Ignored.Building.IsValid() || Now >= Ignored.Until;
	});

	AActor* Target = CurrentTarget.Get();
	if (!IsValidTarget(Target))
	{
		Target = nullptr;
		CurrentTarget = nullptr;
	}

	// ON ABANDONNE UNE CIBLE QUI NE CÈDE PAS. Peu importe pourquoi — hors de portée réelle,
	// derrière un mur, pathfinding qui n'aboutit pas : si aucun coup n'a porté depuis
	// GiveUpTimeout, s'acharner ne mène nulle part. C'était le symptôme numéro un : une créature
	// qui mime un assaut pour l'éternité sur le bâtiment qu'elle ne peut pas toucher.
	if (Target && GiveUpTimeout > 0.f && (Now - LastHitOnTargetTime) >= GiveUpTimeout)
	{
		GiveUpOnTarget(Now);
		Target = nullptr;
	}

	// RÉÉVALUATION PÉRIODIQUE. Une cible prise une fois pour toutes ignorait tout ce que le joueur
	// pose PENDANT l'assaut — il pouvait rebâtir sous le nez de la horde sans être inquiété. On se
	// repose donc la question, mais on ne change que pour nettement mieux (RetargetImprovement),
	// sinon deux bâtiments équidistants se voleraient la créature à chaque tour.
	if (Target && RetargetInterval > 0.f && (Now - LastRetargetTime) >= RetargetInterval)
	{
		LastRetargetTime = Now;

		if (AActor* Candidate = FindNearestBuildingWithin(TargetSearchRadius))
		{
			if (Candidate != Target
				&& GetDistanceToTarget(Candidate, OwnerLoc) < GetDistanceToTarget(Target, OwnerLoc) * RetargetImprovement)
			{
				Target = nullptr;
				CurrentTarget = nullptr;
			}
		}
	}

	if (!Target)
	{
		Target = FindNearestBuildingWithin(TargetSearchRadius);
		CurrentTarget = Target;

		// La destination de marche suit la nouvelle cible : la marche de repli ne doit jamais
		// renvoyer vers un bâtiment déjà détruit.
		if (Target)
		{
			// Une cible atteignable : le siège se lève. Le joueur a ouvert un chemin, ou bâti
			// quelque chose à notre portée.
			bSiegeHolding = false;

			MarchTarget = Target->GetActorLocation();
			bHasMarchTarget = true;

			// Le chrono d'enlisement repart de zéro : il mesure « depuis quand je n'obtiens rien
			// sur CETTE cible », pas depuis quand la créature existe.
			TargetAcquiredTime = Now;
			LastHitOnTargetTime = Now;
			OnTargetChanged(Now);
		}
	}

	// --- On a une cible : coup au contact + chorégraphie de combat ---
	if (Target)
	{
		// Le coup porte dès qu'on est au contact, quelle que soit la phase (approche/cercle/charge) :
		// c'est l'impact de la charge comme le grignotage au corps à corps.
		if (GetDistanceToTarget(Target, OwnerLoc) <= AttackRange && Now - LastAttackTime >= AttackInterval)
		{
			LastAttackTime = Now;

			// Le coup a porté : la cible cède, on n'est pas enlisé.
			LastHitOnTargetTime = Now;

			UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::FindOrAdd(Target);
			const bool bBroke = (Health && Health->ApplyDamage(AttackDamage));

			// Le bilan de la vague (HUD) se tient ICI : nous seuls savons qu'un coup a porté. Le
			// director retrouve la vague par l'étiquette posée sur la créature ; hors assaut, la
			// clé ne désigne rien et l'appel ne fait rien.
			if (const UHP_MobComponent* Tag = GetOwner() ? GetOwner()->FindComponentByClass<UHP_MobComponent>() : nullptr)
			{
				if (AHP_FaunaDirector* Director = AHP_FaunaDirector::Get(this))
				{
					Director->NotifyAssaultBuildingHit(Tag->GroupKey, Target, bBroke);
				}
			}

			if (bBroke)
			{
				// HORS SERVICE, et non détruit (#41) : le bâtiment reste là. Il n'y a simplement
				// plus rien à lui casser, donc la créature passe au suivant — `IsValidTarget`
				// écarte déjà les bâtiments à 0 %, elle ne le reprendra pas au prochain tour.
				CurrentTarget = nullptr;
				OnTargetChanged(Now);
				return;
			}
		}

		// NB : pas de SetAggroForTarget/SetCurrentTarget ici. Testé : l'aggro sur un AFGBuildable
		// est remise à 0 par le controller (le filtre de perception ne retient que des cibles
		// "vivantes"), donc la charge native refuse de partir (CanPerformAction=0). En prime,
		// SetCurrentTarget fixe le FOCUS sur la cible -> la créature regarde le bâtiment en
		// permanence et se déplace en crabe. On garde donc notre pilotage.

		UpdateCombat(Creature, Controller, Target, OwnerLoc, Now);
		return;
	}

	// --- SIÈGE : il y avait une cible, elle est hors d'atteinte ---
	if (bSiegeHolding)
	{
		UpdateSiegeHold(Creature, Controller, OwnerLoc);
		return;
	}

	// --- Aucune construction en travers : on marche vers la destination ---
	ApplyMoveSpeed(Creature, EMoveSpeed::MS_Run);

	if (!bHasMarchTarget || FVector::Dist(OwnerLoc, MarchTarget) <= ReachedRadius)
	{
		Controller->StopMovement();

		// PLUS RIEN A CASSER, ET ON EST ARRIVE : la creature REND LA MAIN au jeu.
		//
		// Avant, elle restait plantee sur les ruines pour toujours : on avait coupe son Behavior
		// Tree pour l'empecher de re-cibler le joueur pendant l'assaut, et personne ne le
		// relancait. Une horde qui a tout detruit et qui ignore le joueur plante a cote d'elle
		// est le pire des deux mondes.
		//
		// La priorite « batiments d'abord, joueur ensuite » sort donc naturellement de la
		// sequence : notre logique tant qu'il reste une cible, l'IA vanilla apres — laquelle
		// sait deja chasser, errer et rentrer. On ne melange pas les deux controleurs en
		// permanence (ils se disputeraient le mouvement a chaque tick), on PASSE LE RELAIS.
		ReleaseToVanillaAI(Controller);
		return;
	}
	else
	{
		Controller->MoveToLocation(MarchTarget, AcceptanceRadius, /*bStopOnOverlap=*/true, /*bUsePathfinding=*/true, /*bProjectDestinationToNavigation=*/true);
	}
}

void UHP_BuildableAttackComponent::UpdateSiegeHold(AFGCreature* Creature, AFGCreatureController* Controller, const FVector& OwnerLoc)
{
	// LE JOUEUR REDESCEND : le siège a fini son office. On rend la main au jeu, qui sait chasser un
	// joueur infiniment mieux que notre pilotage — lequel ne sait taper que des bâtiments.
	if (FindReachablePlayerNearby())
	{
		ReleaseToVanillaAI(Controller);
		return;
	}

	// Sinon : rejoindre le pied de la base, et y rester. Au pas, pas en course — une horde qui
	// campe n'est pas une horde qui charge, et la différence se voit de la plateforme.
	const float DistToHold = FVector::Dist(OwnerLoc, SiegeHoldPoint);
	if (DistToHold > ReachedRadius)
	{
		ApplyMoveSpeed(Creature, EMoveSpeed::MS_Walk);
		Controller->MoveToLocation(SiegeHoldPoint, AcceptanceRadius, /*bStopOnOverlap=*/true,
			/*bUsePathfinding=*/true, /*bProjectDestinationToNavigation=*/true);
		return;
	}

	// Arrivée : on stoppe et on attend. On NE relâche PAS vers l'IA vanilla — elle ramènerait la
	// créature à son territoire, et le joueur perché verrait sa horde repartir toute seule.
	Controller->StopMovement();

	// Le siège se lève tout seul si le joueur ouvre un chemin (une rampe, un escalier) : le
	// cooldown d'injoignabilité expire, la cible redevient candidate, et `FindNearestBuildingWithin`
	// la reprendra au tour suivant. Rien à réinitialiser ici — d'où bSiegeHolding remis à false
	// dès qu'une cible est acquise.
}

AFGCharacterPlayer* UHP_BuildableAttackComponent::FindReachablePlayerNearby() const
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner || SiegePlayerTriggerRadius <= 0.f)
	{
		return nullptr;
	}

	const FVector Origin = Owner->GetActorLocation();
	const float TriggerSq = SiegePlayerTriggerRadius * SiegePlayerTriggerRadius;

	// Quelques joueurs au plus : un itérateur suffit, et il ne tourne que pendant un siège.
	for (TActorIterator<AFGCharacterPlayer> It(World); It; ++It)
	{
		AFGCharacterPlayer* Player = *It;
		if (!IsValid(Player) || FVector::DistSquared(Origin, Player->GetActorLocation()) > TriggerSq)
		{
			continue;
		}

		// PROCHE NE SUFFIT PAS : un joueur à dix mètres au-dessus de la tête est proche et
		// parfaitement hors d'atteinte. Sans ce test, la horde se disloquerait chaque fois qu'on
		// s'approche du bord de sa plateforme.
		if (IsReachable(Player))
		{
			return Player;
		}
	}
	return nullptr;
}

void UHP_BuildableAttackComponent::ReleaseToVanillaAI(AFGCreatureController* Controller)
{
	// Notre boucle s'arrete d'abord : sans ca elle reprendrait la main au tick suivant et on
	// alternerait entre les deux IA.
	StopAttackLoop();

	// RENDRE LA MAIN = RÉVEILLER, PAS REMPLACER. L'ancienne version détruisait ici le controller
	// (son brain avait été détruit à la prise en main) et en spawnait un neuf via WakeController.
	// Or `UFGAction::mController` est un TWeakObjectPtr posé UNE fois : `InitializeAction` refuse
	// toute réinitialisation (« Action already initialized ») sans jamais le retoucher. Le BT du
	// controller neuf exécutait donc des actions au controller null — crash AIModule du
	// 2026-08-09, sur les stingers d'abord : leur `BPCA_MoveToFlank` passe par la VM Blueprint,
	// qui ne tolère pas le null là où le kit 100 % natif des hogs s'en sortait.
	//
	// Le brain n'est désormais que STOPPÉ à la prise en main : réveiller = `RestartLogic` sur le
	// controller D'ORIGINE, et les actions lui appartiennent pour toujours.
	if (AFGCreature* Creature = Cast<AFGCreature>(GetOwner()))
	{
		// Une action encore en cours (la charge, pilotée à la main par le composant hog-like) ne
		// doit pas continuer sous une IA qui ignore l'avoir lancée.
		AHP_FaunaDirector::CancelAllActions(Creature);
		AHP_FaunaDirector::WakeController(Creature);
	}
	bBrainStopped = false;

	// Le composant a fini son travail : il se retire. La creature redevient une creature du jeu,
	// et plus rien de HostilePlanet ne tourne dessus.
	DestroyComponent();
}

int32 UHP_BuildableAttackComponent::GetTargetPriority(const AActor* Building)
{
	if (!IsValid(Building))
	{
		return -1;
	}

	// ⚠️ L'ORDRE DES TESTS EST LE CŒUR DE CETTE FONCTION. Dans la hierarchie du jeu,
	// AFGBuildableGenerator et AFGBuildableTradingPost heritent tous deux d'AFGBuildableFactory :
	// tester « est-ce une usine ? » en premier attraperait les generateurs ET le HUB, et toute la
	// priorite s'effondrerait sans qu'aucun test ne casse. Du plus specifique au plus general.

	// JAMAIS. Le HUB est le point de reprise du joueur.
	if (Building->IsA<AFGBuildableTradingPost>() || Building->IsA<AFGBuildableHubTerminal>())
	{
		return -1;
	}

	// JAMAIS. Convoyeurs, ascenseurs, tuyaux : payer un kit pour un bout de tapis transformerait
	// la reparation en taxe. Un raid doit couter une decision, pas une corvee de plomberie.
	if (Building->IsA<AFGBuildableConveyorBase>() || Building->IsA<AFGBuildablePipeBase>())
	{
		return -1;
	}

	// 1. LES GENERATEURS EN SECOND (priorite 1) — ils sont tres tentants et c'est justement le
	//    piege : une centrale coupee crée une boucle rétroactive penible a relancer.
	if (Building->IsA<AFGBuildableGenerator>())
	{
		return 1;
	}

	// 0. LA PRODUCTION D'ABORD. Constructeurs, assembleuses, raffineries, mineurs, pompes : leur
	//    perte se lit immediatement sur les compteurs et se repare sans rien redemarrer.
	if (Building->IsA<AFGBuildableFactory>())
	{
		return 0;
	}

	// 2. LE RESTE (fondations, murs, piliers) : cible de dernier recours, pour qu'une horde arrivee
	//    dans une base entierement faite de structures ait quand meme quelque chose a faire.
	return 2;
}

float UHP_BuildableAttackComponent::GetDistanceToTarget(const AActor* Target, const FVector& From)
{
	if (!IsValid(Target))
	{
		return TNumericLimits<float>::Max();
	}

	FVector Origin = FVector::ZeroVector;
	FVector Extent = FVector::ZeroVector;
	Target->GetActorBounds(/*bOnlyCollidingComponents=*/true, Origin, Extent);

	// Un batiment dont les meshes passent par un proxy instancie peut n'avoir aucun volume
	// mesurable ici. Dans ce cas on retombe sur le centre : c'est l'ancien comportement, donc au
	// pire on ne fait pas moins bien qu'avant.
	if (Extent.IsNearlyZero())
	{
		return FVector::Dist(From, Target->GetActorLocation());
	}

	const FBox Box(Origin - Extent, Origin + Extent);
	return FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(From));
}

bool UHP_BuildableAttackComponent::IsIgnored(const AActor* Building) const
{
	for (const FIgnoredTarget& Ignored : IgnoredTargets)
	{
		if (Ignored.Building.Get() == Building)
		{
			return true;
		}
	}
	return false;
}

void UHP_BuildableAttackComponent::GiveUpOnTarget(float Now)
{
	AActor* Target = CurrentTarget.Get();
	if (!Target)
	{
		return;
	}

	FIgnoredTarget Ignored;
	Ignored.Building = Target;
	Ignored.Until = Now + FMath::Max(GiveUpCooldown, 0.f);
	IgnoredTargets.Add(Ignored);

	CurrentTarget = nullptr;
	OnTargetChanged(Now);
}

AActor* UHP_BuildableAttackComponent::FindNearestBuildingWithin(float MaxRange) const
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return nullptr;
	}

	AFGBuildableSubsystem* BuildableSub = AFGBuildableSubsystem::Get(World);
	if (!BuildableSub)
	{
		return nullptr;
	}

	const FVector Origin = Owner->GetActorLocation();
	const float MaxRangeSq = (MaxRange > 0.f) ? (MaxRange * MaxRange) : TNumericLimits<float>::Max();

	// PRIORITE D'ABORD, DISTANCE ENSUITE (#47). Une horde qui prend « le plus proche » s'arrete au
	// premier bout de tapis rencontre ; elle doit traverser la base pour aller casser ce qui
	// compte. La distance ne departage donc que les cibles de MEME rang.
	AActor* Best = nullptr;
	int32 BestPriority = TNumericLimits<int32>::Max();
	float BestDistSq = TNumericLimits<float>::Max();

	for (AFGBuildable* Buildable : BuildableSub->GetAllBuildablesRef())
	{
		if (!IsValidTarget(Buildable) || IsIgnored(Buildable))
		{
			continue;
		}

		const int32 Priority = GetTargetPriority(Buildable);
		if (Priority < 0 || Priority > BestPriority)
		{
			continue; // jamais attaquable, ou moins interessant que ce qu'on tient deja
		}

		// Distance a la SURFACE, comme partout ailleurs : sinon la « plus proche » serait la plus
		// proche par son centre, ce qui designe une petite boite lointaine plutot que le mur de
		// l'usine contre lequel la creature est appuyee.
		const float Distance = GetDistanceToTarget(Buildable, Origin);
		const float DistSq = Distance * Distance;

		if (DistSq > MaxRangeSq)
		{
			continue;
		}

		if (Priority < BestPriority || DistSq < BestDistSq)
		{
			BestPriority = Priority;
			BestDistSq = DistSq;
			Best = Buildable;
		}
	}

	// ON NE S'ENGAGE PAS SUR CE QU'ON NE PEUT PAS ATTEINDRE (#79).
	//
	// Avant, l'inaccessibilite se DECOUVRAIT en echouant : la creature s'acharnait GiveUpTimeout
	// secondes, abandonnait, prenait la suivante, recommencait. Sur une base surelevee, un assaut
	// entier se consumait en tentatives vaines — sans rien casser, et sans que le joueur voie
	// autre chose que des betes qui tournent en rond.
	//
	// UNE SEULE requete de chemin, sur le vainqueur, et pas sur les 5 000 candidats : le tri par
	// priorite puis distance a deja fait le travail. Si le vainqueur est injoignable, on le met au
	// panier des ignores et on rend nullptr — le tour suivant designera le meilleur des restants.
	// La convergence coute quelques tours au lieu de quelques dizaines de secondes.
	if (Best && !IsReachable(Best))
	{
		UHP_BuildableAttackComponent* Mutable = const_cast<UHP_BuildableAttackComponent*>(this);

		FIgnoredTarget Unreachable;
		Unreachable.Building = Best;
		Unreachable.Until = World->GetTimeSeconds() + FMath::Max(UnreachableCooldown, 1.f);
		Mutable->IgnoredTargets.Add(Unreachable);

		// LE SIÈGE COMMENCE ICI, et c'est le seul endroit où l'on sait faire la différence : il y
		// avait bien quelque chose à casser, on n'a simplement pas pu y aller. Ailleurs, « aucune
		// cible » veut dire « tout est détruit », ce qui appelle le comportement inverse.
		FNavLocation Projected;
		UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
		if (NavSys && NavSys->ProjectPointToNavigation(
			Best->GetActorLocation(), Projected, FVector(2000.f, 2000.f, 5000.f)))
		{
			Mutable->SiegeHoldPoint = Projected.Location;
			Mutable->bSiegeHolding = true;
		}
		return nullptr;
	}

	return Best;
}

bool UHP_BuildableAttackComponent::IsReachable(const AActor* Building) const
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner || !Building)
	{
		return false;
	}

	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	if (!NavSys)
	{
		return true; // pas de navmesh : on ne bloque rien, l'ancien comportement reprend la main
	}

	// On vise la SURFACE du batiment, pas son centre : le centre d'une grande machine est dans la
	// geometrie, donc hors navmesh, et toute cible volumineuse passerait pour injoignable.
	const FVector Origin = Owner->GetActorLocation();
	FVector Closest = Building->GetActorLocation();
	if (const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Building->GetRootComponent()))
	{
		Root->GetClosestPointOnCollision(Origin, Closest);
	}

	const UNavigationPath* Path = NavSys->FindPathToLocationSynchronously(World, Origin, Closest, Owner);

	// PARTIEL = INJOIGNABLE. Un chemin partiel s'arrete au bord du navmesh, c'est-a-dire au pied
	// des pilotis : c'est exactement le cas qu'on veut ecarter, et il ne se distingue d'un vrai
	// chemin que par ce drapeau.
	return Path && Path->IsValid() && !Path->IsPartial();
}

bool UHP_BuildableAttackComponent::IsValidTarget(AActor* Building)
{
	// Le dismantle n'est pas instantané : un bâtiment mort peut encore figurer dans la liste du
	// FGBuildableSubsystem pendant un tick. Sans ce filtre, la créature s'acharne sur un cadavre.
	if (!IsValid(Building) || Building->IsActorBeingDestroyed())
	{
		return false;
	}

	// LES NIDS NE SONT PAS DES CIBLES. Un nid est un AFGBuildable comme un autre du point de vue
	// du jeu : les creatures qui viennent d'en sortir le trouvaient donc comme « batiment le plus
	// proche » — elles apparaissent dessus — et le demolissaient dans la foulee. Symptome vecu :
	// « les nids disparaissent quand ils font spawner des mobs ».
	//
	// Le filtre est ici, dans la validite de cible, et pas dans la recherche : c'est le seul
	// endroit par lequel passent TOUS les chemins (cible initiale, re-ciblage apres destruction,
	// batiment croise en route).
	if (Building->IsA<AHP_BuildableNest>())
	{
		return false;
	}

	// UN BATIMENT DEJA HORS SERVICE N'EST PLUS UNE CIBLE. Depuis #41 il ne disparait plus : sans ce
	// test, la horde s'acharnerait indefiniment sur une carcasse a 0 % pendant que le reste de
	// l'usine tourne. On lit sans creer — sonder l'integrite ne doit pas attacher un composant a
	// chacun des batiments croises.
	if (const UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Building))
	{
		if (Health->IsBroken())
		{
			return false;
		}
	}

	return true;
}

AFGCreatureController* UHP_BuildableAttackComponent::EnsureController()
{
	AFGCreature* Creature = Cast<AFGCreature>(GetOwner());
	if (!Creature || !Creature->IsAliveAndWell())
	{
		return nullptr; // jamais de (re)possession sur un cadavre
	}

	AFGCreatureController* Controller = Creature->GetCreatureController();
	if (!Controller)
	{
		// Possession pas encore faite (les acteurs spawnés au runtime ne sont pas toujours auto-possédés).
		Creature->SpawnDefaultController();
		Controller = Creature->GetCreatureController();
		if (!Controller)
		{
			Controller = Cast<AFGCreatureController>(Creature->GetController());
		}
	}

	// Les actions doivent suivre le controller COURANT — voir ReinitializeCreatureActions.
	if (Controller)
	{
		ReinitializeCreatureActions(Creature, Controller);
	}

	return Controller;
}

void UHP_BuildableAttackComponent::ReinitializeCreatureActions(AFGCreature* Creature, AController* Controller)
{
	if (!IsValid(Creature) || !IsValid(Controller))
	{
		return;
	}

	for (UFGAction* Action : Creature->GetAllCreatureActions())
	{
		if (!Action || Action->GetController() == Controller)
		{
			continue;
		}

		// ⚠️ UNE ACTION DEJA INITIALISEE NE SE REBRANCHE PAS. `HasBeenInitialized()` est vrai des
		// que l'etat a quitte EAS_Uninitialized, et `InitializeAction` refuse alors le travail
		// SANS toucher mController. La garde ci-dessus restait donc vraie pour toujours : on
		// rappelait la fonction a chaque tour, d'ou les ~1 600 avertissements « Action already
		// initialized » du 2026-08-08, tous sur deux instances.
		//
		// On n'insiste plus. La vraie reponse n'est pas de mieux reinitialiser mais de ne plus
		// changer de controller : c'est la regle posee dans AHP_FaunaDirector, ou le controller
		// vit desormais aussi longtemps que sa creature. Cette fonction ne sert plus qu'a la
		// PREMIERE possession, ou les actions sont encore vierges.
		if (Action->HasBeenInitialized())
		{
			// Annuler, au moins, pour qu'une action en cours ne s'execute pas sur un controller
			// qui n'est plus le sien.
			if (Action->IsActionExecuting())
			{
				Action->CancelAction();
			}
			continue;
		}

		Action->InitializeAction(Controller, Creature);
	}
}

void UHP_BuildableAttackComponent::ApplyMoveSpeed(AFGCreature* Creature, EMoveSpeed DesiredSpeed)
{
	if (!Creature || CurrentMoveSpeed == DesiredSpeed)
	{
		return; // déjà à cette allure : SetMoveSpeed est une notif serveur, on ne la spamme pas
	}

	CurrentMoveSpeed = DesiredSpeed;

	// API du jeu : applique la vitesse configurée sur CETTE créature (mMoveSpeedData).
	Creature->SetMoveSpeed(DesiredSpeed);
}
