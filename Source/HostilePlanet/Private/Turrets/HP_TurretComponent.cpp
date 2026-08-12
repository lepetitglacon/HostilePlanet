#include "Turrets/HP_TurretComponent.h"

#include "Core/HP_ModConfiguration.h"
#include "Turrets/HP_TargetingSubsystem.h"

#include "Creature/FGCreature.h"
#include "FGHealthComponent.h"
#include "FGProjectile.h"
#include "UObject/ConstructorHelpers.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildableFactory.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "Engine/EngineTypes.h" // SDPG_World
#include "EngineUtils.h" // TActorIterator
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "TimerManager.h"

TArray<TWeakObjectPtr<UHP_TurretComponent>> UHP_TurretComponent::ActiveTurrets;

UHP_TurretComponent::FBenchCounters UHP_TurretComponent::BenchCounters;

namespace
{
	/**
	 * Chronomètre à portée pour les compteurs de banc (#81) : cumule dans `Sink` à la sortie de la
	 * fonction, quel que soit le chemin de retour. RAII plutôt qu'un start/stop posé à la main —
	 * AcquireTarget a plusieurs sorties, et un chemin oublié fausserait la mesure en silence.
	 */
	struct FHP_ScopedBenchTimer
	{
		double& Sink;
		uint64& Calls;
		const double Start;

		FHP_ScopedBenchTimer(double& InSink, uint64& InCalls)
			: Sink(InSink), Calls(InCalls), Start(FPlatformTime::Seconds()) {}

		~FHP_ScopedBenchTimer()
		{
			Sink += FPlatformTime::Seconds() - Start;
			++Calls;
		}
	};
}

UHP_TurretComponent::UHP_TurretComponent()
{
	// Projectile réutilisé du jeu : la cartouche INTELLIGENTE du fusil, à tête chercheuse. C'est elle
	// qui rend l'alignement inutile — la balle se guide vers la cible même si le canon pivote encore.
	// ⚠️ ConstructorHelpers interdit hors constructeur (crash fatal).
	static ConstructorHelpers::FClassFinder<AFGProjectile> SmartProjectile(
		TEXT("/Game/FactoryGame/Equipment/Rifle/Ammo/BP_CartridgeSmartProjectile.BP_CartridgeSmartProjectile_C"));
	if (SmartProjectile.Succeeded())
	{
		ProjectileClass = SmartProjectile.Class;
	}

	// Le TIR est piloté par timer (comme le siège) : la cadence est le rythme naturel de la décision,
	// inutile de réévaluer 60 fois par seconde. Le tick, lui, ne sert QU'À la visée (orienter la tête
	// et le canon en douceur) : on le laisse possible mais éteint par défaut. Seules les tourelles à
	// pièces mobiles l'allument (SetAimingParts) ; un /turret sur un bâtiment quelconque ne tick jamais.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UHP_TurretComponent::SetAimingParts(USceneComponent* Yaw, USceneComponent* Pitch)
{
	YawComponent = Yaw;
	PitchComponent = Pitch;
	// Le tick sert la visée ET l'acquisition de cible. On l'allume s'il y a des pièces à orienter, ou
	// en pilotage externe (la machine a besoin d'une cible fraîche pour sa gate, même sans mesh mobile).
	SetComponentTickEnabled(HasMovingParts() || bExternalFireControl || FeedComponent != nullptr);
}

void UHP_TurretComponent::SetFeedPart(USceneComponent* Feed)
{
	FeedComponent = Feed;
	// Position modélisée dans Blender = le repos (progression 0). On translate depuis là au tick.
	FeedRestLocation = Feed ? Feed->GetRelativeLocation() : FVector::ZeroVector;
	SetComponentTickEnabled(HasMovingParts() || bExternalFireControl || FeedComponent != nullptr);
}

UHP_TurretComponent* UHP_TurretComponent::FindOrAdd(AActor* Building)
{
	if (!Building)
	{
		return nullptr;
	}

	if (UHP_TurretComponent* Existing = Building->FindComponentByClass<UHP_TurretComponent>())
	{
		return Existing;
	}

	UHP_TurretComponent* Comp = NewObject<UHP_TurretComponent>(Building);
	Comp->RegisterComponent();
	// RegisterComponent déclenche BeginPlay si le propriétaire a déjà commencé le sien ; sinon
	// BeginPlay viendra plus tard. StartFiring est idempotent, on couvre les deux cas.
	Comp->StartFiring();
	return Comp;
}

bool UHP_TurretComponent::RemoveFrom(AActor* Building)
{
	if (!Building)
	{
		return false;
	}

	UHP_TurretComponent* Existing = Building->FindComponentByClass<UHP_TurretComponent>();
	if (!Existing)
	{
		return false;
	}

	Existing->DestroyComponent();
	return true;
}

TArray<UHP_TurretComponent*> UHP_TurretComponent::GetAllTurrets()
{
	TArray<UHP_TurretComponent*> Out;

	// On purge les entrées mortes au passage (bâtiment détruit / démonté).
	for (int32 i = ActiveTurrets.Num() - 1; i >= 0; --i)
	{
		if (UHP_TurretComponent* Turret = ActiveTurrets[i].Get())
		{
			Out.Add(Turret);
		}
		else
		{
			ActiveTurrets.RemoveAt(i);
		}
	}

	return Out;
}

void UHP_TurretComponent::ApplyConfig()
{
	FHP_Config Config;
	if (!UHP_ModConfiguration::Read(this, Config))
	{
		// Read() a deja logue la raison. On garde les valeurs par defaut du C++.
		return;
	}

	Damage = Config.Turrets.Damage;
	Range = Config.Turrets.Range;

	// Affectation directe et non SetFireInterval() : on est avant StartFiring(), il n'y a pas
	// encore de timer à réarmer.
	FireInterval = Config.Turrets.FireInterval;
}

void UHP_TurretComponent::BeginPlay()
{
	Super::BeginPlay();

	// AVANT StartFiring() : la cadence de tir est lue au moment d'armer le timer.
	ApplyConfig();

	// Inscription au ciblage partagé (#54, lot 1) ICI et pas dans StartFiring() : celui-ci sort
	// avant en pilotage externe, et c'est ce détour qui laissait les vraies tourelles-machines hors
	// du registre historique `ActiveTurrets`.
	if (AHP_TargetingSubsystem* Targeting = AHP_TargetingSubsystem::Get(this))
	{
		Targeting->RegisterTurret(this);
	}

	StartFiring();
}

void UHP_TurretComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FireTimerHandle);
	}

	ReleaseCurrentTarget(); // sans quoi la réservation survivrait à la tourelle jusqu'au balayage.

	if (AHP_TargetingSubsystem* Targeting = AHP_TargetingSubsystem::Get(this))
	{
		Targeting->UnregisterTurret(this);
	}

	ActiveTurrets.Remove(TWeakObjectPtr<UHP_TurretComponent>(this));
	Super::EndPlay(EndPlayReason);
}

void UHP_TurretComponent::StartFiring()
{
	// En pilotage externe (tourelle-machine), le tir n'est PAS timer-based : c'est le cycle de
	// production qui le déclenche. On ne lance donc jamais le timer.
	if (bExternalFireControl)
	{
		return;
	}

	const AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}

	// Spawn et dégâts ne tournent que côté serveur/solo, comme la boucle de siège.
	if (!Owner->HasAuthority())
	{
		return;
	}

	if (World->GetTimerManager().IsTimerActive(FireTimerHandle))
	{
		return;
	}

	ActiveTurrets.AddUnique(this);
	World->GetTimerManager().SetTimer(
		FireTimerHandle, this, &UHP_TurretComponent::FireTick, FMath::Max(FireInterval, 0.05f), true);
}

void UHP_TurretComponent::SetFireInterval(float NewInterval)
{
	FireInterval = FMath::Max(NewInterval, 0.05f);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FireTimerHandle);
		World->GetTimerManager().SetTimer(
			FireTimerHandle, this, &UHP_TurretComponent::FireTick, FireInterval, true);
	}
}

float UHP_TurretComponent::GetReloadFraction() const
{
	// 0 = vient de tirer, 1 = prêt (ou aucune cadence). Sert la barre de recharge du widget.
	const UWorld* World = GetWorld();
	if (!World || FireInterval <= 0.f)
	{
		return 1.f;
	}
	const float Since = World->GetTimeSeconds() - LastFireTime;
	return FMath::Clamp(Since / FireInterval, 0.f, 1.f);
}

FVector UHP_TurretComponent::GetMuzzleLocation() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FVector::ZeroVector;
	}

	// Tourelle à canon : on tire depuis le BOUT du canon, qui suit la visée.
	if (const USceneComponent* Barrel = PitchComponent)
	{
		// Socket "Muzzle" (créé à l'import FBX depuis l'empty SOCKET_Muzzle) si présent : point exact.
		if (const UStaticMeshComponent* BarrelMesh = Cast<UStaticMeshComponent>(Barrel))
		{
			if (BarrelMesh->DoesSocketExist(TEXT("Muzzle")))
			{
				return BarrelMesh->GetSocketLocation(TEXT("Muzzle"));
			}
		}
		// Sinon : extrémité estimée depuis la longueur du canon (bounds locales projetées vers l'avant).
		const float BarrelLength = Barrel->Bounds.BoxExtent.X * 2.f;
		return Barrel->GetComponentLocation() + Barrel->GetForwardVector() * BarrelLength;
	}

	// Bâtiment quelconque (cheat) : haut des bounds. Marche sans mesh ni socket à nous.
	// bOnlyCollidingComponents=false pour inclure les meshes non collidants.
	FVector Origin;
	FVector BoxExtent;
	Owner->GetActorBounds(false, Origin, BoxExtent);

	return Origin + FVector(0.f, 0.f, BoxExtent.Z);
}

void UHP_TurretComponent::ComputeAimAngles(const FVector& WorldTarget, float& OutYaw, float& OutPitch) const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		OutYaw = 0.f;
		OutPitch = 0.f;
		return;
	}

	// Cible ramenée dans le repère de la BASE (l'acteur) : le yaw devient un simple atan2 horizontal,
	// le pitch l'élévation. Le canon est modélisé pointant +X, la tête tourne autour de Z.
	const FVector Local = Owner->GetActorTransform().InverseTransformPosition(WorldTarget);
	OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));

	const float HorizDist = FMath::Sqrt(Local.X * Local.X + Local.Y * Local.Y);
	OutPitch = FMath::RadiansToDegrees(FMath::Atan2(Local.Z, HorizDist));
	OutPitch = FMath::Clamp(OutPitch, MinPitch, MaxPitch);
}

void UHP_TurretComponent::SlewTowards(const FVector& WorldTarget, float DeltaTime)
{
	if (!HasMovingParts())
	{
		return;
	}

	float DesiredYaw, DesiredPitch;
	ComputeAimAngles(WorldTarget, DesiredYaw, DesiredPitch);

	const float Step = TraverseSpeed * DeltaTime;

	// FixedTurn gère le plus court chemin et le passage par ±180°.
	FRotator YawRot = YawComponent->GetRelativeRotation();
	YawRot.Yaw = FMath::FixedTurn(YawRot.Yaw, DesiredYaw, Step);
	YawComponent->SetRelativeRotation(FRotator(0.f, YawRot.Yaw, 0.f));

	FRotator PitchRot = PitchComponent->GetRelativeRotation();
	PitchRot.Pitch = FMath::FixedTurn(PitchRot.Pitch, DesiredPitch, Step);
	PitchComponent->SetRelativeRotation(FRotator(PitchRot.Pitch, 0.f, 0.f));
}

float UHP_TurretComponent::GetOwnerProductionProgress() const
{
	// AFGBuildableFactory::GetProductionProgress() est déjà répliquée aux clients (elle alimente la
	// barre de rechargement du widget natif) : dispo serveur ET clients, aucun champ réseau à nous.
	const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(GetOwner());
	return Factory ? Factory->GetProductionProgress() : 0.f;
}

bool UHP_TurretComponent::IsAimedAt(const FVector& WorldTarget) const
{
	// Sans pièces mobiles (cheat), la tourelle « vise » toujours : tir immédiat, comportement d'origine.
	if (!HasMovingParts())
	{
		return true;
	}

	float DesiredYaw, DesiredPitch;
	ComputeAimAngles(WorldTarget, DesiredYaw, DesiredPitch);

	const float YawErr = FMath::Abs(FMath::FindDeltaAngleDegrees(YawComponent->GetRelativeRotation().Yaw, DesiredYaw));
	const float PitchErr = FMath::Abs(FMath::FindDeltaAngleDegrees(PitchComponent->GetRelativeRotation().Pitch, DesiredPitch));
	return YawErr <= AimTolerance && PitchErr <= AimTolerance;
}

void UHP_TurretComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Chargeur : suit la progression de fabrication, indépendamment de la cible/visée (il continue de
	// bouger tant qu'un cycle est en cours, même le temps qu'une nouvelle cible soit acquise).
	if (FeedComponent)
	{
		const float Progress = GetOwnerProductionProgress();
		FeedComponent->SetRelativeLocation(FeedRestLocation + FeedLocalAxis.GetSafeNormal() * FeedTravel * Progress);
	}

	// Tick = acquisition de cible (+ visée si pièces mobiles). Allumé sur les tourelles à pièces
	// mobiles OU en pilotage externe (la machine a besoin d'AimTarget frais pour sa gate).
	if (!HasMovingParts() && !bExternalFireControl)
	{
		return;
	}

	// Ré-acquisition throttlée (l'itération sur les créatures + line trace est chère). Entre deux,
	// on continue de suivre la dernière cible tant qu'elle est vivante.
	// Le gardien (#111) : valide la poursuite en cours, ne rescore qu'à la perte. Toujours à
	// cadence throttlée — la validation coûte au plus une trace de vue.
	ReacquireCooldown -= DeltaTime;
	if (ReacquireCooldown <= 0.f || !AimHandle.IsValidTarget())
	{
		RefreshAimTarget();
		ReacquireCooldown = 0.15f;
	}

	if (!AimHandle.IsValidTarget())
	{
		return; // rien en vue : la tourelle garde sa dernière orientation.
	}

	// Un acteur bouge entre deux acquisitions : on le suit à sa position RÉELLE. Une cible numérique
	// n'a que la position de l'index, vieille d'un tick de ciblage au plus.
	const AFGCreature* Target = AimHandle.Actor.Get();
	const FVector AimAt = Target ? Target->GetActorLocation() : AimHandle.Location;

	// La visée physique n'a lieu que s'il y a une tête + un canon à bouger.
	if (HasMovingParts())
	{
		SlewTowards(AimAt, DeltaTime);
	}
}

bool UHP_TurretComponent::HasLineOfSight(const FVector& From, const AFGCreature* Target) const
{
	// Compteur de banc (#81) : les traces seules. C'est le poste suspecté de dominer le scan.
	FHP_ScopedBenchTimer BenchTimer(BenchCounters.LosSec, BenchCounters.LosCalls);

	const UWorld* World = GetWorld();
	if (!World || !Target)
	{
		return false;
	}

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(GetOwner());

	FHitResult Hit;
	const bool bBlocked = World->LineTraceSingleByChannel(
		Hit, From, Target->GetActorLocation(), ECC_Visibility, QueryParams);

	// Rien touché = vue dégagée ; sinon il faut que le premier bloqueur soit la créature elle-même.
	return !bBlocked || Hit.GetActor() == Target;
}

bool UHP_TurretComponent::AcquireTargetHandle(FHP_TargetHandle& OutTarget) const
{
	// Compteur de banc (#81) : le scan entier, traces de LOS incluses. `Scan - Los` = itération pure.
	FHP_ScopedBenchTimer BenchTimer(BenchCounters.ScanSec, BenchCounters.ScanCalls);

	OutTarget = FHP_TargetHandle();

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FVector Muzzle = GetMuzzleLocation();

	AHP_TargetingSubsystem* Targeting = AHP_TargetingSubsystem::Get(this);
	if (!Targeting)
	{
		// Le ciblage partagé est censé exister dans toute partie (enregistré par le GameWorldModule).
		// S'il manque, on retombe sur l'ancien parcours du monde plutôt que de laisser les tourelles
		// muettes — mais on le DIT, une fois : ce chemin ramène le coût que #54 vient de supprimer.
		static bool bWarned = false;
		if (!bWarned)
		{
			bWarned = true;
			UE_LOG(LogTemp, Warning,
				TEXT("[HP][turret] Ciblage partage introuvable : retour au parcours du monde par tourelle (#54)."));
		}
		if (AFGCreature* Fallback = AcquireTargetByWorldScan())
		{
			OutTarget.Actor = Fallback;
			OutTarget.Location = Fallback->GetActorLocation();
			return true;
		}
		return false;
	}

	// Tampons statiques réutilisés d'un scan à l'autre : la mémoire est allouée une fois pour toutes
	// au lieu de l'être 25 fois par tick. Sans danger — l'acquisition ne tourne que sur le game
	// thread et les tableaux sont consommés avant de sortir de la fonction.
	static TArray<FHP_TargetHandle> Targets;
	Targeting->QueryTargets(Muzzle, Range, Targets);

	// SCORE au lieu de « premier de la liste » (#111) : chaque candidat vaut
	// (proximité × poids + PV manquants × poids) × multiplicateur d'espèce. Les espèces ignorées
	// sortent tout de suite ; les PV ne sont lus que sur les acteurs (une poignée, à portée).
	struct FScoredTarget
	{
		const FHP_TargetHandle* Handle;
		float Score;
		bool bSaturated; // déjà MaxTurretsPerTarget tourelles dessus
	};
	static TArray<FScoredTarget> Scored;
	Scored.Reset();

	const int32 MaxPerTarget = Targeting->GetSettings().MaxTurretsPerTarget;
	const float RangeSafe = FMath::Max(Range, 1.f);

	for (const FHP_TargetHandle& Target : Targets)
	{
		if (TargetingPolicy.SpeciesIgnored.Contains(Target.SpeciesIndex))
		{
			continue; // ce modèle de tourelle ne vise pas cette espèce, même seul face à elle.
		}

		const float Proximity = 1.f - FMath::Clamp(
			FVector::Dist(Muzzle, Target.Location) / RangeSafe, 0.f, 1.f);

		float MissingHealth = 0.f;
		if (TargetingPolicy.WeightLowHealth > 0.f)
		{
			if (const AFGCreature* Creature = Target.Actor.Get())
			{
				if (const UFGHealthComponent* Health = Creature->GetHealthComponent())
				{
					const float Max = FMath::Max(Health->GetMaxHealth(), 1.f);
					MissingHealth = 1.f - FMath::Clamp(Health->GetCurrentHealth() / Max, 0.f, 1.f);
				}
			}
			// Un record numérique garde 0 : lire ses PV serait une recherche dans son groupe à
			// chaque scan, pour départager des cibles interchangeables que personne ne regarde.
		}

		const float* PriorityPtr = TargetingPolicy.SpeciesPriority.Find(Target.SpeciesIndex);
		const float Priority = PriorityPtr ? *PriorityPtr : 1.f; // PAS FindRef : absent doit valoir 1, pas 0.

		FScoredTarget& Entry = Scored.AddDefaulted_GetRef();
		Entry.Handle = &Target;
		Entry.Score = (TargetingPolicy.WeightProximity * Proximity
			+ TargetingPolicy.WeightLowHealth * MissingHealth) * Priority;
		Entry.bSaturated = Targeting->GetClaimCount(Target) >= MaxPerTarget;
	}

	Scored.Sort([](const FScoredTarget& A, const FScoredTarget& B) { return A.Score > B.Score; });

	// Deux passes : d'abord les cibles LIBRES (l'anti-doublon), et si tout est saturé, la meilleure
	// quand même — mieux vaut deux tourelles sur le dernier mob que zéro tir. La ligne de vue reste
	// le dernier filtre, et seulement pour les acteurs : une cible sans corps n'a rien à tracer,
	// le rayon taperait le décor et les ferait toutes échouer.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const bool bAllowSaturated = (Pass == 1);
		for (const FScoredTarget& Entry : Scored)
		{
			if (Entry.bSaturated != bAllowSaturated)
			{
				continue;
			}

			if (const AFGCreature* Creature = Entry.Handle->Actor.Get())
			{
				if (!HasLineOfSight(Muzzle, Creature))
				{
					continue;
				}
			}
			else if (Entry.Handle->MobId == 0)
			{
				continue; // acteur mort depuis l'indexation, et pas de record : plus rien à viser.
			}

			OutTarget = *Entry.Handle;
			return true;
		}
	}

	OutTarget = FHP_TargetHandle();
	return false;
}

AFGCreature* UHP_TurretComponent::AcquireTarget() const
{
	// Le chemin « acteur seulement », pour les appelants qui exigent une créature du monde.
	FHP_TargetHandle Handle;
	if (!AcquireTargetHandle(Handle))
	{
		return nullptr;
	}

	return Handle.Actor.Get();
}

void UHP_TurretComponent::ReleaseCurrentTarget()
{
	// On libère même une poignée dont l'acteur vient de mourir : la clé de réservation est le weak
	// lui-même, qui reste comparable après la mort. Attendre le balayage laisserait la cible
	// « prise » pour des tourelles qui pourraient la remplacer tout de suite.
	if (AimHandle.MobId != 0 || !AimHandle.Actor.IsExplicitlyNull())
	{
		if (AHP_TargetingSubsystem* Targeting = AHP_TargetingSubsystem::Get(this))
		{
			Targeting->ReleaseTarget(AimHandle, this);
		}
	}

	AimHandle = FHP_TargetHandle();
	AimTarget = nullptr;
	LosLostSince = -1.f;
}

void UHP_TurretComponent::RefreshAimTarget()
{
	AHP_TargetingSubsystem* Targeting = AHP_TargetingSubsystem::Get(this);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 1. La cible courante tient-elle ? Target until death (#111) : on ne rescore pas une poursuite
	//    en cours, on la termine — ou on constate qu'elle est finie.
	if (AimHandle.IsValidTarget())
	{
		const FVector Muzzle = GetMuzzleLocation();
		bool bKeep = false;

		if (AFGCreature* Creature = AimHandle.Actor.Get())
		{
			const UFGHealthComponent* Health = Creature->GetHealthComponent();
			const bool bAlive = Health && !Health->IsDead();

			if (bAlive && FVector::DistSquared(Muzzle, Creature->GetActorLocation()) <= Range * Range)
			{
				if (HasLineOfSight(Muzzle, Creature))
				{
					LosLostSince = -1.f;
					bKeep = true;
				}
				else
				{
					// Le délai de grâce : un mob qui passe derrière un poteau ne vaut pas un
					// changement de cible. On garde la poursuite, la gate de tir (qui reteste la
					// vue) empêche de tirer à travers le mur pendant ce temps.
					const float Now = World->GetTimeSeconds();
					if (LosLostSince < 0.f)
					{
						LosLostSince = Now;
					}
					const float Grace = Targeting ? Targeting->GetSettings().LosLostGraceS : 1.f;
					bKeep = (Now - LosLostSince) <= Grace;
				}
			}
		}
		else if (AimHandle.MobId != 0 && Targeting)
		{
			// Cible numérique : le groupe voyage, la position doit être recalée sur l'index. Le
			// recalage échoue si le mob n'y est plus (tué par une voisine, promu, dissous) — c'est
			// LE signal de fin de poursuite, sans quoi la tourelle viserait un fantôme figé.
			bKeep = Targeting->RefreshHandleLocation(AimHandle)
				&& FVector::DistSquared(Muzzle, AimHandle.Location) <= Range * Range;
		}

		if (bKeep)
		{
			return;
		}

		ReleaseCurrentTarget();
	}

	// 2. Nouvelle poursuite : choix scoré (respecte les réservations), puis claim.
	if (AcquireTargetHandle(AimHandle))
	{
		if (Targeting)
		{
			Targeting->ClaimTarget(AimHandle, this);
		}
	}

	AimTarget = AimHandle.Actor;
	LosLostSince = -1.f;
}

AFGCreature* UHP_TurretComponent::AcquireTargetByWorldScan() const
{
	// L'ANCIEN CHEMIN, gardé comme filet de sécurité (voir AcquireTarget) : un parcours complet des
	// acteurs créature, par tourelle et par scan. C'est exactement ce que #54 supprime — 21,6 ms/s
	// mesurées au banc à 25 tourelles × 500 mobs.
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FVector Muzzle = GetMuzzleLocation();
	const float RangeSq = Range * Range;

	AFGCreature* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();

	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature))
		{
			continue;
		}

		// Les cadavres restent des acteurs un moment : sans ce filtre la tourelle tire sur les morts.
		const UFGHealthComponent* Health = Creature->GetHealthComponent();
		if (!Health || Health->IsDead())
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Muzzle, Creature->GetActorLocation());
		if (DistSq > RangeSq || DistSq >= BestDistSq)
		{
			continue;
		}

		// Ligne de vue testée en dernier : c'est le filtre le plus cher.
		if (!HasLineOfSight(Muzzle, Creature))
		{
			continue;
		}

		Best = Creature;
		BestDistSq = DistSq;
	}

	return Best;
}

void UHP_TurretComponent::FireTick()
{
	// Mode INTERNE uniquement (cheat /turret). Munitions infinies : pas d'inventaire à vérifier.
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// Pas de courant / production en pause, pas de tir. Ne concerne que les bâtiments-factory.
	if (const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Owner))
	{
		if (Factory->RunsOnPower() && !Factory->HasPower())
		{
			return;
		}
		if (Factory->IsProductionPaused())
		{
			return;
		}
	}

	// Les tourelles sans tick (pas de pièces mobiles, mode interne) n'ont que ce timer pour
	// entretenir leur poursuite : le gardien tourne donc ici aussi. Pour celles qui tickent, il ne
	// fait que revalider — au plus une trace.
	RefreshAimTarget();

	// La gate reteste la vue : pendant le délai de grâce la cible est GARDÉE mais on ne tire pas
	// à travers le mur.
	if (!HasTargetInRange())
	{
		return;
	}

	// Pas d'attente d'alignement (même règle que le mode machine) : le projectile est à tête chercheuse,
	// il rejoint la cible pendant que le canon pivote. IsAimedAt reste dispo si on veut un jour un mode
	// « tir précis » qui exige d'être en joue.
	if (AFGCreature* Creature = AimHandle.Actor.Get())
	{
		DoFireAt(Creature);
	}
	else if (AimHandle.MobId != 0)
	{
		DoFireAtNumeric(AimHandle); // cible sans corps (#110) : dégâts au record, pas de projectile.
	}
}

bool UHP_TurretComponent::HasTargetInRange() const
{
	// La cible suivie par le tick (fraîche à ~0.15s près) est-elle vivante, à portée, avec ligne de vue ?
	// PAS d'exigence d'alignement : la gate reste stable pendant que la tourelle pivote, donc un cycle
	// de production démarré va au bout (sinon la cartouche serait consommée sans jamais rendre de douille).
	AFGCreature* Target = AimTarget.Get();
	if (!Target)
	{
		// CIBLE SANS CORPS (#110) : ni PV à lire dans le monde, ni ligne de vue à tester. La portée
		// est le seul critère, sur la position de l'index (vieille d'un tick de ciblage au plus).
		//
		// On ne demande PAS au director si le record existe encore : ce serait une recherche
		// linéaire dans le groupe à chaque cycle de chaque tourelle. Si le mob est mort entre-temps,
		// `DamageMobRecord` rend false et le cycle part dans le vide — un tir gaspillé au pire, pas
		// une incohérence.
		if (AimHandle.MobId != 0)
		{
			return FVector::DistSquared(GetMuzzleLocation(), AimHandle.Location) <= Range * Range;
		}
		return false;
	}

	const UFGHealthComponent* Health = Target->GetHealthComponent();
	if (!Health || Health->IsDead())
	{
		return false;
	}

	const FVector Muzzle = GetMuzzleLocation();
	if (FVector::DistSquared(Muzzle, Target->GetActorLocation()) > Range * Range)
	{
		return false;
	}

	return HasLineOfSight(Muzzle, Target);
}

void UHP_TurretComponent::FireAtCurrentTarget()
{
	// Appelé par la machine à chaque cycle produit. On revalide (la cible a pu bouger/mourir entre la
	// gate et la fin du cycle) puis on tire. PAS d'exigence d'alignement : le projectile est à tête
	// chercheuse, il rattrape la cible pendant que le canon finit de pivoter.
	if (!HasTargetInRange())
	{
		return;
	}

	if (AFGCreature* Target = AimTarget.Get())
	{
		DoFireAt(Target);
	}
	else if (AimHandle.MobId != 0)
	{
		DoFireAtNumeric(AimHandle); // la machine a produit sa munition : elle part hors champ (#110).
	}
}

void UHP_TurretComponent::DoFireAtNumeric(FHP_TargetHandle Target)
{
	// LE TIR SUR UNE CIBLE SANS CORPS (#110). Même compteur de banc que le tir normal : c'est le
	// même acte, seule la nature de la cible change.
	FHP_ScopedBenchTimer BenchTimer(BenchCounters.FireSec, BenchCounters.Shots);

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || Target.MobId == 0)
	{
		return;
	}

	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		return;
	}

	// PAS de projectile : il n'y a rien à atteindre, et la cible est par construction hors de vue du
	// joueur. Faire voler une balle vers un point vide coûterait un acteur par tir pour un spectacle
	// que personne ne regarde.
	const AHP_FaunaDirector::ERecordDamage Result =
		Fauna->DamageMobRecord(Target.GroupKey, Target.MobId, Damage);

	LastFireTime = World->GetTimeSeconds();

	// OnTurretFired n'est PAS diffusé : sa signature promet un AFGCreature*, et mentir à ses
	// abonnés (VFX, sons, UI) avec un null est pire que de se taire. À revoir si un abonné a un
	// jour besoin des tirs hors champ.

	if (bDrawDebug)
	{
		DrawTracer(GetMuzzleLocation(), Target.Location,
			Result == AHP_FaunaDirector::ERecordDamage::Killed ? FLinearColor::Red : FLinearColor::Gray);
	}

	// Fin de poursuite (#111) : mort — ou cible fantôme (tuée par une voisine, promue en acteur).
	// Sans le cas `Gone`, la tourelle viderait ses chargeurs dans un record qui n'existe plus.
	if (Result == AHP_FaunaDirector::ERecordDamage::Killed)
	{
		++Kills;
	}
	if (Result != AHP_FaunaDirector::ERecordDamage::Damaged && AimHandle.MobId == Target.MobId)
	{
		ReleaseCurrentTarget();
	}
}

void UHP_TurretComponent::DoFireAt(AFGCreature* Target)
{
	// Compteur de banc (#81) : le tir — dégâts + spawn du projectile.
	FHP_ScopedBenchTimer BenchTimer(BenchCounters.FireSec, BenchCounters.Shots);

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || !Target)
	{
		return;
	}

	UFGHealthComponent* Health = Target->GetHealthComponent();
	if (!Health)
	{
		return;
	}

	const FVector Muzzle = GetMuzzleLocation();

	// Le projectile est le RENDU du tir (balle visible qui vole, réutilisée du jeu). Les DÉGÂTS, eux,
	// restent appliqués ici : ça garde le tuning (/turret set dmg) et le comptage des kills, et évite
	// un double dégât (on ne configure donc PAS de damage types sur le projectile).
	SpawnProjectileAt(Muzzle, Target);

	// TakeDamage directement sur le composant du jeu : même point d'entrée que le jeu (modificateurs,
	// réplication et mort inclus), sans dépendre du branchement d'OnTakeAnyDamage.
	Health->TakeDamage(Target, Damage, GetDefault<UDamageType>(), nullptr, Owner);

	// Instant du tir : base de GetReloadFraction (mode interne).
	LastFireTime = World->GetTimeSeconds();

	const bool bKilled = Health->IsDead();
	if (bKilled)
	{
		++Kills;

		// Fin de poursuite (#111) : libérer TOUT DE SUITE, pas au prochain tick de validation —
		// une cible morte encore réservée bloquerait le choix des tourelles voisines.
		if (AimHandle.Actor.Get() == Target)
		{
			ReleaseCurrentTarget();
		}
	}

	OnTurretFired.Broadcast(Owner, Target);

	if (bDrawDebug)
	{
		DrawTracer(Muzzle, Target->GetActorLocation(),
			bKilled ? FLinearColor::Red : FLinearColor::Yellow);
	}
}

void UHP_TurretComponent::SpawnProjectileAt(const FVector& From, AFGCreature* Target)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner || !Target || !ProjectileClass)
	{
		return;
	}

	// Direction : vers la cible (pas l'axe du canon). Le canon peut être en retard, la balle part juste.
	const FVector ToTarget = Target->GetActorLocation() - From;
	if (ToTarget.IsNearlyZero())
	{
		return;
	}
	const FVector Dir = ToTarget.GetSafeNormal();

	FActorSpawnParameters Params;
	Params.Owner = Owner;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AFGProjectile* Projectile = World->SpawnActor<AFGProjectile>(
		ProjectileClass, From, Dir.Rotation(), Params);
	if (!Projectile)
	{
		return;
	}

	// Vitesse initiale (répliquée aux clients par le projectile lui-même), puis tête chercheuse sur la
	// créature : la balle corrige sa trajectoire, donc tirer sans être aligné reste efficace.
	Projectile->SetInitialVelocity(Dir * ProjectileSpeed);
	Projectile->SetTargetActor(Target);
	Projectile->SetTargetLocation(Target->GetActorLocation());
	Projectile->SetIsHomingProjectile(true);
}

void UHP_TurretComponent::DrawTracer(const FVector& From, const FVector& To, const FLinearColor& Color) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// On NE PEUT PAS utiliser DrawDebugLine ici : tout DrawDebugHelpers.h est derrière
	// `#if ENABLE_DRAW_DEBUG`, or ENABLE_DRAW_DEBUG = (!(UE_BUILD_SHIPPING || UE_BUILD_TEST) ||
	// WITH_EDITOR) — et alpakit packages en Shipping. Le tracé serait compilé en néant dans le
	// jeu, visible uniquement dans l'éditeur.
	//
	// Le line batcher, lui, est le canal que DrawDebugLine utilise en interne et n'est pas
	// conditionné : il fonctionne dans le build livré.
	ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::World);
	if (!Batcher)
	{
		return;
	}

	Batcher->DrawLine(From, To, Color, SDPG_World, TracerThickness, TracerDuration);
}

FString UHP_TurretComponent::GetDebugLine() const
{
	const AActor* Owner = GetOwner();

	// Les munitions/douilles vivent désormais dans le manufacturer (mode externe) ou sont infinies
	// (mode interne / cheat). On indique juste le mode ; le stock exact se lit dans l'UI de la machine.
	const TCHAR* Mode = bExternalFireControl ? TEXT("machine") : TEXT("munitions inf");

	return FString::Printf(TEXT("%s : portee %.0fm, %.0f dmg / %.2fs, %d kill(s), %s"),
		Owner ? *Owner->GetName() : TEXT("?"), Range / 100.f, Damage, FireInterval, Kills, Mode);
}
