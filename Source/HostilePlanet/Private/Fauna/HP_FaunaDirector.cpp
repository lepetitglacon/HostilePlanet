#include "Fauna/HP_FaunaDirector.h"

#include "Core/HP_ModConfiguration.h"

#include "Debug/HP_DebugHud.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "AIController.h"
#include "Fauna/HP_FaunaHooks.h"
#include "UI/HP_WaveBanner.h"
#include "Scanner/HP_RadarContact.h" // le radar demande ses echos au director, pas au monde
#include "Fauna/HP_FaunaSteering.h"
#include "Fauna/HP_MobComponent.h"
#include "Nests/HP_NestComponent.h" // IsHostileCreatureClass : seule la faune hostile se groupe
#include "Nests/HP_NestDirector.h"
#include "Siege/HP_BuildingHealthComponent.h" // résolution abstraite des assauts
#include "Siege/HP_HogLikeBuildableAttackComponent.h" // la chorégraphie concrète des assaillants // GetTargetPriority : la même règle de ciblage partout (#47)
#include "Threat/HP_ThreatSubsystem.h" // cellule visée + bâtiments de la cellule

#include "Buildables/FGBuildable.h"
#include "Creature/FGAttachedLootComponent.h"
#include "Creature/FGCreatureSpawner.h"
#include "Creature/Enemy/FGEnemy.h"
#include "FGCreatureSubsystem.h"
#include "FGChatManager.h"
#include "FGHealthComponent.h"
#include "FGItemPickup.h" // le butin au sol, pour loot clean

#include "Components/SkeletalMeshComponent.h"
#include "Components/LineBatchComponent.h" // calque du corridor (/wave debug) — DrawDebug* est mort en Shipping
#include "NavigationSystem.h" // corridor d'approche des assauts : l'appel navmesh unique
#include "NavigationData.h"   // FPathFindingQuery/Result : router sur LA navmesh de l'espèce
#include "FGPlayerController.h" // Server_SpawnAttentionPingActor : le vrai ping du jeu
#include "GameFramework/Controller.h" // possession/dépossession des mobs Vanilla
#include "GameFramework/PlayerController.h" // positions des joueurs pour les fenêtres
#include "Misc/App.h" // FApp::GetDeltaTime pour le compteur de fps du HUD
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator
#include "Components/CapsuleComponent.h" // la capsule : ce que le mouvement balaie, donc le levier de #83
#include "GameFramework/CharacterMovementComponent.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h" // TObjectIterator<UClass> : les espèces chargées, pour loot clean

DEFINE_LOG_CATEGORY_STATIC(LogHPFauna, Log, All);

AHP_FaunaDirector::FPerfCounters AHP_FaunaDirector::PerfCounters;

namespace
{
	/** Chronomètre à portée pour les compteurs de perf (#81/#83) — même patron que les tourelles. */
	struct FHP_ScopedPerfTimer
	{
		double& Sink;
		const double Start;

		explicit FHP_ScopedPerfTimer(double& InSink)
			: Sink(InSink), Start(FPlatformTime::Seconds()) {}

		~FHP_ScopedPerfTimer() { Sink += FPlatformTime::Seconds() - Start; }
	};
}

namespace
{
	/**
	 * Adresse de `mNumberOfCreatures` sur un spawner, ou nullptr.
	 *
	 * ⚠️ La propriété est PROTECTED, et un spawner est un acteur du NIVEAU : ni sous-classement ni
	 * héritage ne sont sur la table. Le système de propriétés d'Unreal, lui, adresse la mémoire par
	 * le nom déclaré dans l'UPROPERTY et ignore public/protected. Même mur, même parade que
	 * `AHP_NestDirector::ReinforceSpawner` — d'où le même code, volontairement dupliqué : les deux
	 * usages sont opposés (l'un monte la population, l'autre la met à zéro) et vont diverger quand
	 * le renforcement disparaîtra.
	 */
	FInt32Interval* GetPopulationPtr(AFGCreatureSpawner* Spawner)
	{
		if (!IsValid(Spawner))
		{
			return nullptr;
		}

		// Résolue UNE fois : c'est la même classe pour tous les spawners de la carte.
		static FStructProperty* NumberProperty = nullptr;
		static bool bResolved = false;
		if (!bResolved)
		{
			bResolved = true;
			NumberProperty = FindFProperty<FStructProperty>(
				AFGCreatureSpawner::StaticClass(), TEXT("mNumberOfCreatures"));
		}

		if (!NumberProperty || NumberProperty->Struct != TBaseStructure<FInt32Interval>::Get())
		{
			// Le jeu a renommé ou retypé la propriété : on ne touche à rien et on ne casse rien.
			return nullptr;
		}

		return NumberProperty->ContainerPtrToValuePtr<FInt32Interval>(Spawner);
	}

	/**
	 * Rayon dans lequel CE spawner a le droit de faire naître ses créatures (`mSpawnRadius`).
	 *
	 * C'est la réponse du jeu à « où mes bestioles peuvent-elles apparaître ? », et donc la zone où
	 * il existe forcément de la navmesh praticable pour l'espèce — un spawner de grotte n'a jamais
	 * fait naître ses araignées dans la roche. On s'en sert pour aller CHERCHER cette navmesh au lieu
	 * de la deviner par une trace au sol.
	 *
	 * `mSpawnRadius` est `protected` et un spawner est un acteur du NIVEAU : même mur que
	 * `mNumberOfCreatures`, même échappatoire — la réflexion UPROPERTY.
	 */
	float GetSpawnRadiusCm(AFGCreatureSpawner* Spawner, float FallbackCm)
	{
		if (!IsValid(Spawner))
		{
			return FallbackCm;
		}

		static FFloatProperty* RadiusProperty = nullptr;
		static bool bResolved = false;
		if (!bResolved)
		{
			bResolved = true;
			RadiusProperty = FindFProperty<FFloatProperty>(
				AFGCreatureSpawner::StaticClass(), TEXT("mSpawnRadius"));
		}

		if (!RadiusProperty)
		{
			return FallbackCm;
		}

		const float Radius = RadiusProperty->GetPropertyValue_InContainer(Spawner);
		return (Radius > 100.f) ? Radius : FallbackCm;
	}

	/**
	 * Pose une position sur le terrain. Duplique volontairement `AHP_WaveSubsystem::ProjectToGround`.
	 *
	 * Les deux disparaîtront ensemble en #74, quand le director absorbera les vagues ; factoriser
	 * maintenant créerait une dépendance du director vers un système qu'on est en train de démonter.
	 *
	 * `UpMarginCm` dit d'où la trace PART au-dessus du point demandé — et ce n'est pas un détail :
	 * partir de très haut (défaut, 200 m) trouve « le premier sol depuis le ciel », c'est-à-dire la
	 * SURFACE. Pour un point dont le Z fait autorité (l'ancre d'un spawner de GROTTE), il faut une
	 * marge courte : partie 200 m au-dessus, la trace touchait la surface et matérialisait les
	 * araignées de la grotte sur le toit de la base (vécu 2026-08-09).
	 */
	FVector ProjectToGround(const UWorld* World, const FVector& Location, bool& bOutFoundGround,
		float UpMarginCm = 20000.f)
	{
		bOutFoundGround = false;
		if (!World)
		{
			return Location;
		}

		FHitResult GroundHit;
		const FVector TraceStart = Location + FVector(0.f, 0.f, UpMarginCm);
		const FVector TraceEnd = Location - FVector(0.f, 0.f, 20000.f);
		if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic))
		{
			bOutFoundGround = true;
			return GroundHit.ImpactPoint + FVector(0.f, 0.f, 100.f); // au-dessus du sol, pas dedans
		}

		// ⚠️ PAS DE SOL TROUVÉ = LE PLUS SOUVENT UNE CELLULE NON CHARGÉE, pas un trou dans la carte.
		// Le compter et le DIRE, parce que sans ça un benchmark à grand rayon rend un effectif
		// silencieusement amputé — et on croit mesurer 300 créatures alors qu'il y en a 40.
		return Location;
	}

	/**
	 * Désarme le timer d'orphelin d'une créature, par reflection sur `mKillOrphanHandle`.
	 *
	 * ⚠️ ON N'APPELLE PAS `AFGCreature::ClearKillOrphanTimer()`, ET C'EST UN CRASH VÉCU (2026-08-07,
	 * pile désassemblée : l'appel importé plantait dans le jeu). Cette fonction est prévue pour le
	 * « recouplage » par un spawner existant — sur une créature du director, au `mOwningSpawner`
	 * nul, elle déréférence du vide. Désarmer NOTRE façon ne touche que le handle : `ClearTimer`
	 * sur un handle jamais armé est un no-op, donc l'appel est sûr quel que soit le moment.
	 */
	void ClearOrphanTimer(AFGCreature* Creature)
	{
		if (!IsValid(Creature))
		{
			return;
		}

		static FStructProperty* HandleProperty = nullptr;
		static bool bHandleResolved = false;
		if (!bHandleResolved)
		{
			bHandleResolved = true;
			HandleProperty = FindFProperty<FStructProperty>(
				AFGCreature::StaticClass(), TEXT("mKillOrphanHandle"));
			// Comparaison par NOM : FTimerHandle n'a pas de TBaseStructure, et on ne veut pas
			// dépendre de son code généré pour un simple garde-fou.
			if (HandleProperty && (!HandleProperty->Struct
				|| HandleProperty->Struct->GetFName() != FName(TEXT("TimerHandle"))))
			{
				HandleProperty = nullptr;
			}
		}
		if (!HandleProperty)
		{
			return; // le jeu a changé : on laisse faire, ExternallyDestroyedCount le dira
		}

		if (FTimerHandle* Handle = HandleProperty->ContainerPtrToValuePtr<FTimerHandle>(Creature))
		{
			Creature->GetWorldTimerManager().ClearTimer(*Handle);
		}
	}

	/**
	 * Prépare une créature SANS controller à être déplacée par le director.
	 *
	 * Trois verrous, tous nécessaires, tous trouvés en cherchant pourquoi « ça ne bouge pas » :
	 * - `bRunPhysicsWithNoController` : sans lui le moteur jette l'entrée d'un pawn non possédé ;
	 * - le tick du movement component, que le jeu peut couper pour les créatures non possédées ;
	 * - le mode de mouvement : il n'est initialisé qu'à la POSSESSION — jamais possédé = jamais
	 *   de mode, et `PerformMovement` ne fait rien en MOVE_None.
	 */
	void EnableUnpossessedMovement(AFGCreature* Creature)
	{
		UCharacterMovementComponent* Movement = IsValid(Creature) ? Creature->GetCharacterMovement() : nullptr;
		if (!Movement)
		{
			return;
		}
		Movement->bRunPhysicsWithNoController = true;
		Movement->SetComponentTickEnabled(true);
		Movement->SetDefaultMovementMode();
	}

	/** Nom court d'une clé de groupe (le nom d'objet), pour les logs. */
	FString ShortGroupKey(const FName& Key)
	{
		FString Short = Key.ToString();
		int32 DotIndex = INDEX_NONE;
		if (Short.FindLastChar(TEXT('.'), DotIndex))
		{
			Short.MidInline(DotIndex + 1);
		}
		return Short;
	}
}

AHP_FaunaDirector::AHP_FaunaDirector()
{
	// Le tick existe mais dort : seuls le pilotage et la file de spawn en ont besoin, et ils
	// l'allument eux-mêmes (UpdateTickEnabled). Voir le commentaire de Tick() dans le .h.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// ⚠️ RÉSOLUTION EN CODE, ET SEULEMENT ICI. `ConstructorHelpers` hors constructeur compile mais
	// plante fatalement au chargement — piège déjà payé par le mod. Même chemin que le siège : le
	// director prendra sa suite en #72, autant qu'il possède sa classe de créature dès maintenant.
	static ConstructorHelpers::FClassFinder<AFGCreature> HogClass(
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C"));
	if (HogClass.Succeeded())
	{
		BenchCreatureClass = HogClass.Class;
	}

	// La table d'espèces (#72). Chemins VÉRIFIÉS sur le disque (Content/FactoryGame/Character/
	// Creature/Enemy/), pas devinés — et souples, pas des FClassFinder : voir l'avertissement sur
	// `SpeciesTable` dans le .h. ⚠️ AJOUTER EN FIN UNIQUEMENT : l'index est sauvegardé.
	const TCHAR* SpeciesPaths[] = {
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C"),                                          // 0 — aussi le repli des inconnues
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/AlphaHog/Char_AlphaHog.Char_AlphaHog_C"),                       // 1
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/CliffHog/Char_CliffHog.Char_CliffHog_C"),                       // 2
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/NuclearHog/Char_NuclearHog.Char_NuclearHog_C"),                 // 3
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Johnny/Char_Johnny.Char_Johnny_C"),                             // 4
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Stinger/Char_Stinger.Char_Stinger_C"),                              // 5
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Stinger/SmallStinger/Char_Stinger_Child.Char_Stinger_Child_C"),     // 6
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Stinger/BigStinger/Char_EliteStinger.Char_EliteStinger_C"),         // 7
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterForest/Char_SpitterForestSmall.Char_SpitterForestSmall_C"),          // 8
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterForest/Char_SpitterForestAlpha.Char_SpitterForestAlpha_C"),          // 9
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterForestRed/Char_SpitterForestRedSmall.Char_SpitterForestRedSmall_C"), // 10
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterForestRed/Char_SpitterForestRedAlpha.Char_SpitterForestRedAlpha_C"), // 11
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterDesert/Char_SpitterDesertSmall.Char_SpitterDesertSmall_C"),          // 12
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterDesert/Char_SpitterDesertAlpha.Char_SpitterDesertAlpha_C"),          // 13
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterAquatic/Char_SpitterAquaticSmall.Char_SpitterAquaticSmall_C"),       // 14
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Spitter/SpitterAquatic/Char_SpitterAquaticAlpha.Char_SpitterAquaticAlpha_C"),       // 15
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/CrabHatcher/Char_CrabHatcher.Char_CrabHatcher_C"),                  // 16
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/CrabHatcher/Char_BigCrabHatcher.Char_BigCrabHatcher_C"),            // 17
	};

	SpeciesTable.Reserve(UE_ARRAY_COUNT(SpeciesPaths));
	for (const TCHAR* Path : SpeciesPaths)
	{
		SpeciesTable.Add(TSoftClassPtr<AFGCreature>(FSoftObjectPath(Path)));
	}
}

AHP_FaunaDirector* AHP_FaunaDirector::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_FaunaDirector>();
		}
	}
	return nullptr;
}

void AHP_FaunaDirector::ApplyConfig()
{
	FHP_Config Config;
	if (!UHP_ModConfiguration::Read(this, Config))
	{
		// Read() a deja logue la raison. On garde les valeurs par defaut du C++.
		return;
	}

	bVanillaSpawnEnabled = Config.Fauna.bVanillaSpawnEnabled;
	AssaultCooldownSeconds = Config.Fauna.AssaultCooldownSeconds;
	MaxActiveAssaults = Config.Fauna.MaxActiveAssaults;
	MaxNestsPerWave = Config.Fauna.MaxNestsPerWave;
	AbstractDamagePerCreaturePerSecond = Config.Fauna.AbstractDamagePerCreaturePerSecond;
	MinGamePhaseForAssaults = Config.Fauna.MinGamePhaseForAssaults;
	AssaultSpeed = Config.Fauna.AssaultSpeed;

	// La section « Performance » de la config atterrit ici : c'est le directeur de faune qui
	// dépense l'essentiel du budget d'image du mod.
	FrameBudgetMs = Config.Performance.FrameBudgetMs;
	SpawnsPerFrame = Config.Performance.SpawnsPerFrame;
	InstantiateDistance = Config.Performance.InstantiateDistance;
	VanillaDistance = Config.Performance.VanillaDistance;

	UE_LOG(LogHPFauna, Log,
		TEXT("[HP] Config appliquee : %d nid(s)/vague, assauts max %d, cooldown %.0f s, budget %.1f ms, instanciation %.0f cm."),
		MaxNestsPerWave, MaxActiveAssaults, AssaultCooldownSeconds, FrameBudgetMs, InstantiateDistance);
}

void AHP_FaunaDirector::BeginPlay()
{
	Super::BeginPlay();

	// Avant tout le reste : la config du joueur écrase les valeurs par défaut du code.
	ApplyConfig();

	// ⚠️ ON NE FAIT RIEN D'AUTRE ICI, ET C'EST LE POINT. Le premier jet s'abonnait aux délégués et armait un
	// timer dès le BeginPlay : le jeu plantait ~5 s plus tard dans notre code, et il fallait un Ship
	// complet par hypothèse pour savoir laquelle des trois briques en était la cause. Tant que ce
	// crash n'est pas situé, tout démarre éteint et s'allume à la main (`/fauna on`).
	FHP_DebugHud::RegisterSection(TEXT("fauna"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			// Le FPS se calcule ICI parce que ce fournisseur est appelé à chaque frame — c'est le
			// seul endroit qui voit passer le temps. Deux opérations, aucun parcours : c'est ce que
			// « bon marché » veut dire pour un fournisseur de HUD.
			const float Delta = FApp::GetDeltaTime();
			SmoothedDeltaTime = (SmoothedDeltaTime <= 0.f)
				? Delta
				: FMath::Lerp(SmoothedDeltaTime, Delta, 0.1f);

			const float Fps = (SmoothedDeltaTime > 0.f) ? (1.f / SmoothedDeltaTime) : 0.f;

			// Le compteur de creatures et les fps cote a cote : c'est exactement le couple qu'on
			// lit pendant un benchmark, et l'avoir a l'ecran evite l'aller-retour par la console.
			Out.Add(FString::Printf(TEXT("mobs %d  |  %.0f fps (%.1f ms)"),
				CachedCreatureCount, Fps, SmoothedDeltaTime * 1000.f));

			Out.Append(FaunaHudCache);
		}));

	// La section « waves » a change de proprietaire a l'etape 7 mais garde sa CLE : le panel F7 et
	// /hud la retrouvent la ou elle a toujours ete.
	FHP_DebugHud::RegisterSection(TEXT("waves"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			Out.Append(AssaultHudCache);
		}));

	// Compteur toujours actif, meme director inerte : le benchmark en a besoin sans avoir a
	// allumer l'inventaire des spawners.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			CountTimerHandle, this, &AHP_FaunaDirector::CountTick, 1.f, /*bLoop=*/true);

		// Le maître sauvegardé se réarme SEUL — mais pas dans BeginPlay même : l'allumage touche
		// des subsystems du jeu pendant que le monde finit de se mettre en place. Deux secondes
		// plus tard tout le monde est là (même délai que la promotion des nids).
		if (bMasterEnabled)
		{
			World->GetTimerManager().SetTimer(MasterArmTimerHandle,
				FTimerDelegate::CreateWeakLambda(this, [this]()
				{
					UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: maitre sauvegarde ON — reallumage automatique."));
					ApplyMasterLevers(true);
				}),
				2.f, /*bLoop=*/false);
		}
	}

	CountTick();
	RefreshHudCache();

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna director pret, %s"),
		bMasterEnabled
			? TEXT("maitre sauvegarde ON (reallumage dans 2 s).")
			: TEXT("INERTE. /hp on pour tout allumer, /fauna pour les leviers fins."));

	// Si quelqu'un a mis bActive=true dans les defaults, on respecte — mais en le disant.
	if (bActive)
	{
		bActive = false;
		SetActive(true);
	}
}

void AHP_FaunaDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FHP_DebugHud::UnregisterSection(TEXT("fauna"));
	FHP_DebugHud::UnregisterSection(TEXT("waves"));
	FHP_WaveBanner::Shutdown();

	// Rendre les populations d'origine avant de partir, puis débrancher délégués et timer.
	if (bZeroSpawnerPopulation)
	{
		SetZeroSpawnerPopulation(false);
	}
	SetActive(false);

	// ⚠️ Le drapeau des hooks vit dans le PROCESSUS, pas dans le monde : sans ce retour au vanilla,
	// une coupure survivrait à la partie et étoufferait la faune dès le chargement de la suivante,
	// avant même qu'un director existe pour le dire.
	SetVanillaSpawnEnabled(true);

	// Même raison pour les invokers : on a allumé une génération de tuiles sur des spawners DU JEU.
	// Vider la table suffit à ce que le balayage n'y revienne plus, mais il faut rendre l'état.
	//
	// ⚠️ SAUF quand le monde s'en va (quitter vers le bureau, retour au menu, changement de carte) :
	// `RegisterAsNavigationInvoker` passe par le système de navigation, qui est déjà démonté à ce
	// moment-là — l'appel plante en lisant un pointeur nul (EXCEPTION_ACCESS_VIOLATION 0x1a0).
	// Il n'y a de toute façon plus rien à rendre : la nav meurt avec le monde.
	const bool bWorldGoingAway =
		EndPlayReason == EEndPlayReason::EndPlayInEditor ||
		EndPlayReason == EEndPlayReason::LevelTransition ||
		EndPlayReason == EEndPlayReason::RemovedFromWorld ||
		EndPlayReason == EEndPlayReason::Quit ||
		(GetWorld() && GetWorld()->bIsTearingDown);

	if (!bWorldGoingAway)
	{
		for (const TPair<FName, TWeakObjectPtr<AFGCreatureSpawner>>& Pair : AssaultInvokers)
		{
			if (AFGCreatureSpawner* Spawner = Pair.Value.Get())
			{
				Spawner->RegisterAsNavigationInvoker(false);
				if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(GetWorld()))
				{
					NavSys->UnregisterInvoker(*Spawner);
				}
			}
		}
	}
	AssaultInvokers.Empty();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountTimerHandle);
		World->GetTimerManager().ClearTimer(GrowthTimerHandle);
		World->GetTimerManager().ClearTimer(WindowTimerHandle);
		World->GetTimerManager().ClearTimer(SyncTimerHandle);
		World->GetTimerManager().ClearTimer(MasterArmTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AHP_FaunaDirector::SetMasterEnabled(bool bEnabled)
{
	// Le drapeau d'abord, les leviers ensuite : si un levier plante, la sauvegarde retiendra quand
	// même l'intention du joueur, et le prochain chargement retentera — ce qui rend le crash
	// reproductible au lieu de le faire disparaître derrière un état à moitié appliqué.
	bMasterEnabled = bEnabled;
	ApplyMasterLevers(bEnabled);
	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: maitre %s (retenu en sauvegarde)."),
		bEnabled ? TEXT("ON") : TEXT("OFF"));
}

void AHP_FaunaDirector::ApplyMasterLevers(bool bEnabled)
{
	if (bEnabled)
	{
		// L'ordre du flux de test manuel : couper le jeu, connaître les spawners, peupler,
		// matérialiser.
		SetVanillaSpawnEnabled(false);
		SetActive(true);
		SetPopulateGroups(true);
		SetWindowEnabled(true);
	}
	else
	{
		// L'ordre inverse : rendre les acteurs au numérique d'abord, rendre le spawn au jeu en
		// dernier.
		SetWindowEnabled(false);
		SetPopulateGroups(false);
		SetActive(false);
		SetVanillaSpawnEnabled(true);
	}
}

void AHP_FaunaDirector::SetActive(bool bNewActive)
{
	if (bActive == bNewActive)
	{
		return;
	}

	bActive = bNewActive;
	UWorld* World = GetWorld();

	if (bActive)
	{
		UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: activation — abonnement aux delegues de spawners."));

		// L'INVENTAIRE SE FAIT SANS AUCUN HOOK. `AFGCreatureSubsystem` expose deux délégués publics
		// qui annoncent chaque spawner au fur et à mesure que le world partition le charge : c'est
		// exactement la liste vivante qu'il nous faut, et elle ne coûte pas un patch.
		if (AFGCreatureSubsystem* Creatures = AFGCreatureSubsystem::Get(this))
		{
			SpawnerRegisteredHandle = Creatures->mOnSpawnerRegistered.AddUObject(
				this, &AHP_FaunaDirector::OnSpawnerRegistered);
			SpawnerUnregisteredHandle = Creatures->mOnSpawnerUnregistered.AddUObject(
				this, &AHP_FaunaDirector::OnSpawnerUnregistered);
		}
		else
		{
			UE_LOG(LogHPFauna, Warning, TEXT("[HP] Fauna: AFGCreatureSubsystem introuvable, pas d'abonnement."));
		}

		// Un premier balayage tout de suite : les délégués ne préviennent que de ce qui arrive
		// APRÈS nous, et le monde est déjà largement chargé au moment où l'on s'allume.
		SweepOnce();

		if (World)
		{
			World->GetTimerManager().SetTimer(
				SweepTimerHandle, this, &AHP_FaunaDirector::SweepTick,
				FMath::Max(SweepInterval, 1.f), /*bLoop=*/true);
		}
	}
	else
	{
		UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: extinction."));

		if (AFGCreatureSubsystem* Creatures = AFGCreatureSubsystem::Get(this))
		{
			Creatures->mOnSpawnerRegistered.Remove(SpawnerRegisteredHandle);
			Creatures->mOnSpawnerUnregistered.Remove(SpawnerUnregisteredHandle);
		}
		SpawnerRegisteredHandle.Reset();
		SpawnerUnregisteredHandle.Reset();

		if (World)
		{
			World->GetTimerManager().ClearTimer(SweepTimerHandle);
		}
	}

	RefreshHudCache();
}

void AHP_FaunaDirector::OnSpawnerRegistered(AFGCreatureSpawner* Spawner)
{
	TrackSpawner(Spawner);
}

void AHP_FaunaDirector::OnSpawnerUnregistered(AFGCreatureSpawner* Spawner)
{
	if (!Spawner)
	{
		return;
	}

	// ON GARDE L'ENTRÉE. Un spawner déchargé n'a pas disparu du monde : sa cellule reviendra. Oublier
	// l'entrée ferait retomber le compteur à chaque aller-retour et rendrait l'inventaire illisible.
	//
	// ⚠️ `FObjectKey` se construit SANS déréférencer l'objet — c'est exactement pourquoi la clé n'est
	// plus un chemin d'objet : ici, le spawner est en train de partir.
	if (FHP_SpawnerEntry* Entry = Inventory.Find(FObjectKey(Spawner)))
	{
		Entry->Spawner = nullptr;
		// La population reprend sa valeur d'origine toute seule au rechargement de la cellule
		// (`mNumberOfCreatures` n'est pas `SaveGame`) : le filet est à réappliquer, pas à retirer.
		Entry->bZeroed = false;
	}
}

void AHP_FaunaDirector::TrackSpawner(AFGCreatureSpawner* Spawner)
{
	if (!IsValid(Spawner))
	{
		return;
	}

	FHP_SpawnerEntry& Entry = Inventory.FindOrAdd(FObjectKey(Spawner));
	Entry.Spawner = Spawner;

	// Photographier la population AVANT toute modification, et une seule fois : si on repassait ici
	// après avoir mis à zéro, on mémoriserait zéro comme valeur « d'origine » et `/fauna pop off`
	// ne rendrait plus rien.
	if (!Entry.bPopulationCaptured)
	{
		if (const FInt32Interval* Population = GetPopulationPtr(Spawner))
		{
			Entry.OriginalPopulation = *Population;
			Entry.bPopulationCaptured = true;
		}
	}

	ApplyPopulationPolicy(Entry);

	// Le peuplement suit l'inventaire : chaque spawner rencontré (délégué ou balayage) reçoit son
	// groupe résident s'il n'en a pas. C'est le même geste que la promotion des nids — le world
	// partition décide de ce qu'on voit, on peuple au fil de l'eau.
	EnsureGroupForSpawner(Spawner);
}

int32 AHP_FaunaDirector::SweepOnce()
{
	++SweepCount;

	AFGCreatureSubsystem* Creatures = AFGCreatureSubsystem::Get(this);
	if (!Creatures)
	{
		UE_LOG(LogHPFauna, Warning, TEXT("[HP] Fauna: balayage #%d — AFGCreatureSubsystem introuvable."), SweepCount);
		return 0;
	}

	// Copie du tableau AVANT de le parcourir. `TrackSpawner` ne touche pas au registre du jeu
	// aujourd'hui, mais il écrit dans une propriété du spawner : si cette écriture provoquait un
	// jour un enregistrement/désenregistrement, on itérerait un tableau en train de bouger.
	const TArray<FSpawnerInfo> Snapshot = Creatures->GetAllSpawners();

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: balayage #%d — %d spawners annonces par le jeu."),
		SweepCount, Snapshot.Num());

	int32 Seen = 0;
	for (const FSpawnerInfo& Info : Snapshot)
	{
		AFGCreatureSpawner* Spawner = Info.Spawner;
		if (!IsValid(Spawner))
		{
			continue;
		}
		TrackSpawner(Spawner);
		++Seen;
	}

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: balayage #%d termine — %d valides, %d connus au total."),
		SweepCount, Seen, Inventory.Num());

	RefreshHudCache();
	return Seen;
}

void AHP_FaunaDirector::SweepTick()
{
	SweepOnce();
}

void AHP_FaunaDirector::CountTick()
{
	CachedCreatureCount = CountHostileCreatures();
	RefreshHudCache();
}

AHP_FaunaDirector::FKillReport AHP_FaunaDirector::KillHostileCreatures(const FVector& Center, float RadiusCm)
{
	FKillReport Report;

	UWorld* World = GetWorld();
	if (!World)
	{
		return Report;
	}

	const bool bLimited = (RadiusCm > 0.f);
	const float RadiusSq = RadiusCm * RadiusCm;

	// ⚠️ COLLECTE D'ABORD, DESTRUCTION ENSUITE. `Destroy()` désenregistre la créature et peut
	// invalider un itérateur en cours de route — détruire pendant qu'on parcourt le monde est le
	// genre de bug qui ne se manifeste qu'à partir d'un certain nombre de créatures.
	TArray<AFGCreature*> ToKill;
	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature))
		{
			continue;
		}

		++Report.Seen;

		// Le drapeau du jeu fait autorité ; la classe n'est qu'un filet (voir l'en-tête).
		const bool bHostile = !Creature->IsPassiveCreature() || Creature->IsA<AFGEnemy>();
		if (!bHostile)
		{
			++Report.Passive;
			continue;
		}

		if (bLimited && FVector::DistSquared(Creature->GetActorLocation(), Center) > RadiusSq)
		{
			++Report.OutOfRange;
			continue;
		}

		ToKill.Add(Creature);
	}

	for (AFGCreature* Creature : ToKill)
	{
		if (!IsValid(Creature))
		{
			continue;
		}

		// UN MOB DU DIRECTOR PERD SON RECORD, comme à la mort. Sinon Destroy() passe par
		// OnInstancedMobDestroyed (« destruction qu'on n'a pas décidée ») : le record redevient
		// numérique et la fenêtre le REMATÉRIALISE 0,5 s plus tard au même endroit, en boucle —
		// vécu 2026-08-09 avec les stingers. Le vide du cheat doit être une vraie perte ; le
		// groupe se repeuplera au rythme lent des naissances (45 s), c'est le contrat.
		FHP_CreatureGroup* Group = nullptr;
		FHP_MobRecord* Record = nullptr;
		if (FindMobByActor(Creature, Group, Record))
		{
			const uint64 MobId = Record->Id;
			ForgetInstancedActor(Creature, MobId);
			Group->Mobs.RemoveAll([MobId](const FHP_MobRecord& R) { return R.Id == MobId; });
		}

		// `Destroy()` et non des dégâts : on veut faire le vide, pas déclencher des morts avec leur
		// butin, leurs sons et leurs effets — un cheat de mise à zéro doit être silencieux.
		// Le retour est LU : un refus silencieux expliquerait « la commande dit avoir tué, et les
		// hogs sont toujours là », qui est exactement le symptôme qu'on cherchait à comprendre.
		if (Creature->Destroy())
		{
			++Report.Killed;
		}
		else
		{
			++Report.Failed;
		}
	}

	UE_LOG(LogHPFauna, Log,
		TEXT("[HP] Fauna kill: %d vues, %d passives, %d hors rayon, %d detruites, %d refusees (rayon %s)."),
		Report.Seen, Report.Passive, Report.OutOfRange, Report.Killed, Report.Failed,
		bLimited ? *FString::Printf(TEXT("%.0f m"), RadiusCm / 100.f) : TEXT("illimite"));

	RefreshHudCache();
	return Report;
}

AHP_FaunaDirector::FLootCleanReport AHP_FaunaDirector::CleanCreatureLoot(const FVector& Center, float RadiusCm)
{
	FLootCleanReport Report;

	UWorld* World = GetWorld();
	if (!World)
	{
		return Report;
	}

	const bool bLimited = (RadiusCm > 0.f);
	const float RadiusSq = RadiusCm * RadiusCm;

	// LE SOL D'ABORD — c'est le cas qui a motivé la commande : des centaines de carcasses de hogs
	// après un test de vagues. Cible : tout pickup NÉ EN COURS DE JEU (mort de créature, objet
	// lâché). Le discriminant est `RF_WasLoaded` : seul un acteur chargé depuis le paquet de la
	// carte le porte — les limaces et baies PLACÉES dans le monde sont donc épargnées, un butin
	// restauré par la sauvegarde (re-spawné au chargement) est bien nettoyé.
	// Collecte d'abord, destruction ensuite : même prudence d'itérateur que le kill.
	TArray<AFGItemPickup*> PickupsToDestroy;
	for (TActorIterator<AFGItemPickup> It(World); It; ++It)
	{
		AFGItemPickup* Pickup = *It;
		if (!IsValid(Pickup) || Pickup->HasAnyFlags(RF_WasLoaded))
		{
			continue;
		}

		if (bLimited && FVector::DistSquared(Pickup->GetActorLocation(), Center) > RadiusSq)
		{
			++Report.PickupsOutOfRange;
			continue;
		}

		PickupsToDestroy.Add(Pickup);
	}

	for (AFGItemPickup* Pickup : PickupsToDestroy)
	{
		if (IsValid(Pickup) && Pickup->Destroy())
		{
			++Report.Pickups;
		}
	}

	// Même mur que `GetPopulationPtr` : propriété PROTECTED sur des Blueprints du jeu, donc
	// réflexion. Résolue une fois pour tout le passage — c'est la même classe de base partout.
	FObjectPropertyBase* ItemToDropProperty = FindFProperty<FObjectPropertyBase>(
		AFGCreature::StaticClass(), TEXT("mItemToDrop"));
	if (!ItemToDropProperty)
	{
		// Le jeu a renommé ou retypé la propriété : le sol est nettoyé, mais on ne peut pas
		// empêcher les prochains drops — et on le DIT.
		Report.bPropertyFound = false;
		return Report;
	}

	// `mAttachedItemPickup` est privé sur le composant de butin attaché : sans lui, détruire le
	// composant laisserait l'objet flotter, orphelin, à côté du corps. S'il est introuvable, on
	// détruit quand même le composant — un pickup orphelin est un moindre mal, pas une raison
	// d'annuler le nettoyage.
	FObjectPropertyBase* AttachedPickupProperty = FindFProperty<FObjectPropertyBase>(
		UFGAttachedLootComponent::StaticClass(), TEXT("mAttachedItemPickup"));

	// LES ESPÈCES (CDO) D'ABORD : les spawns FUTURS naissent du CDO, butin compris — vider les
	// seules instances chargées serait défait par la vague suivante. On parcourt les classes
	// chargées, pas un registre : ce qui n'est pas en mémoire n'a pas de CDO à vider, et sera
	// couvert par un prochain passage de la commande.
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!Class->IsChildOf(AFGCreature::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract))
		{
			continue;
		}

		AFGCreature* DefaultCreature = Class->GetDefaultObject<AFGCreature>();
		if (!DefaultCreature)
		{
			continue;
		}

		// Même règle d'hostilité que `/fauna kill` : le drapeau du jeu fait autorité, la classe
		// n'est qu'un filet. Le doggo (passif) garde son butin — c'est toute sa raison d'être.
		const bool bHostile = !DefaultCreature->IsPassiveCreature() || DefaultCreature->IsA<AFGEnemy>();
		if (!bHostile)
		{
			continue;
		}

		// Compté seulement si l'espèce avait un drop : « 3 especes » doit vouloir dire quelque
		// chose, pas recompter à l'identique au deuxième passage.
		if (ItemToDropProperty->GetObjectPropertyValue_InContainer(DefaultCreature) != nullptr)
		{
			ItemToDropProperty->SetObjectPropertyValue_InContainer(DefaultCreature, nullptr);
			++Report.Species;
		}
	}

	// LES INSTANCES ENSUITE : elles ont copié le CDO à leur naissance, leur `mItemToDrop` à elles
	// est déjà rempli. TActorIterator et pas le registre du jeu, pour la même raison que le kill.
	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature))
		{
			continue;
		}

		++Report.Seen;

		const bool bHostile = !Creature->IsPassiveCreature() || Creature->IsA<AFGEnemy>();
		if (!bHostile)
		{
			++Report.Passive;
			continue;
		}

		if (ItemToDropProperty->GetObjectPropertyValue_InContainer(Creature) != nullptr)
		{
			ItemToDropProperty->SetObjectPropertyValue_InContainer(Creature, nullptr);
			++Report.Stripped;
		}

		// Le butin attaché au corps (rempli par `mAttachedItemLootTable` des spawners vanilla) :
		// l'objet d'abord, le composant ensuite. `Destroy()` sur un acteur déjà condamné est
		// inoffensif, l'ordre inverse ne l'est pas.
		TInlineComponentArray<UFGAttachedLootComponent*> LootComponents(Creature);
		for (UFGAttachedLootComponent* Loot : LootComponents)
		{
			if (AttachedPickupProperty)
			{
				if (AActor* Pickup = Cast<AActor>(AttachedPickupProperty->GetObjectPropertyValue_InContainer(Loot)))
				{
					Pickup->Destroy();
				}
			}
			Loot->DestroyComponent();
			++Report.Attached;
		}
	}

	UE_LOG(LogHPFauna, Log,
		TEXT("[HP] Fauna loot clean: %d butins au sol detruits (%d hors rayon), %d especes neutralisees, %d instances videes, %d butins attaches detruits (%d vues, %d passives epargnees)."),
		Report.Pickups, Report.PickupsOutOfRange, Report.Species, Report.Stripped, Report.Attached, Report.Seen, Report.Passive);

	return Report;
}

int32 AHP_FaunaDirector::CountHostileCreatures() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	int32 Count = 0;
	for (TActorIterator<AFGCreature> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const AFGCreature* Creature = *It;
		if (IsValid(Creature) && (!Creature->IsPassiveCreature() || Creature->IsA<AFGEnemy>()))
		{
			++Count;
		}
	}
	return Count;
}

int32 AHP_FaunaDirector::CountCorpses() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	int32 Count = 0;
	for (TActorIterator<AFGCreature> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const AFGCreature* Creature = *It;
		if (!IsValid(Creature) || (Creature->IsPassiveCreature() && !Creature->IsA<AFGEnemy>()))
		{
			continue;
		}
		const UFGHealthComponent* Health = Creature->GetHealthComponent();
		if (Health && Health->IsDead())
		{
			++Count;
		}
	}
	return Count;
}

void AHP_FaunaDirector::GetCrowdStats(int32& OutMovers, float& OutRadiusCm, float& OutDensityPer100m2) const
{
	OutMovers = 0;
	OutRadiusCm = 0.f;
	OutDensityPer100m2 = 0.f;

	// Les VIVANTS matérialisés seulement : un cadavre ne se bouscule plus, un numérique n'existe
	// pas. Ce sont eux qui paient la collision, donc eux dont la densité nous intéresse.
	TArray<FVector> Positions;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		for (const FHP_MobRecord& Record : Pair.Value.Mobs)
		{
			if (Record.Form == EHP_MobForm::Numeric)
			{
				continue;
			}
			const TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
			const AFGCreature* Creature = Weak ? Weak->Get() : nullptr;
			if (!IsValid(Creature))
			{
				continue;
			}
			const UFGHealthComponent* Health = Creature->GetHealthComponent();
			if (Health && Health->IsDead())
			{
				continue;
			}
			Positions.Add(Creature->GetActorLocation());
		}
	}

	OutMovers = Positions.Num();
	if (OutMovers < 2)
	{
		return;
	}

	FVector Centroid = FVector::ZeroVector;
	for (const FVector& P : Positions)
	{
		Centroid += P;
	}
	Centroid /= static_cast<float>(OutMovers);

	// Rayon quadratique moyen (O(n)) plutôt que la distance au plus proche voisin (O(n²)) : à
	// 1 Hz sur 500 mobs, le second coûterait ce qu'on essaie de mesurer.
	double SumSq = 0.0;
	for (const FVector& P : Positions)
	{
		SumSq += FVector::DistSquared2D(P, Centroid);
	}
	OutRadiusCm = FMath::Sqrt(static_cast<float>(SumSq / OutMovers));

	const float AreaM2 = PI * FMath::Square(OutRadiusCm / 100.f);
	OutDensityPer100m2 = AreaM2 > KINDA_SMALL_NUMBER
		? (static_cast<float>(OutMovers) * 100.f / AreaM2)
		: 0.f;
}

void AHP_FaunaDirector::ApplyInterMobCollision(AFGCreature* Creature) const
{
	if (!IsValid(Creature))
	{
		return;
	}

	// LA CAPSULE, pas le mesh : c'est elle que le CharacterMovementComponent balaie à chaque frame.
	// `Ignore` sur le canal Pawn = les mobs se traversent entre eux. Ils gardent leur réponse aux
	// autres canaux, donc les traces de visée des tourelles et les projectiles les touchent
	// toujours — on retire la bousculade, pas la présence.
	if (UCapsuleComponent* Capsule = Creature->GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn,
			bNoInterMobCollision ? ECR_Ignore : ECR_Block);
	}
}

void AHP_FaunaDirector::ApplyMovementComponentForForm(AFGCreature* Creature, EHP_MobForm Form) const
{
	if (!IsValid(Creature))
	{
		return;
	}

	UCharacterMovementComponent* Move = Creature->GetCharacterMovement();
	if (!Move)
	{
		return;
	}

	// ⚠️ SEULE la forme Visual passe en direct. Un mob Vanilla appartient à l'IA du jeu — sans
	// composant de mouvement il ne saurait plus ni marcher ni attaquer.
	if (Form == EHP_MobForm::Visual && bDirectVisualMovement)
	{
		Move->StopMovementImmediately();
		Move->SetMovementMode(MOVE_None);
		Move->SetComponentTickEnabled(false); // c'est CE tick qui coûte les ~150 µs par mob

		// MICRO-OPTIMISATION : déplacer une capsule qui génère des overlaps oblige le moteur à
		// recalculer, à chaque pas, qui entre et qui sort de qui. Un mob Visual n'a aucun
		// comportement d'overlap — il est dessiné et il se fait tirer dessus, c'est tout. Les
		// TRACES (visée, projectiles) ne passent pas par là : elles restent intactes.
		if (UCapsuleComponent* Capsule = Creature->GetCapsuleComponent())
		{
			Capsule->SetGenerateOverlapEvents(false);
		}
	}
	else
	{
		Move->SetComponentTickEnabled(true);
		if (Move->MovementMode == MOVE_None)
		{
			Move->SetMovementMode(MOVE_Walking);
		}
		if (UCapsuleComponent* Capsule = Creature->GetCapsuleComponent())
		{
			Capsule->SetGenerateOverlapEvents(true);
		}
	}
}

FVector AHP_FaunaDirector::StepDirectMotion(AFGCreature* Creature, uint64 MobId,
	const FVector& DesiredVelocity, float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(Creature))
	{
		return FVector::ZeroVector;
	}

	// Compteur dédié : son rapport au nombre de pas EST le coût réel d'un mob Visual par frame,
	// celui que `VisualCostMs` doit refléter (`/fauna budget auto`).
	FHP_ScopedPerfTimer MotionTimer(PerfCounters.MotionSec);
	++PerfCounters.MotionSteps;

	FHP_VisualMotion& Motion = VisualMotion.FindOrAdd(MobId);

	// Inertie douce plutôt qu'une vitesse posée sèchement : sans elle, un troupeau qui change
	// d'avis se téléporte en zigzag. C'est le seul reste d'« accélération » qu'on garde.
	Motion.Velocity = FMath::VInterpTo(Motion.Velocity, DesiredVelocity, DeltaSeconds, 6.f);

	FVector Position = Creature->GetActorLocation() + Motion.Velocity * DeltaSeconds;

	// LE SOL, À ~1 Hz ET ÉTALÉ. Une trace par mob et par frame, c'est précisément ce que faisait le
	// composant de mouvement et ce qu'on vient de retirer. Le décalage par l'id évite que les 500
	// tracent la même frame.
	const float Now = World->GetTimeSeconds();
	if (!Motion.bGroundValid || Now >= Motion.NextGroundTraceAt)
	{
		FCollisionQueryParams QueryParams;
		QueryParams.AddIgnoredActor(Creature);

		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit,
			Position + FVector(0.f, 0.f, 300.f), Position - FVector(0.f, 0.f, 2000.f),
			ECC_Visibility, QueryParams))
		{
			Motion.GroundZ = Hit.ImpactPoint.Z;
			Motion.bGroundValid = true;
		}
		Motion.NextGroundTraceAt = Now + 1.f + static_cast<float>(MobId % 20) * 0.05f;
	}

	if (Motion.bGroundValid)
	{
		// On REJOINT l'altitude du sol au lieu de l'imposer : une marche franchie d'un coup se
		// verrait, et la trace n'est fraîche qu'à la seconde près.
		float HalfHeight = 0.f;
		if (const UCapsuleComponent* Capsule = Creature->GetCapsuleComponent())
		{
			HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
		Position.Z = FMath::FInterpTo(Position.Z, Motion.GroundZ + HalfHeight, DeltaSeconds, 8.f);
	}

	// Le mob regarde où il va (yaw seul : un quadrupède ne se penche pas).
	const FVector Flat(Motion.Velocity.X, Motion.Velocity.Y, 0.f);
	const FRotator Current = Creature->GetActorRotation();
	const FRotator Rotation = Flat.IsNearlyZero()
		? Current
		: FMath::RInterpTo(Current, FRotator(0.f, Flat.Rotation().Yaw, 0.f), DeltaSeconds, 6.f);

	// ⚠️ UN SEUL APPEL pour la position ET la rotation. Deux appels séparés, c'est deux mises à
	// jour de transform par mob et par frame — donc deux propagations vers le mesh squelettique
	// enfant, deux invalidations de bounds. À 500 mobs à 60 fps, ça fait 60 000 transforms de trop
	// par seconde pour un résultat identique.
	//
	// Sans sweep : aucune requête de collision. C'est TOUT l'intérêt — la séparation est déjà
	// assurée par les boids, et le mob reste touchable (sa capsule bouge avec lui).
	Creature->SetActorLocationAndRotation(Position, Rotation,
		/*bSweep=*/false, nullptr, ETeleportType::TeleportPhysics);

	return Motion.Velocity;
}

void AHP_FaunaDirector::SetDirectVisualMovement(bool bEnabled)
{
	bDirectVisualMovement = bEnabled;

	// Application immédiate : le levier doit se mesurer dans la même session que son contraire.
	int32 Touched = 0;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		for (const FHP_MobRecord& Record : Pair.Value.Mobs)
		{
			const TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
			if (AFGCreature* Creature = Weak ? Weak->Get() : nullptr)
			{
				ApplyMovementComponentForForm(Creature, Record.Form);
				++Touched;
			}
		}
	}

	if (!bEnabled)
	{
		VisualMotion.Empty(); // on rend la main au moteur : notre élan n'a plus de sens
	}

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: mouvement direct %s sur %d creature(s)."),
		bEnabled ? TEXT("ACTIF") : TEXT("rendu au CharacterMovement"), Touched);
}

void AHP_FaunaDirector::SetVisualAnimation(bool bEnabled)
{
	bVisualAnimation = bEnabled;

	// Ré-application immédiate : c'est la forme qui décide, on la repasse telle quelle.
	int32 Touched = 0;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		for (const FHP_MobRecord& Record : Pair.Value.Mobs)
		{
			if (Record.Form != EHP_MobForm::Visual)
			{
				continue;
			}
			const TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
			if (AFGCreature* Creature = Weak ? Weak->Get() : nullptr)
			{
				ApplyFormToActor(Pair.Value, Creature, Record.Form);
				++Touched;
			}
		}
	}

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: animation des Visual %s sur %d creature(s)."),
		bEnabled ? TEXT("RENDUE") : TEXT("coupee"), Touched);
}

void AHP_FaunaDirector::SetNoInterMobCollision(bool bEnabled)
{
	bNoInterMobCollision = bEnabled;

	// Application immédiate : le test doit se voir dans la seconde, pas à la vague suivante.
	int32 Touched = 0;
	for (const TPair<uint64, TWeakObjectPtr<AFGCreature>>& Pair : InstancedMobs)
	{
		if (AFGCreature* Creature = Pair.Value.Get())
		{
			ApplyInterMobCollision(Creature);
			++Touched;
		}
	}

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: collision mob<->mob %s sur %d creature(s)."),
		bEnabled ? TEXT("COUPEE") : TEXT("retablie"), Touched);
}

int32 AHP_FaunaDirector::ClearCorpses()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	TArray<AFGCreature*> Doomed;
	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature) || (Creature->IsPassiveCreature() && !Creature->IsA<AFGEnemy>()))
		{
			continue;
		}
		const UFGHealthComponent* Health = Creature->GetHealthComponent();
		if (Health && Health->IsDead())
		{
			Doomed.Add(Creature);
		}
	}

	// Collecte puis destruction : détruire pendant un TActorIterator invalide l'itération.
	for (AFGCreature* Creature : Doomed)
	{
		CorpseSeenAt.Remove(FObjectKey(Creature));
		Creature->Destroy();
	}

	return Doomed.Num();
}

void AHP_FaunaDirector::CorpseSweep()
{
	FHP_ScopedPerfTimer PerfTimer(PerfCounters.CorpseSec);

	UWorld* World = GetWorld();
	if (!World || CorpseLifetimeS <= 0.f)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now < NextCorpseSweepAt)
	{
		return;
	}
	NextCorpseSweepAt = Now + 1.f; // 1 Hz : un cadavre n'est pas à la seconde près

	TArray<AFGCreature*> Doomed;
	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature) || (Creature->IsPassiveCreature() && !Creature->IsA<AFGEnemy>()))
		{
			continue;
		}
		const UFGHealthComponent* Health = Creature->GetHealthComponent();
		if (!Health || !Health->IsDead())
		{
			continue;
		}

		// Le jeu ne dit pas QUAND une créature est morte : on date le premier passage où on la
		// voit morte. Un cadavre déjà là au moment où l'on allume le levier part donc au plus
		// tard CorpseLifetimeS après l'allumage, jamais avant — c'est le comportement voulu.
		const FObjectKey Key(Creature);
		if (const float* SeenAt = CorpseSeenAt.Find(Key))
		{
			if (Now - *SeenAt >= CorpseLifetimeS)
			{
				Doomed.Add(Creature);
			}
		}
		else
		{
			CorpseSeenAt.Add(Key, Now);
		}
	}

	// PLAFONNÉ à 8 destructions par passe : détruire une créature déclenche ragdoll, GC et navmesh
	// dans la même frame, et une fin de vague en laisse 40+ à expirer la même seconde — c'est la
	// frame de 297 ms mesurée au banc (bench_20260812-142159.csv, t=182,8 s, toutes les colonnes du
	// mod à zéro). Les survivants gardent leur date : ils partent aux passes suivantes, à 1 Hz —
	// un cadavre qui s'attarde quelques secondes de plus ne se voit pas, une frame gelée si.
	constexpr int32 MaxDestroysPerSweep = 8;
	const int32 ToDestroy = FMath::Min(Doomed.Num(), MaxDestroysPerSweep);
	for (int32 i = 0; i < ToDestroy; ++i)
	{
		CorpseSeenAt.Remove(FObjectKey(Doomed[i]));
		Doomed[i]->Destroy();
	}

	// La table ne doit pas enfler avec les entrées d'acteurs déjà partis.
	if (CorpseSeenAt.Num() > 2048)
	{
		for (auto It = CorpseSeenAt.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
	}
}

int32 AHP_FaunaDirector::SpawnBenchmarkCreatures(const FVector& Center, int32 Count, float RadiusCm,
	EHP_BenchStrip Strip)
{
	UWorld* World = GetWorld();
	if (!World || !BenchCreatureClass)
	{
		UE_LOG(LogHPFauna, Warning, TEXT("[HP] Fauna bench: monde ou classe de creature absent."));
		return 0;
	}

	// Drapeaux indépendants : chacun se pose sans entraîner les autres.
	auto Has = [Strip](EHP_BenchStrip Flag)
	{
		return EnumHasAnyFlags(Strip, Flag);
	};

	const float Radius = FMath::Max(RadiusCm, 200.f);

	int32 Spawned = 0;
	int32 NoGround = 0;
	int32 SpawnRefused = 0;

	// ⚠️ DISQUE UNIFORME BORNÉ AU RAYON DEMANDÉ (spirale de Vogel, dite « du tournesol »).
	//
	// Le premier jet posait les créatures sur un anneau dont le rayon GRANDISSAIT tous les douze
	// spawns : à 300 créatures et 200 m demandés, la dernière atterrissait à 920 m. Le monde n'est
	// pas chargé si loin, donc le trace au sol ne trouvait rien et la plupart des spawns
	// échouaient — 40 survivantes sur 300, alignées sur l'arc où le terrain existait encore. Un
	// benchmark qui ment sur son effectif ne mesure rien.
	//
	// `sqrt(t)` et non `t` : c'est ce qui donne une densité UNIFORME sur le disque. Sans la racine,
	// tout s'agglutine au centre — et on remesurerait la bousculade au lieu du coût d'une créature.
	// L'angle d'or répartit les directions sans jamais aligner deux voisines.
	constexpr float GoldenAngle = 2.39996323f;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float T = (Count > 1) ? ((static_cast<float>(Index) + 0.5f) / Count) : 0.f;
		const float Ring = Radius * FMath::Sqrt(T);
		const float Angle = Index * GoldenAngle;
		const FVector Offset(FMath::Cos(Angle) * Ring, FMath::Sin(Angle) * Ring, 0.f);

		bool bFoundGround = false;
		const FVector Location = ProjectToGround(World, Center + Offset, bFoundGround);
		if (!bFoundGround)
		{
			++NoGround;
		}
		const FTransform SpawnTransform(FRotator::ZeroRotator, Location);

		// ⚠️ SPAWN DIFFÉRÉ, ET C'EST NÉCESSAIRE POUR `NoAI`. `AutoPossessAI` décide de la création du
		// controller au moment du `BeginPlay` : le régler après un `SpawnActor` classique arriverait
		// trop tard, le controller existerait déjà. Le spawn différé ouvre exactement la fenêtre où
		// la propriété compte encore.
		//
		// Spawn NU par ailleurs : ni Owner ni OverrideLevel, donc PersistentLevel — la créature ne
		// part pas avec une cellule de streaming. Et aucun composant de siège : on mesure une
		// créature du jeu, pas notre logique par-dessus.
		AFGCreature* Creature = World->SpawnActorDeferred<AFGCreature>(
			BenchCreatureClass, SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Creature)
		{
			++SpawnRefused;
			continue;
		}

		if (Has(EHP_BenchStrip::NoAI))
		{
			Creature->AutoPossessAI = EAutoPossessAI::Disabled;
		}

		Creature->FinishSpawning(SpawnTransform);

		if (Has(EHP_BenchStrip::NoMove))
		{
			if (UCharacterMovementComponent* Movement = Creature->GetCharacterMovement())
			{
				Movement->DisableMovement();
				Movement->SetComponentTickEnabled(false);
			}
		}

		if (Has(EHP_BenchStrip::NoAnim))
		{
			if (USkeletalMeshComponent* Mesh = Creature->GetMesh())
			{
				// ⚠️ LES TROIS ENSEMBLE, ET DANS CET ORDRE. Couper le tick du composant devrait
				// suffire, mais le rendu peut réveiller l'évaluation de pose par un autre chemin :
				// `bNoSkeletonUpdate` coupe la mise à jour du squelette, et l'option de visibilité
				// empêche que « redevenu visible » relance tout. On veut mesurer une absence
				// d'animation, pas une animation intermittente.
				//
				// La créature garde son mesh et reste donc DESSINÉE : c'est voulu. On isole le coût
				// de l'ANIMATION (anim graph + skinning), pas celui du rendu.
				Mesh->bNoSkeletonUpdate = true;
				Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
				Mesh->SetComponentTickEnabled(false);
			}
		}

		if (Has(EHP_BenchStrip::NoCollision))
		{
			Creature->SetActorEnableCollision(false);
		}

		if (Has(EHP_BenchStrip::NoTick))
		{
			Creature->SetActorTickEnabled(false);
		}

		// Le timer d'orphelin mangeait les créatures de bench en ~60 s (observé : 300 -> 273 -> 271
		// perdues entre deux commandes) : un bench qui fond ne mesure rien, et un test de pilotage
		// encore moins. Désarmé pour TOUTES les créatures de bench.
		ClearOrphanTimer(Creature);

		// Enrôlée pour le pilotage de test (étape 3) : sans controller, seule une commande
		// `/fauna steer` peut la faire bouger — c'est exactement ce qu'on veut prouver.
		if (Has(EHP_BenchStrip::NoAI))
		{
			EnableUnpossessedMovement(Creature);
			SteerTestCreatures.Add(Creature);
		}

		++Spawned;
	}

	LastBenchNoGround = NoGround;
	LastBenchRefused = SpawnRefused;

	UE_LOG(LogHPFauna, Log,
		TEXT("[HP] Fauna bench: %d/%d spawnees, retraits=0x%02x, rayon %.0f m, %d sans sol, %d refusees."),
		Spawned, Count, static_cast<uint8>(Strip), Radius / 100.f, NoGround, SpawnRefused);

	CountTick(); // le HUD doit refleter le nouvel effectif tout de suite, pas dans une seconde
	return Spawned;
}

void AHP_FaunaDirector::ApplyPopulationPolicy(FHP_SpawnerEntry& Entry)
{
	AFGCreatureSpawner* Spawner = Entry.Spawner.Get();
	if (!IsValid(Spawner) || !Entry.bPopulationCaptured)
	{
		return;
	}

	// Rien à faire dans le cas courant : on ne va chercher l'adresse de la propriété que si l'état
	// voulu et l'état réel diffèrent.
	if (bZeroSpawnerPopulation == Entry.bZeroed)
	{
		return;
	}

	FInt32Interval* Population = GetPopulationPtr(Spawner);
	if (!Population)
	{
		return;
	}

	if (bZeroSpawnerPopulation)
	{
		Population->Min = 0;
		Population->Max = 0;
		Entry.bZeroed = true;

		// ⚠️ ON N'APPELLE PAS `PopulateSpawnData()`, ET C'EST DÉLIBÉRÉ — c'est pourtant ce que fait
		// `AHP_NestDirector::ReinforceSpawner` juste après avoir écrit la même propriété.
		//
		// Cette fonction redimensionne `mSpawnData` pour coller à la population demandée. À zéro,
		// elle la viderait donc probablement — or `mSpawnData` est `SaveGame` et porte l'historique
		// `WasKilled` / `NumTimesKilled` du joueur. On écraserait sa partie pour renforcer un filet
		// qui n'est même pas le mécanisme principal.
		//
		// CE QUE ÇA COÛTE : la nouvelle valeur ne sera lue qu'à la prochaine initialisation du
		// spawner, c'est-à-dire peut-être jamais pour un spawner déjà en place. Le filet est donc
		// plus faible qu'il n'en a l'air — raison de plus pour que le hook reste la ligne de front.
	}
	else
	{
		*Population = Entry.OriginalPopulation;
		Entry.bZeroed = false;
	}
}

// --- Peuplement numérique (#72) ---------------------------------------------

void AHP_FaunaDirector::SetPopulateGroups(bool bPopulate)
{
	if (bPopulateGroups == bPopulate)
	{
		return;
	}

	bPopulateGroups = bPopulate;
	UWorld* World = GetWorld();

	if (bPopulate)
	{
		// Une passe immédiate sur les spawners déjà connus : sans elle, il faudrait attendre le
		// prochain balayage — ou pire, l'inventaire est éteint et rien n'arriverait jamais.
		for (TPair<FObjectKey, FHP_SpawnerEntry>& Pair : Inventory)
		{
			EnsureGroupForSpawner(Pair.Value.Spawner.Get());
		}

		if (World)
		{
			World->GetTimerManager().SetTimer(
				GrowthTimerHandle, this, &AHP_FaunaDirector::GrowthTick, 1.f, /*bLoop=*/true);
		}

		UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: peuplement ON — %d groupes, %d mobs numeriques."),
			Groups.Num(), GetTotalMobCount());
	}
	else
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(GrowthTimerHandle);
		}

		// Les groupes existants RESTENT : éteindre le peuplement arrête les créations et les
		// naissances, il n'efface pas une population sauvegardée.
		UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: peuplement OFF — les %d groupes existants sont conserves."),
			Groups.Num());
	}

	RefreshHudCache();
}

void AHP_FaunaDirector::EnsureGroupForSpawner(AFGCreatureSpawner* Spawner)
{
	if (!bPopulateGroups || !IsValid(Spawner))
	{
		return;
	}

	// Seule la faune HOSTILE nous regarde : les lézards-biches et autres passifs restent au jeu.
	if (!UHP_NestComponent::IsHostileCreatureClass(Spawner->GetCreatureClass()))
	{
		return;
	}

	const FName Key = AHP_NestDirector::MakeNestKey(Spawner);
	if (Key.IsNone() || Groups.Contains(Key))
	{
		return;
	}

	AHP_NestDirector* Nests = AHP_NestDirector::Get(this);

	// Un nid détruit par le joueur ne se repeuple pas : c'est la récompense du nettoyage (#37).
	if (Nests && Nests->IsNestDestroyed(Key))
	{
		return;
	}

	// Effectif tiré de la phase du Space Elevator. Sans NestDirector (très tôt au chargement),
	// on prend l'intervalle de la phase 1 : sous-estimer est le bon défaut.
	const FInt32Interval Target = Nests ? Nests->GetTargetPopulation() : FInt32Interval(2, 4);

	FHP_CreatureGroup Group;
	Group.Key = Key;
	Group.Role = EHP_GroupRole::Resident;
	Group.AnchorKey = Key;
	Group.Position = Spawner->GetActorLocation();
	Group.SpeciesIndex = ResolveSpeciesIndex(Spawner->GetCreatureClass());
	Group.TargetCount = FMath::RandRange(Target.Min, FMath::Max(Target.Min, Target.Max));

	Group.Mobs.Reserve(Group.TargetCount);
	for (int32 Index = 0; Index < Group.TargetCount; ++Index)
	{
		Group.Mobs.Add(MakeMobRecord(Group.SpeciesIndex));
	}

	Groups.Add(Key, MoveTemp(Group));
}

void AHP_FaunaDirector::GrowthTick()
{
	FHP_ScopedPerfTimer PerfTimer(PerfCounters.GrowthSec);

	// Période FIXE du timer plutôt que le temps réel : une naissance toutes les ~45 s n'a pas
	// besoin de mieux, et ça évite de garder une « dernière visite » par groupe.
	constexpr float TickPeriod = 1.f;

	const AHP_NestDirector* Nests = AHP_NestDirector::Get(this);

	// LE FILET DES NIDS DÉTRUITS. La destruction retire le groupe au moment même (DestroyNest ->
	// RemoveResidentGroup), mais les sauvegardes d'avant ce correctif portent encore des groupes
	// orphelins — restaurés tels quels, ils rematérialisaient des mobs sur des nids rasés. À 1 Hz,
	// un Find par groupe résident : gratuit.
	if (Nests)
	{
		TArray<FName> OrphanKeys;
		for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
		{
			if (Pair.Value.Role == EHP_GroupRole::Resident && Nests->IsNestDestroyed(Pair.Key))
			{
				OrphanKeys.Add(Pair.Key);
			}
		}
		for (const FName& Key : OrphanKeys)
		{
			RemoveResidentGroup(Key);
			UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: groupe %s retire — son nid est detruit."),
				*ShortGroupKey(Key));
		}
	}

	// Les cibles suivent la PHASE. Re-tirées au changement — et au premier tick d'une session
	// (LastPhaseSeen = -2) : c'est ce qui fait qu'un retuning de `PopulationByPhase` s'applique
	// aussi aux groupes d'une sauvegarde existante, au lieu d'y rester figé pour toujours.
	if (Nests)
	{
		const int32 Phase = Nests->GetGamePhaseIndex();
		if (Phase != LastPhaseSeen)
		{
			LastPhaseSeen = Phase;
			const FInt32Interval Target = Nests->GetTargetPopulation();
			for (TPair<FName, FHP_CreatureGroup>& Pair : Groups)
			{
				if (Pair.Value.Role == EHP_GroupRole::Resident)
				{
					Pair.Value.TargetCount = FMath::RandRange(Target.Min, FMath::Max(Target.Min, Target.Max));
				}
			}
			UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: cibles re-tirees pour la phase %d (%d-%d par groupe)."),
				Phase, Target.Min, Target.Max);
		}
	}

	int32 Births = 0;
	for (TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		FHP_CreatureGroup& Group = Pair.Value;

		// Seuls les résidents vivent : un assaut est une dépense, pas une pépinière.
		if (Group.Role != EHP_GroupRole::Resident || Group.Mobs.Num() == Group.TargetCount)
		{
			// Un groupe au complet n'amasse pas d'avance : sinon la première perte serait
			// remplacée instantanément par des naissances « en banque ».
			Group.GrowthAccumulator = 0.f;
			continue;
		}

		// Le SOULAGEMENT (#37) freine aussi la repopulation : détruire un nid rend le secteur
		// habitable, un nid voisin « soulagé » ne re-remplit pas la zone au rythme normal. C'est le
		// mariage menace <-> faune promis à l'étape 7 — trois lignes, comme prévu.
		const float ReliefMult = (Nests && Group.Mobs.Num() < Group.TargetCount)
			? Nests->GetReliefMultiplierAt(Group.Position)
			: 1.f;
		Group.GrowthAccumulator += TickPeriod * FMath::Clamp(ReliefMult, 0.f, 1.f);

		if (Group.Mobs.Num() < Group.TargetCount)
		{
			while (Group.GrowthAccumulator >= GroupBirthInterval && Group.Mobs.Num() < Group.TargetCount)
			{
				Group.GrowthAccumulator -= GroupBirthInterval;
				Group.Mobs.Add(MakeMobRecord(Group.SpeciesIndex));
				++Births;
			}
		}
		else
		{
			// Cible abaissée (retuning, changement de phase à la baisse) : le groupe DÉGONFLE au
			// même rythme lent que la repopulation — et uniquement des records NUMÉRIQUES.
			// Retirer le record d'un acteur vivant fabriquerait un fantôme hors registre.
			while (Group.GrowthAccumulator >= GroupBirthInterval && Group.Mobs.Num() > Group.TargetCount)
			{
				Group.GrowthAccumulator -= GroupBirthInterval;
				const int32 NumericIndex = Group.Mobs.FindLastByPredicate(
					[](const FHP_MobRecord& R) { return R.Form == EHP_MobForm::Numeric; });
				if (NumericIndex == INDEX_NONE)
				{
					break; // tout le surplus est instancié : on attend la ré-absorption
				}
				Group.Mobs.RemoveAt(NumericIndex);
				++Births; // le HUD doit bouger aussi à la baisse
			}
		}
	}

	if (Births > 0)
	{
		RefreshHudCache();
	}

	// Les assauts vivent au même rythme que la vie numérique : un tour de timer = une seconde de
	// trajet ou un échange de coups (repris du tourniquet des vagues).
	AssaultTick(TickPeriod);

	if (bSpawnerXRay)
	{
		DrawSpawnerXRay();
	}
}

// --- Assauts (#74, étape 7) --------------------------------------------------

int32 AHP_FaunaDirector::LaunchAssault(FName SourceNestKey, const FVector& Origin,
	const FVector& TargetLocation, int32 Count)
{
	if (!HasAuthority() || Count <= 0)
	{
		return 0;
	}

	// Plafond : le nid ne paie RIEN (même contrat que les vagues) — sinon il se viderait à
	// répétition sans jamais rien envoyer.
	if (GetAssaultGroupCount() >= FMath::Max(MaxActiveAssaults, 1))
	{
		return 0;
	}

	FHP_CreatureGroup Assault;
	Assault.Key = FName(*FString::Printf(TEXT("assault_%llu"), NextAssaultId++));
	Assault.Role = EHP_GroupRole::Assault;
	Assault.AnchorKey = SourceNestKey;
	Assault.Position = Origin;
	Assault.Destination = TargetLocation;
	Assault.TargetCell = FHP_ThreatGrid::LocationToCell(TargetLocation);
	Assault.Speed = AssaultSpeed;
	// Le HUD a besoin du trajet TOTAL pour dire où en est la vague : la distance restante seule ne
	// dit rien (500 m, c'est loin si le nid est à 600, c'est presque arrivé s'il est à 5 km).
	Assault.LaunchDistance = FVector::Dist(Origin, TargetLocation);
	Assault.TargetCount = Count; // informatif — un assaut ne se repeuple jamais

	// LA DÉPENSE EST RÉELLE : les combattants sortent du groupe résident du nid source. On ne
	// réquisitionne que des NUMÉRIQUES — arracher un acteur vivant sous les yeux du joueur se
	// verrait. Complété par des naissances si le nid n'a pas assez sous la main.
	uint8 Species = 0;
	if (FHP_CreatureGroup* Home = Groups.Find(SourceNestKey))
	{
		Species = Home->SpeciesIndex;
		for (int32 Index = Home->Mobs.Num() - 1; Index >= 0 && Assault.Mobs.Num() < Count; --Index)
		{
			if (Home->Mobs[Index].Form != EHP_MobForm::Numeric)
			{
				continue;
			}
			Assault.Mobs.Add(Home->Mobs[Index]);
			Home->Mobs.RemoveAt(Index);
		}
	}
	Assault.SpeciesIndex = Species;
	while (Assault.Mobs.Num() < Count)
	{
		Assault.Mobs.Add(MakeMobRecord(Species));
	}

	// ⚠️ L'INVOKER D'ABORD, LE CHEMIN ENSUITE. Le commentaire d'origine affirmait « le nid est un
	// invoker navmesh » — il ne l'était pas : rien ne l'avait jamais allumé. On le fait maintenant,
	// et AVANT de calculer, pour que la demande de tuiles soit déjà partie. Les tuiles n'arrivent
	// pas dans la même frame ; c'est le recalcul à 0,5 Hz qui récoltera le vrai corridor.
	SetAssaultInvoker(Assault.Key, SourceNestKey);

	// Le corridor d'approche se tente dès le DÉPART : le chemin rendu couvre au moins la sortie du
	// nid — l'assaut part par un chemin praticable au lieu de traverser la géométrie. Échec (nid
	// dans une cellule déchargée, tuiles pas encore générées) = pas grave : la fenêtre
	// d'instanciation recalculera à l'approche, là où ça se voit.
	ComputeApproachPath(Assault);

	// L'alerte part au DÉPART : le temps de trajet EST le temps de réaction du joueur.
	const float TravelSeconds = FVector::Dist(Origin, TargetLocation) / FMath::Max(AssaultSpeed, 1.f);
	UE_LOG(LogHPFauna, Log, TEXT("[HP] ASSAUT : %d creatures parties de %s — arrivee estimee dans %.0f s."),
		Assault.Mobs.Num(), *ShortGroupKey(SourceNestKey), TravelSeconds);

	Groups.Add(Assault.Key, MoveTemp(Assault));
	RefreshHudCache();
	return Count;
}

int32 AHP_FaunaDirector::GetAvailableResidentCount(FName NestKey) const
{
	const FHP_CreatureGroup* Group = Groups.Find(NestKey);
	if (!Group)
	{
		return 0;
	}

	int32 Available = 0;
	for (const FHP_MobRecord& Record : Group->Mobs)
	{
		if (Record.Form == EHP_MobForm::Numeric)
		{
			++Available;
		}
	}
	return Available;
}

int32 AHP_FaunaDirector::GetAssaultGroupCount() const
{
	int32 Count = 0;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		if (Pair.Value.Role == EHP_GroupRole::Assault)
		{
			++Count;
		}
	}
	return Count;
}

void AHP_FaunaDirector::AssaultTick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;

	// Les fins d'assaut retirent des groupes : on décide sur une liste de clés, jamais en itérant
	// la map qu'on modifie.
	TArray<FName> AssaultKeys;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		if (Pair.Value.Role == EHP_GroupRole::Assault)
		{
			AssaultKeys.Add(Pair.Key);
		}
	}

	for (const FName& Key : AssaultKeys)
	{
		FHP_CreatureGroup* GroupPtr = Groups.Find(Key);
		if (!GroupPtr)
		{
			continue;
		}
		FHP_CreatureGroup& Group = *GroupPtr;

		// ANÉANTI (COUNTERED) — la mort retire les records un à un ; plus personne = victoire.
		if (Group.Mobs.Num() == 0)
		{
			UE_LOG(LogHPFauna, Log, TEXT("[HP] Assaut %s aneanti : le joueur (ou ses defenses) a gagne."),
				*ShortGroupKey(Key));
			RecordWaveOutcome(Group, /*bWon=*/true);
			BroadcastAlert((Group.BrokenByAssault > 0)
				? FString::Printf(TEXT("+ ASSAUT REPOUSSE (%d batiment(s) HS a reparer)"), Group.BrokenByAssault)
				: TEXT("+ ASSAUT REPOUSSE"));
			Groups.Remove(Key);
			ScheduleAssaultCooldown();
			RefreshHudCache();
			continue;
		}

		// MATÉRIALISÉ — la position du groupe SUIT ses acteurs (centroïde) : le trajet appartient
		// aux pattes. C'est la fenêtre d'instanciation qui a fait apparaître les créatures, un
		// seul mécanisme là où les vagues avaient trois seuils.
		FVector Centroid = FVector::ZeroVector;
		int32 LiveActors = 0;
		for (const FHP_MobRecord& Record : Group.Mobs)
		{
			if (Record.Form == EHP_MobForm::Numeric)
			{
				continue;
			}
			const TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
			const AFGCreature* Creature = Weak ? Weak->Get() : nullptr;
			if (IsValid(Creature))
			{
				Centroid += Creature->GetActorLocation();
				++LiveActors;
			}
		}
		if (LiveActors > 0)
		{
			Group.Position = Centroid / LiveActors;
			// « Se réorienter » : le corridor repart du troupeau RÉEL toutes les 2 s — un troupeau
			// dévié par le relief ou un combat ne suit plus un chemin calculé d'où il n'est plus.
			if (Now >= Group.NextApproachAttempt)
			{
				ComputeApproachPath(Group);
			}
			// Le troupeau vivant consomme les waypoints du corridor à mesure qu'il les passe :
			// c'est ce qui donne aux boids (SteerTick) leur prochaine cible au sol.
			AdvanceApproachWaypoint(Group);
			if (bAssaultDebugDraw)
			{
				DrawApproachDebug(Group);
			}
			continue; // les acteurs combattent : ni trajet numérique, ni résolution abstraite
		}

		// TRAJET hors champ : le corridor d'approche s'il existe (données posées au sol), la ligne
		// droite de données sinon — dans les cellules déchargées il n'y a ni sol ni navmesh, et
		// personne ne regarde. Le recalcul à 0,5 Hz réoriente le corridor dès qu'un sol chargé
		// passe sous le groupe (ProjectToGround rate à bon compte sinon).
		if (Now >= Group.NextApproachAttempt)
		{
			ComputeApproachPath(Group);
		}
		AdvanceApproachWaypoint(Group);
		if (bAssaultDebugDraw)
		{
			DrawApproachDebug(Group);
		}
		const float Remaining = FVector::Dist(Group.Position, Group.Destination);
		if (Remaining > FMath::Max(AssaultArrivalRadius, 100.f))
		{
			const FVector Target = GetApproachTarget(Group);
			const FVector ToTarget = Target - Group.Position;
			const float TargetDist = FMath::Max(ToTarget.Size(), 1.f);
			const float Step = FMath::Min(FMath::Max(Group.Speed, 1.f) * DeltaSeconds, TargetDist);
			Group.Position += (ToTarget / TargetDist) * Step;
			continue;
		}

		// ARRIVÉ sans témoin : l'assaut a lieu quand même, en nombres — repris des vagues. Le camp
		// des défenses (#57 : « combien cette cellule abat-elle par seconde ? ») se branchera ici.
		int32 Candidates = 0;
		AActor* Target = FindAbstractTarget(Group.TargetCell, Candidates);
		if (!Target)
		{
			// Plus rien à casser : les survivants RENTRENT AU NID — l'assaut n'a pas tué ses
			// créatures, les records retournent au groupe résident d'ancrage s'il existe encore.
			UE_LOG(LogHPFauna, Log, TEXT("[HP] Assaut %s : rien a casser en (%d,%d) — %d survivants rentrent au nid."),
				*ShortGroupKey(Key), Group.TargetCell.X, Group.TargetCell.Y, Group.Mobs.Num());
			// « Rien à casser » alors que la vague est arrivée entière : de son point de vue, elle
			// est passée — c'est une défaite du joueur, même quand elle n'a rien trouvé.
			RecordWaveOutcome(Group, /*bWon=*/false);
			BroadcastAlert((Group.BrokenByAssault > 0)
				? FString::Printf(TEXT("- ASSAUT SUBI : %d batiment(s) hors service"), Group.BrokenByAssault)
				: TEXT("~ l'assaut n'a rien trouve a attaquer"));
			if (FHP_CreatureGroup* Home = Groups.Find(Group.AnchorKey))
			{
				for (FHP_MobRecord& Record : Group.Mobs)
				{
					Record.Form = EHP_MobForm::Numeric;
					Home->Mobs.Add(Record);
				}
			}
			Groups.Remove(Key);
			ScheduleAssaultCooldown();
			RefreshHudCache();
			continue;
		}

		if (UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::FindOrAdd(Target))
		{
			// L'alerte « base attaquee » ne SPAMME pas : une par cellule et par 30 s — le patron
			// d'Age of Empires (une notification par zone tant que la precedente est chaude).
			float& LastAlert = LastCellAlertTime.FindOrAdd(Group.TargetCell, -1000.f);
			if (Now - LastAlert > 30.f)
			{
				LastAlert = Now;
				BroadcastAlert(FString::Printf(TEXT("!! BASE ATTAQUEE — secteur (%d,%d), %d assaillants"),
					Group.TargetCell.X, Group.TargetCell.Y, Group.Mobs.Num()));
				PingLocation(Target->GetActorLocation());
			}

			Group.DamagedTargets.Add(FObjectKey(Target));
			if (Health->ApplyDamage(AbstractDamagePerCreaturePerSecond * Group.Mobs.Num() * DeltaSeconds))
			{
				++Group.BrokenByAssault;
				BroadcastAlert(FString::Printf(TEXT("!! %s HORS SERVICE (secteur %d,%d)"),
					*Target->GetName(), Group.TargetCell.X, Group.TargetCell.Y));
				// Une mise hors service ping TOUJOURS : c'est l'information chère, et elle est rare.
				PingLocation(Target->GetActorLocation());
			}
		}
	}

	SweepAssaultInvokers();
	AutoAssaultTick();
	UpdateWaveBanner();
}

void AHP_FaunaDirector::ScheduleAssaultCooldown()
{
	if (const UWorld* World = GetWorld())
	{
		NextAutoAssaultTime = World->GetTimeSeconds() + FMath::Max(AssaultCooldownSeconds, 0.f);
	}
}

float AHP_FaunaDirector::GetAutoAssaultCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Max(NextAutoAssaultTime - World->GetTimeSeconds(), 0.f) : 0.f;
}

bool AHP_FaunaDirector::IsAssaultPhaseGateOpen() const
{
	const AHP_NestDirector* Nests = AHP_NestDirector::Get(this);
	if (!Nests)
	{
		return true;
	}

	// Phase illisible (-1, gestionnaire pas encore là) : on laisse passer. Bloquer sur une lecture
	// ratée éteindrait le mod en silence, ce qui est exactement le défaut qu'on répare ici.
	const int32 Phase = Nests->GetGamePhaseIndex();
	return Phase < 0 || Phase >= MinGamePhaseForAssaults;
}

void AHP_FaunaDirector::AutoAssaultTick()
{
	// UNE SEULE VAGUE À LA FOIS — mais une vague, c'est plusieurs nids (voir `MaxNestsPerWave`).
	// Tant qu'il reste un groupe d'assaut vivant, la vague n'est pas finie : on ne superpose pas
	// deux vagues, on attend que celle en cours soit résolue.
	if (GetAssaultGroupCount() > 0)
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World || World->GetTimeSeconds() < NextAutoAssaultTime)
	{
		return;
	}

	// L'interrupteur reste `/nest director on|off` : une seule poignée, connue, dans le HUD.
	const AHP_NestDirector* Nests = AHP_NestDirector::Get(this);
	if (!Nests || !Nests->bEnabled)
	{
		return;
	}

	// La phase ouvre le harcèlement (#51) : les nids accumulent avant, ils ne PARTENT qu'après.
	// `/nest gate 0` ouvre le verrou pour la session — c'est le seul moyen de tester CE chemin
	// (l'orchestrateur choisit le nid) sans finir le Space Elevator ; `/nest attack` court-circuite
	// l'orchestrateur et ne prouve donc rien sur lui.
	if (!IsAssaultPhaseGateOpen())
	{
		return;
	}

	// Sélection à l'OPPORTUNITÉ (héritée de l'ancien arbitre) : le score que le nid calcule pour
	// choisir sa cible — empreinte visée / distance. « Le plus fort » ne départage rien quand tous
	// plafonnent ; le mieux PLACÉ, si.
	//
	// ⚠️ ON RETIENT TOUS LES PRÊTS, PAS LE MEILLEUR. Le score est calculé UNE fois par nid et
	// mémorisé : `GetBestTargetScore()` balaye toute la grille de menace, et le rappeler dans un
	// comparateur de tri le ferait tourner O(n log n) fois par vague.
	struct FCandidate
	{
		UHP_NestComponent* Nest = nullptr;
		float Score = 0.f;
		float Strength = 0.f;
	};

	TArray<FCandidate> Candidates;
	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
	{
		UHP_NestComponent* Nest = Weak.Get();
		if (!IsValid(Nest) || Nest->GetStrength() < Nest->AttackThreshold)
		{
			continue;
		}
		const float Score = Nest->GetBestTargetScore();
		if (Score > 0.f)
		{
			Candidates.Add({ Nest, Score, Nest->GetStrength() });
		}
	}

	if (Candidates.Num() == 0)
	{
		// Rien de prêt : on ne re-scanne pas à 1 Hz — GetBestTargetScore interroge la grille de
		// menace pour chaque nid, et les jauges bougent lentement.
		NextAutoAssaultTime = World->GetTimeSeconds() + 5.f;
		return;
	}

	// Opportunité d'abord, jauge en départage : à score égal (deux nids sur la même cellule, cas
	// courant autour d'une base), c'est le plus chargé qui part — il enverra plus de monde.
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		return (A.Score != B.Score) ? (A.Score > B.Score) : (A.Strength > B.Strength);
	});

	// LE SALVO. Le plafond de perf (`MaxActiveAssaults`) borne le plafond de gameplay
	// (`MaxNestsPerWave`) et jamais l'inverse : régler la vague à 6 nids sur une machine qui n'en
	// tient que 4 doit donner 4 groupes, pas un refus silencieux au 5e.
	const int32 Slots = FMath::Max(FMath::Min(MaxNestsPerWave, MaxActiveAssaults), 1);

	int32 NestsLaunched = 0;
	int32 MobsLaunched = 0;
	for (const FCandidate& Candidate : Candidates)
	{
		if (NestsLaunched >= Slots)
		{
			break;
		}
		// Re-validé à chaque tour : un nid peut mourir (destruction, déchargement de cellule) entre
		// la constitution de la liste et son tour de départ.
		if (!IsValid(Candidate.Nest))
		{
			continue;
		}
		const int32 Sent = Candidate.Nest->TryLaunchAssault(/*bForce=*/false);
		if (Sent > 0)
		{
			++NestsLaunched;
			MobsLaunched += Sent;
		}
	}

	if (NestsLaunched > 0)
	{
		LastWaveNestCount = NestsLaunched;
		LastWaveMobCount = MobsLaunched;
		UE_LOG(LogHPFauna, Log,
			TEXT("[HP] Orchestrateur : VAGUE de %d nid(s), %d creatures au total (%d nid(s) prets, %d place(s))."),
			NestsLaunched, MobsLaunched, Candidates.Num(), Slots);
	}
	else
	{
		NextAutoAssaultTime = World->GetTimeSeconds() + 5.f; // plafond ou refus : on retentera
	}
}

void AHP_FaunaDirector::GetRadarContacts(const FVector& Origin, float RadiusCm,
	TArray<FHP_RadarContact>& OutContacts, int32 MaxContacts) const
{
	const float RadiusSquared = RadiusCm * RadiusCm;

	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		const FHP_CreatureGroup& Group = Pair.Value;
		const EHP_ContactKind Kind = (Group.Role == EHP_GroupRole::Assault)
			? EHP_ContactKind::Assault
			: EHP_ContactKind::Fauna;

		// Écarter le groupe entier quand il est loin : son rayon de formation est petit devant les
		// 100 m du radar, donc un seul test suffit pour des dizaines de mobs.
		if (FVector::DistSquared2D(Group.Position, Origin) > FMath::Square(RadiusCm + 5000.f))
		{
			continue;
		}

		for (const FHP_MobRecord& Record : Group.Mobs)
		{
			if (OutContacts.Num() >= MaxContacts)
			{
				return;
			}

			// Un mob numérique n'a pas de position propre : il vit à « groupe + offset ». Un mob
			// instancié, lui, a des pattes — et c'est SA position qui est vraie.
			FVector Location = Group.Position + Record.FormationOffset;
			if (Record.Form != EHP_MobForm::Numeric)
			{
				const TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
				const AFGCreature* Creature = Weak ? Weak->Get() : nullptr;
				if (IsValid(Creature))
				{
					Location = Creature->GetActorLocation();
				}
			}

			if (FVector::DistSquared2D(Location, Origin) <= RadiusSquared)
			{
				OutContacts.Add({ Location, Kind });
			}
		}
	}
}

void AHP_FaunaDirector::RecordWaveOutcome(const FHP_CreatureGroup& Group, bool bWon)
{
	const UWorld* World = GetWorld();

	FHP_WaveOutcome Outcome;
	Outcome.Key = Group.Key;
	Outcome.bWon = bWon;
	Outcome.Broken = Group.BrokenByAssault;
	// Endommagé = touché mais encore debout. Les hors service sont dans le même set : on les
	// retire, sinon un bâtiment cassé serait compté deux fois.
	Outcome.Damaged = FMath::Max(Group.DamagedTargets.Num() - Group.BrokenByAssault, 0);
	Outcome.Time = World ? World->GetTimeSeconds() : 0.f;

	RecentOutcomes.Add(Outcome);
}

void AHP_FaunaDirector::NotifyAssaultBuildingHit(FName GroupKey, AActor* Building, bool bBroke)
{
	FHP_CreatureGroup* Group = Groups.Find(GroupKey);
	if (!Group || Group->Role != EHP_GroupRole::Assault || !IsValid(Building))
	{
		return;
	}

	Group->DamagedTargets.Add(FObjectKey(Building));
	if (bBroke)
	{
		// `ApplyDamage` ne renvoie vrai qu'à la BASCULE : un bâtiment déjà hors service qui
		// reprend des coups ne recompte pas.
		++Group->BrokenByAssault;
	}
}

void AHP_FaunaDirector::UpdateWaveBanner()
{
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;

	TArray<FVector> Players;
	GetPlayerPositions(Players);

	// Ordre STABLE : les cartes ne doivent pas permuter d'un tick à l'autre — l'ordre de parcours
	// d'une TMap ne promet rien, et une carte qui saute de place se relit à zéro.
	TArray<FName> Keys;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		if (Pair.Value.Role == EHP_GroupRole::Assault)
		{
			Keys.Add(Pair.Key);
		}
	}
	Keys.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });

	TArray<FHP_WaveBannerEntry> Entries;
	for (const FName& Key : Keys)
	{
		const FHP_CreatureGroup& Group = Groups[Key];

		int32 LiveActors = 0;
		for (const FHP_MobRecord& Record : Group.Mobs)
		{
			if (Record.Form != EHP_MobForm::Numeric)
			{
				++LiveActors;
			}
		}

		const float ToTarget = FVector::Dist(Group.Position, Group.Destination);
		const bool bArrived = (ToTarget <= AssaultArrivalRadius * 1.5f);

		// La distance affichée est celle qui parle au joueur : l'assaut par rapport à LUI.
		float ToPlayer = ToTarget;
		if (Players.Num() > 0)
		{
			ToPlayer = TNumericLimits<float>::Max();
			for (const FVector& P : Players)
			{
				ToPlayer = FMath::Min(ToPlayer, FVector::Dist(P, Group.Position));
			}
		}

		FHP_WaveBannerEntry Entry;
		Entry.Key = Key;
		Entry.Phase = (LiveActors > 0 || bArrived) ? EHP_WavePhase::Attacking : EHP_WavePhase::Incoming;
		Entry.MobCount = Group.Mobs.Num();
		Entry.DistanceMeters = ToPlayer / 100.f;
		// Le remplissage dit le chemin PARCOURU : la barre se remplit à mesure que la vague
		// approche, elle est pleine quand la vague est sur la base.
		Entry.Progress = (Group.LaunchDistance > 1.f)
			? FMath::Clamp(1.f - ToTarget / Group.LaunchDistance, 0.f, 1.f)
			: 0.f;
		Entry.BuildingsBroken = Group.BrokenByAssault;
		Entry.BuildingsDamaged = FMath::Max(Group.DamagedTargets.Num() - Group.BrokenByAssault, 0);
		Entries.Add(Entry);
	}

	// Les vagues résolues restent sous les vivantes le temps de leur animation, puis s'effacent.
	RecentOutcomes.RemoveAll([Now](const FHP_WaveOutcome& O)
	{
		return Now - O.Time >= FHP_WaveBanner::OutcomeHoldSeconds;
	});
	for (const FHP_WaveOutcome& Outcome : RecentOutcomes)
	{
		FHP_WaveBannerEntry Entry;
		Entry.Key = Outcome.Key;
		Entry.Phase = Outcome.bWon ? EHP_WavePhase::Won : EHP_WavePhase::Lost;
		Entry.BuildingsBroken = Outcome.Broken;
		Entry.BuildingsDamaged = Outcome.Damaged;
		Entries.Add(Entry);
	}

	FHP_WaveBanner::SetEntries(Entries);

	// La section HUD sert le rapport complet (etat, distances a la cible), les cartes la version
	// courte : deux publics, une seule source de verite.
	AssaultHudCache = GetAssaultReport();
}

void AHP_FaunaDirector::PingLocation(const FVector& Location)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Le RPC serveur du jeu, avec la classe d'acteur de ping (mAttentionPingActorClass) que le jeu
	// a déjà configurée — boussole, effets et durée de vie compris. Aucun asset à fournir.
	//
	// ⚠️ La fonction est PRIVATE en C++ : on passe par ProcessEvent, qui — comme la reflection sur
	// les propriétés — adresse les UFUNCTION par leur nom et ignore les droits d'accès. Appelé
	// depuis le serveur, le RPC s'exécute directement. La struct de paramètres reproduit la
	// signature (deux FVector, empaquetés dans l'ordre de déclaration).
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AFGPlayerController* Controller = Cast<AFGPlayerController>(It->Get());
		if (!Controller)
		{
			continue;
		}
		if (UFunction* PingFunction = Controller->FindFunction(TEXT("Server_SpawnAttentionPingActor")))
		{
			struct { FVector PingLocation; FVector PingNormal; } Params{ Location, FVector::UpVector };
			Controller->ProcessEvent(PingFunction, &Params);
		}
	}
}

void AHP_FaunaDirector::BroadcastAlert(const FString& Line)
{
	UE_LOG(LogHPFauna, Log, TEXT("[HP] %s"), *Line);

	if (AFGChatManager* ChatManager = AFGChatManager::Get(const_cast<AHP_FaunaDirector*>(this)))
	{
		FChatMessageStruct Msg;
		Msg.MessageText = FText::FromString(Line);
		Msg.MessageType = EFGChatMessageType::CMT_SystemMessage;
		ChatManager->AddChatMessageToReceived(Msg);
	}
}

AActor* AHP_FaunaDirector::FindAbstractTarget(const FIntPoint& Cell, int32& OutCandidates) const
{
	// Port fidèle du système de vagues : la MÊME règle de ciblage que le siège (#47) — production
	// d'abord, jamais les convoyeurs ni le HUB — pour que l'assaut vécu et l'assaut hors champ
	// visent les mêmes bâtiments. C'est la garantie anti-divergence de #50.
	OutCandidates = 0;

	const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this);
	const FHP_ThreatCell* CellData = Threat ? Threat->GetGrid().Find(Cell) : nullptr;
	if (!CellData)
	{
		return nullptr;
	}

	AActor* Target = nullptr;
	int32 BestPriority = MAX_int32;

	for (const TWeakObjectPtr<AFGBuildable>& Weak : CellData->Buildables)
	{
		AFGBuildable* Building = Weak.Get();
		if (!IsValid(Building))
		{
			continue;
		}
		const int32 Priority = UHP_BuildableAttackComponent::GetTargetPriority(Building);
		if (Priority < 0)
		{
			continue; // jamais attaqué (convoyeurs, tuyaux, HUB)
		}
		if (UHP_BuildingHealthComponent::GetIntegrityOf(Building) <= 0.f)
		{
			continue; // déjà hors service : plus rien à lui prendre
		}

		++OutCandidates;
		// À priorité égale, le premier trouvé : l'assaut s'acharne sur la même machine au lieu
		// d'égratigner toute l'usine — des dégâts répartis seraient invisibles.
		if (Priority < BestPriority)
		{
			BestPriority = Priority;
			Target = Building;
		}
	}

	return Target;
}

int32 AHP_FaunaDirector::DisbandAssaults()
{
	TArray<FName> AssaultKeys;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		if (Pair.Value.Role == EHP_GroupRole::Assault)
		{
			AssaultKeys.Add(Pair.Key);
		}
	}

	for (const FName& Key : AssaultKeys)
	{
		if (FHP_CreatureGroup* Group = Groups.Find(Key))
		{
			for (FHP_MobRecord& Record : Group->Mobs)
			{
				if (Record.Form != EHP_MobForm::Numeric)
				{
					TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
					ReabsorbMob(*Group, Record, Weak ? Weak->Get() : nullptr);
				}
			}
			Groups.Remove(Key);
		}
	}

	if (AssaultKeys.Num() > 0)
	{
		ScheduleAssaultCooldown();
		RefreshHudCache();
	}
	return AssaultKeys.Num();
}

void AHP_FaunaDirector::DrawSpawnerXRay() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Le canal FOREGROUND du line batcher dessine PAR-DESSUS la géométrie : c'est le « à travers
	// les murs » demandé — le spawner d'une grotte SOUS la base se voit depuis la surface, et un
	// spawner flottant se repère d'un coup d'œil. Variante persistante, comme le corridor : la
	// non-persistante est flushée à chaque frame et clignoterait.
	ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::ForegroundPersistent);
	if (!Batcher)
	{
		return;
	}

	// Redessiné à 1 Hz (GrowthTick) : la durée couvre juste le trou entre deux tours.
	const float Duration = 1.1f;
	const FLinearColor Magenta(1.f, 0.f, 1.f);
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		if (Pair.Value.Role != EHP_GroupRole::Resident)
		{
			continue;
		}
		const FVector& Anchor = Pair.Value.Position;

		// Un mât de 40 m, et une croix au pied : le mât se voit de loin, la croix dit le Z exact
		// de l'ancre — c'est elle qui trahit un spawner en l'air ou enterré.
		Batcher->DrawLine(Anchor, Anchor + FVector(0.f, 0.f, 4000.f), Magenta, SDPG_Foreground, 25.f, Duration);
		Batcher->DrawLine(Anchor - FVector(500.f, 0.f, 0.f), Anchor + FVector(500.f, 0.f, 0.f),
			Magenta, SDPG_Foreground, 25.f, Duration);
		Batcher->DrawLine(Anchor - FVector(0.f, 500.f, 0.f), Anchor + FVector(0.f, 500.f, 0.f),
			Magenta, SDPG_Foreground, 25.f, Duration);
	}
}

bool AHP_FaunaDirector::IsAnchorNearBase(const FVector& Anchor) const
{
	const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this);
	if (!Threat)
	{
		return false;
	}

	// La cellule de l'ancre et ses huit voisines : « près » = des bâtiments du joueur à moins de
	// ~100-200 m (cellules de 100 m). `NumBuildables` est un compteur entretenu par la grille de
	// menace — aucun parcours d'acteurs ici. Le test est en 2D, comme la grille : une grotte SOUS
	// la base compte comme « près », et c'est voulu — vanilla étouffe pareil ses spawners sous les
	// usines.
	const FIntPoint Center = FHP_ThreatGrid::LocationToCell(Anchor);
	for (int32 DX = -1; DX <= 1; ++DX)
	{
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			const FHP_ThreatCell* Cell = Threat->GetGrid().Find(Center + FIntPoint(DX, DY));
			if (Cell && !Cell->IsEmpty())
			{
				return true;
			}
		}
	}
	return false;
}

bool AHP_FaunaDirector::RemoveResidentGroup(FName NestKey)
{
	FHP_CreatureGroup* Group = Groups.Find(NestKey);
	if (!Group || Group->Role != EHP_GroupRole::Resident)
	{
		return false;
	}

	// Même démontage que DisbandAssaults : les acteurs vivants sont ré-absorbés (détruits, délégués
	// détachés — le chemin déjà éprouvé), puis le groupe et ses records disparaissent d'un bloc.
	// L'effet immédiat est cohérent avec DestroyNest, qui fait pareil aux créatures vanilla du nid
	// (« ce que le joueur vient de tuer, c'est l'organisation d'un lieu »).
	for (FHP_MobRecord& Record : Group->Mobs)
	{
		if (Record.Form != EHP_MobForm::Numeric)
		{
			TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
			ReabsorbMob(*Group, Record, Weak ? Weak->Get() : nullptr);
		}
	}
	Groups.Remove(NestKey);
	RefreshHudCache();
	return true;
}

// --- Corridor d'approche --------------------------------------------------
//
// LE REFACTOR DES TRAJETS (2026-08-09). Avant : interpolation 3D nid -> cible — au-dessus d'une
// falaise, la position du groupe est EN L'AIR, la matérialisation éparpille les mobs entre plateau
// et contrebas, et les boids visent la cible à vol d'oiseau : des bêtes qui flottent. Après : le
// groupe porte un CORRIDOR, une polyline posée au sol, et tout le monde — trajet abstrait,
// matérialisation, boids — suit ses waypoints. Effet gameplay recherché : l'axe d'approche devient
// stable et lisible (« ils passent par le défilé nord ») — c'est là qu'on pose ses tourelles.

ANavigationData* AHP_FaunaDirector::GetNavDataForSpecies(uint8 SpeciesIndex, const FVector& Near,
	FName* OutAgentName) const
{
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? UNavigationSystemV1::GetCurrent(World) : nullptr;
	if (!NavSys)
	{
		return nullptr;
	}

	// ⚠️ SIX NAVMESH DANS CE JEU, UNE PAR AGENT (Critter, Default, Alpha, Elite, Giraffe, Turtle —
	// voir DefaultEngine.ini). Toute API de navigation appelée sans agent tape dans « Default », et
	// router une araignée là-dessus revient à demander où passe un bipède de 1,44 m. La classe de
	// l'espèce sait à quel agent elle appartient : c'est la seule source valable.
	if (SpeciesTable.IsValidIndex(SpeciesIndex))
	{
		if (const UClass* SpeciesClass = SpeciesTable[SpeciesIndex].LoadSynchronous())
		{
			if (const AFGCreature* SpeciesCDO = SpeciesClass->GetDefaultObject<AFGCreature>())
			{
				FNavAgentProperties AgentProps;
				if (SpeciesCDO->GetAdjustedNavAgentProps(AgentProps, World))
				{
					if (OutAgentName)
					{
						*OutAgentName = SpeciesCDO->GetNavAgentName();
					}
					return NavSys->GetNavDataForProps(AgentProps, Near);
				}
			}
		}
	}

	// Agent illisible : la navmesh par défaut, c'est-à-dire le comportement d'avant. On ne régresse
	// pas, mais l'appelant doit pouvoir le DIRE — d'où `OutAgentName` laissé tel quel.
	return NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate);
}

AFGCreatureSpawner* AHP_FaunaDirector::FindSpawnerForNestKey(FName NestKey) const
{
	if (NestKey.IsNone())
	{
		return nullptr;
	}

	// On remonte le registre des nids plutôt que de garder une table clé→spawner : les nids vont et
	// viennent avec le world partition, et une table à maintenir finirait par mentir. Une centaine
	// d'entrées parcourues une fois par assaut, c'est gratuit.
	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
	{
		const UHP_NestComponent* Nest = Weak.Get();
		if (IsValid(Nest) && AHP_NestDirector::MakeNestKey(Nest->GetOwner()) == NestKey)
		{
			return Nest->GetLinkedSpawner();
		}
	}
	return nullptr;
}

void AHP_FaunaDirector::SetAssaultInvoker(FName AssaultKey, FName SourceNestKey)
{
	// POURQUOI FORCER LA NAVMESH ICI. Le jeu ne génère de navmesh qu'autour d'invokers
	// (`bGenerateNavigationOnlyAroundNavigationInvokers=True`) : un nid dans une grotte que le
	// joueur n'a jamais visitée n'a AUCUNE tuile. Router un assaut depuis ce nid revient alors à
	// demander un chemin sur une carte vide — l'appel échoue, le filet terrain prend la main, et les
	// araignées sortent de la montagne en ligne droite au lieu de suivre le boyau.
	//
	// Coffee Stain a déjà l'outil : `AFGCreatureSpawner::RegisterAsNavigationInvoker` — c'est
    // exactement ce que le jeu fait pour ses propres créatures. On l'allume sur le nid SOURCE, et
	// seulement pendant que son assaut vit (voir `SweepAssaultInvokers`) : générer des tuiles est
	// cher, et le faire pour les ~112 nids connus serait une catastrophe de perf.
	AFGCreatureSpawner* Spawner = FindSpawnerForNestKey(SourceNestKey);
	if (!IsValid(Spawner))
	{
		// ⚠️ ÉCHEC BRUYANT. Un invoker qu'on croit allumé et qui ne l'est pas produit exactement le
		// même symptôme qu'une navmesh absente — et on chercherait la panne du mauvais côté.
		UE_LOG(LogHPFauna, Warning,
			TEXT("[HP] Assaut %s : spawner du nid %s introuvable — AUCUN invoker navmesh allume."),
			*ShortGroupKey(AssaultKey), *ShortGroupKey(SourceNestKey));
		return;
	}

	// ⚠️ ON S'ENREGISTRE NOUS-MÊMES AUPRÈS DU MOTEUR, en plus de la fonction du jeu. Mesuré en jeu
	// le 2026-08-11 : `RegisterAsNavigationInvoker(true)` appelé, DEUX vagues successives du même
	// nid, cinq minutes d'écart — et toujours « AUCUNE tuile generee dans 300 m ». La fonction du
	// jeu est opaque (implémentation dans le binaire, conditions internes inconnues) ; l'API moteur,
	// elle, est un contrat : un acteur, deux rayons, les agents, c'est tout. On garde l'appel du jeu
	// (s'il fait un travail en plus, tant mieux), mais on ne dépend plus de lui.
	//
	// Rayon de génération : le spawn radius du nid + 150 m de sortie — il faut des tuiles au-delà du
	// seuil de la grotte pour que le corridor DÉMARRE dans le bon sens, pas seulement un rond au
	// fond. Tous agents (FNavAgentSelector() = tout coché) : c'est la navmesh de l'ESPÈCE qui doit
	// pousser ici, et le sélecteur par défaut la couvre quelle qu'elle soit.
	Spawner->RegisterAsNavigationInvoker(true);
	if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(GetWorld()))
	{
		const float GenerationRadius = GetSpawnRadiusCm(Spawner, 3000.f) + 15000.f;
		NavSys->RegisterInvoker(*Spawner, GenerationRadius, GenerationRadius + 5000.f,
			FNavAgentSelector(), ENavigationInvokerPriority::High);
	}
	AssaultInvokers.Add(AssaultKey, Spawner);

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Assaut %s : invoker navmesh allume sur %s (jeu + moteur)."),
		*ShortGroupKey(AssaultKey), *Spawner->GetName());
}

void AHP_FaunaDirector::SweepAssaultInvokers()
{
	// UN SEUL POINT DE LIBÉRATION, et il balaie au lieu de se fier aux appelants. Un assaut se
	// termine à quatre endroits différents (anéanti, rien à casser, dissous, groupe disparu) ; une
	// libération posée sur chacun serait oubliée au cinquième. Ici, la règle est vérifiable d'un
	// coup d'oeil : pas de groupe vivant portant cette clé = on rend l'invoker.
	if (AssaultInvokers.Num() == 0)
	{
		return;
	}

	TArray<FName> Released;
	for (const TPair<FName, TWeakObjectPtr<AFGCreatureSpawner>>& Pair : AssaultInvokers)
	{
		const FHP_CreatureGroup* Group = Groups.Find(Pair.Key);
		if (Group && Group->Role == EHP_GroupRole::Assault)
		{
			continue;
		}
		if (AFGCreatureSpawner* Spawner = Pair.Value.Get())
		{
			Spawner->RegisterAsNavigationInvoker(false);
			if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(GetWorld()))
			{
				NavSys->UnregisterInvoker(*Spawner);
			}
		}
		Released.Add(Pair.Key);
	}

	for (const FName& Key : Released)
	{
		AssaultInvokers.Remove(Key);
	}
}

void AHP_FaunaDirector::SnapGroupToPathStart(FHP_CreatureGroup& Group) const
{
	if (!Group.ApproachPath.IsValidIndex(0))
	{
		return;
	}

	// LE RECALAGE EST UN CONFORT, PAS UNE VÉRITÉ. Coller le groupe sur le premier point du corridor
	// évite qu'il glisse à côté de son propre chemin ; mais quand ce point est LOIN, ce n'est plus un
	// recalage, c'est une TÉLÉPORTATION — et c'est ce qui a mis les araignées d'une grotte sur le
	// flanc de montagne au-dessus (2026-08-09/11). La cause précise a été réparée en amont (marge de
	// trace, extent de projection) ; ce garde-fou existe pour que la CLASSE de bug ne puisse pas
	// revenir par une autre porte — une navmesh mal projetée, une cellule qui charge, un waypoint
	// aberrant. Au-delà du seuil, on garde la position réelle du groupe : il rejoindra son corridor
	// en marchant, ce qui est de toute façon ce qu'on veut voir.
	constexpr float MaxSnapCm = 5000.f;

	const float Jump = FVector::Dist(Group.Position, Group.ApproachPath[0]);
	if (Jump <= MaxSnapCm)
	{
		Group.Position = Group.ApproachPath[0];
		return;
	}

	UE_LOG(LogHPFauna, Warning,
		TEXT("[HP] Assaut %s : depart de corridor a %.0f m du groupe — recalage REFUSE (le groupe reste ou il est)."),
		*ShortGroupKey(Group.Key), Jump / 100.f);
}

bool AHP_FaunaDirector::ComputeApproachPath(FHP_CreatureGroup& Group)
{
	UWorld* World = GetWorld();
	if (!World || Group.Role != EHP_GroupRole::Assault)
	{
		return false;
	}

	// « Se réorienter » : le corridor se recalcule toutes les 2 s depuis la position réelle du
	// groupe (demande du 2026-08-09). C'est ce délai que tous les points d'appel respectent.
	const float Now = World->GetTimeSeconds();
	Group.NextApproachAttempt = Now + 2.f;

	// L'état d'avant, pour ne logguer que les CHANGEMENTS : à 0,5 Hz, logguer chaque recalcul
	// noierait le log sous des lignes identiques.
	const bool bHadPath = Group.ApproachPath.Num() > 0;
	const bool bWasNavmesh = Group.bApproachFromNavmesh;

	// Départ posé au sol.
	//
	// ⚠️ MARGE MINUSCULE (2 m) ICI, ET PAS LES 30 m DE LA MATÉRIALISATION. La marge doit couvrir
	// l'écart de sol attendu SOUS LE POINT DEMANDÉ, rien de plus :
	//   - la matérialisation tire ses points dans un disque de formation de 30 m de rayon, où le sol
	//     peut légitimement monter de plusieurs mètres → il lui faut de la marge (30 m) ;
	//   - ici le point est la position du groupe ELLE-MÊME, sans aucun décalage. Le sol est sous ses
	//     pieds. Toute marge au-delà de la pente d'un pas ne sert qu'à une chose : passer AU-DESSUS
	//     du plafond de la grotte et faire tomber la trace sur la montagne — ou pire, la faire
	//     démarrer DANS la roche, où elle ne rend plus rien d'exploitable.
	// 30 m était encore trop : le plafond d'un boyau est bien plus bas que ça.
	bool bGround = false;
	const FVector Start = ProjectToGround(World, Group.Position, bGround, 200.f);
	if (!bGround)
	{
		// Le plus souvent une cellule non chargée — on retentera. Ne PAS retomber sur une marge
		// longue en secours : elle rendrait justement le toit de la grotte.
		return false;
	}

	// L'APPEL NAVMESH — un seul, du point d'entrée vers la cible.
	//
	// ⚠️ LA NAVMESH D'UN AGENT EST GLOBALE ; CE QUI EST LOCAL, CE SONT SES TUILES.
	// `FGCritterNavMesh` est UNE donnée de navigation qui couvre toute la carte — la grotte et la
	// surface sont la même navmesh, et un seul appel suffit à aller de l'une à l'autre. Il n'y a
	// donc RIEN à recoudre entre plusieurs navmesh. Mais avec
	// `bGenerateNavigationOnlyAroundNavigationInvokers=True`, elle n'est PEUPLÉE qu'autour des
	// invokers : un chemin de 500 m est presque toujours PARTIEL, il s'arrête au bord de l'îlot.
	//
	// ⚠️ ET LES CRÉATURES NE SONT PAS DES INVOKERS. Une version de ce commentaire promettait que
	// « les mobs matérialisés font grandir la navmesh » : c'est FAUX — dans tout `Source/FactoryGame`,
	// le seul invoker est `AFGCreatureSpawner`. Le corridor ne s'allonge donc pas tout seul pendant
	// le trajet. Le partage assumé : la navmesh sert la SORTIE du nid (l'îlot qu'on vient d'allumer,
	// le seul endroit où le relief est piégeur — grotte, corniche, boyau), le filet terrain fait le
	// reste à ciel ouvert, où une ligne collée au sol suffit.
	// POURQUOI l'appel navmesh a échoué, quand il échoue. « Pas de navmesh ici » recouvre quatre
	// pannes très différentes — pas de système, espèce sans navmesh, départ hors des tuiles
	// générées, ou tuiles présentes mais aucun chemin vers la cible — et elles ne se réparent pas de
	// la même façon. Sans ce mot, le joueur (et le dev) concluent « le call navmesh n'est pas
	// fait », ce qui est faux : il est fait, et il est refusé.
	const TCHAR* NavFailure = TEXT("pas de systeme de navigation");

	if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
	{
		// ⚠️ IL N'Y A PAS *UNE* NAVMESH DANS CE JEU, IL Y EN A SIX. Coffee Stain déclare six agents
		// de navigation dans DefaultEngine.ini — Critter, Default, Alpha, Elite, Giraffe, Turtle —
		// chacun avec SA classe de données (`FGCritterNavMesh`, `FGDefaultNavMesh`…) et son gabarit
		// (le Critter fait 20 cm de rayon et 70 de haut, le Default 85,5 × 144). Une araignée ne
		// marche donc PAS sur la même navmesh qu'un hog.
		//
		// Or `ProjectPointToNavigation` et `FindPathToLocationSynchronously` sans agent tapent dans
		// la navmesh PAR DÉFAUT. On demandait donc « où peut marcher un bipède de 1,44 m » pour
		// router des araignées de grotte — et la réponse, dans un boyau, est « nulle part ». D'où le
		// `depart hors navmesh` du log, alors que la navmesh des araignées existait à cet endroit.
		//
		// La classe de l'espèce sait à quel agent elle appartient (`mNavAgentName`), et
		// `GetAdjustedNavAgentProps` rend le gabarit ajusté (échelle de la créature comprise). On
		// route donc sur SA navmesh à elle.
		FName AgentName = TEXT("(defaut)");
		ANavigationData* NavData = GetNavDataForSpecies(Group.SpeciesIndex, Start, &AgentName);

		NavFailure = TEXT("aucune navmesh pour l'agent de cette espece");
		if (NavData)
		{
			NavFailure = TEXT("depart hors navmesh (aucune tuile generee a cet endroit)");
			FNavLocation StartNav;

			// ⚠️ EXTENT VERTICAL SERRÉ (10 m), et pas les 200 m d'avant. Une tolérance de 200 m en Z
			// autorise la projection à quitter la grotte pour accrocher la navmesh de la SURFACE —
			// le même saut que la marge de trace, par une autre porte. Le départ est déjà posé au
			// sol : la navmesh, si elle existe ici, est à quelques mètres, pas à deux cents.
			bool bStartOnNav = NavSys->ProjectPointToNavigation(
				Start, StartNav, FVector(3000.f, 3000.f, 1000.f), NavData);

			// ---- LE SECOURS QUI DEMANDE AU JEU AU LIEU DE DEVINER ----------------
			//
			// ON A UNE TRACE AU SOL LÀ OÙ LE JEU, LUI, A UNE RÉPONSE. Un `AFGCreatureSpawner` ne
			// choisit pas où naissent ses créatures avec un raycast : il demande à la navigation un
			// point navigable dans son `mSpawnRadius` (d'où son `WaitingForSpawnLocation`, qui n'a
			// de sens que pour une requête de navigation). Autrement dit, le jeu SAIT déjà où, dans
			// cette grotte, une araignée peut se tenir — et cette réponse est par construction sur
			// la navmesh de l'espèce.
			//
			// On lui pose donc la même question. `GetRandomPointInNavigableRadius` n'exige pas que
			// l'origine soit déjà sur la navmesh — c'est exactement le cas qui nous met en échec —
			// et il cherche dans un RAYON au lieu d'une boîte de 200 m de haut, donc il ne peut pas
			// « remonter à la surface » comme le faisait l'ancienne projection large.
			//
			// Réservé au départ, et seulement tant que le groupe est ENCORE CHEZ LUI : `mSpawnRadius`
			// est une propriété du nid, elle ne veut plus rien dire à mi-chemin. Une fois dehors, la
			// projection serrée ci-dessus suffit — c'est le boyau qui était le problème, pas la
			// plaine.
			if (!bStartOnNav)
			{
				if (AFGCreatureSpawner* Home = FindSpawnerForNestKey(Group.AnchorKey))
				{
					const FVector NestLocation = Home->GetActorLocation();
					const float SpawnRadius = GetSpawnRadiusCm(Home, 3000.f);

					if (FVector::DistSquared(Start, NestLocation) <= FMath::Square(SpawnRadius * 2.f))
					{
						FNavLocation Spot;
						if (NavSys->GetRandomPointInNavigableRadius(NestLocation, SpawnRadius, Spot, NavData)
							// GARDE VERTICALE : un rayon de recherche généreux autour d'un nid de
							// grotte peut encore attraper la navmesh du PLATEAU au-dessus. Le Z du
							// nid fait autorité — au-delà d'un étage, ce n'est pas notre grotte.
							&& FMath::Abs(Spot.Location.Z - NestLocation.Z) <= 2000.f)
						{
							StartNav = Spot;
							bStartOnNav = true;
							UE_LOG(LogHPFauna, Log,
								TEXT("[HP] Assaut %s : depart repris du spawner (point navigable a %.0f m du nid, dZ %+.0f m)."),
								*ShortGroupKey(Group.Key),
								FVector::Dist(Spot.Location, NestLocation) / 100.f,
								(Spot.Location.Z - NestLocation.Z) / 100.f);
						}
					}
				}
			}

			if (bStartOnNav)
			{
				NavFailure = TEXT("navmesh trouvee au depart, mais aucun chemin rendu vers la cible");

				// Chemins PARTIELS explicitement autorisés : la navmesh n'existe que par îlots, un
				// trajet de 500 m n'est presque jamais complet. Un chemin qui sort de la grotte et
				// s'arrête à la sortie vaut infiniment mieux que pas de chemin du tout.
				//
				// ⚠️ ET L'ARRIVÉE NON NAVIGABLE DOIT ÊTRE TOLÉRÉE, SINON « PARTIEL » NE SERT À RIEN.
				// `bRequireNavigableEndLocation` vaut true par défaut dans FPathFindingQueryData, et
				// il court-circuite tout : si la DESTINATION ne se projette pas sur la navmesh, la
				// requête échoue AVANT de chercher, chemins partiels ou pas. Or notre destination —
				// la base du joueur — n'est pour ainsi dire JAMAIS sur la navmesh (aucun invoker
				// là-bas). C'est le « navmesh trouvee au depart, mais aucun chemin rendu » observé
				// en jeu le 2026-08-11 sur les nids de surface : la navmesh du départ était bonne,
				// et on jetait quand même le chemin.
				FPathFindingQuery Query(/*Owner=*/nullptr, *NavData, StartNav.Location, Group.Destination);
				Query.SetAllowPartialPaths(true);
				Query.SetRequireNavigableEndLocation(false);

				const FPathFindingResult Result = NavSys->FindPathSync(Query);
				if (Result.IsSuccessful() && Result.Path.IsValid()
					&& Result.Path->GetPathPoints().Num() >= 2)
				{
					Group.ApproachPath.Reset(Result.Path->GetPathPoints().Num());
					for (const FNavPathPoint& Point : Result.Path->GetPathPoints())
					{
						Group.ApproachPath.Add(Point.Location);
					}
					Group.ApproachIndex = 0;
					Group.bApproachFromNavmesh = true;
					SnapGroupToPathStart(Group);
					if (!bHadPath || !bWasNavmesh)
					{
						UE_LOG(LogHPFauna, Log,
							TEXT("[HP] Assaut %s : corridor navmesh %s sur l'agent %s — %d points, %.0f m."),
							*ShortGroupKey(Group.Key),
							Result.Path->IsPartial() ? TEXT("PARTIEL") : TEXT("complet"),
							*AgentName.ToString(),
							Group.ApproachPath.Num(), Result.Path->GetLength() / 100.f);
					}
					return true;
				}
			}
		}
	}

	// ---- POURQUOI ON A ÉCHOUÉ : LES CHIFFRES, PAS UNE HYPOTHÈSE ----------------
	//
	// « depart hors navmesh » ne dit pas OÙ est la navmesh par rapport à nous, et c'est précisément
	// la question qui départage les deux causes possibles — le départ est trop HAUT (trace partie
	// au-dessus du plafond de la grotte, ou carrément dans la roche), ou il n'y a réellement aucune
	// tuile générée ici. Une seconde projection VOLONTAIREMENT très large répond : si elle trouve la
	// navmesh 30 m plus bas, le départ était dans le plafond ; si elle ne trouve rien à 300 m à la
	// ronde, l'invoker n'a pas produit de tuiles.
	//
	// Elle ne sert QU'AU DIAGNOSTIC — jamais au routage, sinon on réintroduit le saut vers la
	// surface qu'on vient de fermer. Et seulement quand on a déjà échoué, une fois par changement
	// d'état : ce n'est pas une requête payée à 0,5 Hz pour rien.
	if (!bHadPath || bWasNavmesh)
	{
		if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
		{
			// ⚠️ SUR LA NAVMESH DE L'ESPÈCE — la première version du DIAG interrogeait la navmesh
			// par défaut et rendait « AUCUNE » même là où celle des araignées aurait pu exister :
			// un diagnostic qui répond à côté de la question qu'on lui pose.
			ANavigationData* DiagNavData = GetNavDataForSpecies(Group.SpeciesIndex, Start);
			FNavLocation Wide;
			const bool bWideHit = DiagNavData && NavSys->ProjectPointToNavigation(
				Start, Wide, FVector(30000.f, 30000.f, 30000.f), DiagNavData);

			// Les deux états qui décident si des tuiles PEUVENT apparaître : le verrou de build
			// (bInitialBuildingLocked=True dans l'ini du jeu — qui le relâche, et quand ?) et le
			// nombre de générations en cours. « verrou=OUI, taches=0 » = nos invokers ne produiront
			// JAMAIS rien et c'est le verrou qu'il faut attaquer ; « verrou=non, taches>0 » = ça
			// pousse, il faut juste retenter plus longtemps.
			UE_LOG(LogHPFauna, Warning,
				TEXT("[HP] DIAG %s : nid Z=%.0f, depart Z=%.0f (sol %s) | navmesh espece (300 m) : %s | build verrouille=%s, taches=%d"),
				*ShortGroupKey(Group.Key), Group.Position.Z, Start.Z,
				bGround ? TEXT("trouve") : TEXT("ABSENT"),
				bWideHit
					? *FString::Printf(TEXT("Z=%.0f, soit %+.0f m en %s"),
						Wide.Location.Z, (Wide.Location.Z - Start.Z) / 100.f,
						(Wide.Location.Z > Start.Z) ? TEXT("HAUT") : TEXT("BAS"))
					: TEXT("AUCUNE tuile"),
				NavSys->IsNavigationBuildingLocked() ? TEXT("OUI") : TEXT("non"),
				NavSys->GetNumRunningBuildTasks());
		}
	}

	// Échec navmesh. Un chemin navmesh ENCORE EN COURS ne se remplace jamais par le filet : on
	// troquerait un contournement réel contre une ligne bête au premier trou de tuiles croisé.
	if (Group.bApproachFromNavmesh && Group.ApproachPath.IsValidIndex(Group.ApproachIndex))
	{
		return true;
	}

	// Pas de navmesh ici : corridor de SECOURS collé au terrain — la ligne échantillonnée tous les
	// 20 m et posée au sol. Il ne contourne rien, mais il suit le relief : plus de trajet dans les
	// airs. Les points sans sol (cellules pas chargées) sont sautés, le segment enjambe.
	TArray<FVector> GroundPath;
	const float TotalDist = FVector::Dist(Start, Group.Destination);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(TotalDist / 2000.f), 1, 64);
	GroundPath.Add(Start);
	for (int32 Index = 1; Index <= Steps; ++Index)
	{
		const FVector Sample = FMath::Lerp(Start, Group.Destination, static_cast<float>(Index) / Steps);
		bool bSampleGround = false;
		const FVector Grounded = ProjectToGround(World, Sample, bSampleGround);
		if (bSampleGround)
		{
			GroundPath.Add(Grounded);
		}
	}
	if (GroundPath.Num() >= 2)
	{
		Group.ApproachPath = MoveTemp(GroundPath);
		Group.ApproachIndex = 0;
		Group.bApproachFromNavmesh = false;
		SnapGroupToPathStart(Group);
		if (!bHadPath || bWasNavmesh)
		{
			UE_LOG(LogHPFauna, Log,
				TEXT("[HP] Assaut %s : navmesh refusee (%s) — corridor terrain de %d points (filet, retente a 0,5 Hz)."),
				*ShortGroupKey(Group.Key), NavFailure, Group.ApproachPath.Num());
		}
		return true;
	}

	return false;
}

void AHP_FaunaDirector::AdvanceApproachWaypoint(FHP_CreatureGroup& Group) const
{
	// 25 m en 2D : un troupeau « a passé » un waypoint bien avant que son centroïde ne le touche,
	// et le Z d'un centroïde à flanc de pente ne coïncide jamais avec celui du chemin.
	while (Group.ApproachPath.IsValidIndex(Group.ApproachIndex)
		&& FVector::Dist2D(Group.Position, Group.ApproachPath[Group.ApproachIndex]) < 2500.f)
	{
		++Group.ApproachIndex;
	}
}

FVector AHP_FaunaDirector::GetApproachTarget(const FHP_CreatureGroup& Group) const
{
	return Group.ApproachPath.IsValidIndex(Group.ApproachIndex)
		? Group.ApproachPath[Group.ApproachIndex]
		: Group.Destination;
}

void AHP_FaunaDirector::DrawApproachDebug(const FHP_CreatureGroup& Group) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// PAS DrawDebugLine : tout DrawDebugHelpers.h est un no-op en Shipping, et alpakit package en
	// Shipping — piège déjà payé par les tourelles et la grille de menace. Le line batcher est le
	// canal interne de DrawDebug, lui n'est pas conditionné.
	//
	// ⚠️ ET PAS LE BATCHER `World` : celui-là est FLUSHÉ À CHAQUE FRAME par UWorld::Tick, la durée
	// demandée est ignorée — le calque clignotait un dixième de seconde par tour (vécu 2026-08-09).
	// Seule la variante persistante honore une durée de vie ; elle expire ici en 1,1 s, juste de
	// quoi couvrir le trou entre deux tours du timer à 1 Hz.
	ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent);
	if (!Batcher)
	{
		return;
	}

	const float Duration = 1.1f;

	// LA WAVE ET SA CIBLE D'ABORD, corridor ou pas : deux mâts de 200 m plantés dans le ciel,
	// visibles par-dessus le relief — le « où est-elle / où va-t-elle » du calque.
	const FVector SkyMast(0.f, 0.f, 20000.f);
	Batcher->DrawLine(Group.Position, Group.Position + SkyMast,
		FLinearColor(0.f, 1.f, 1.f), SDPG_World, 50.f, Duration); // cyan : la wave
	Batcher->DrawLine(Group.Destination, Group.Destination + SkyMast,
		FLinearColor::Red, SDPG_World, 50.f, Duration); // rouge : sa cible

	if (Group.ApproachPath.Num() == 0)
	{
		return; // pas de corridor (ligne droite hors champ) : les mâts suffisent
	}

	// Le corridor au sol, et un piquet jaune par waypoint — le courant plus haut et plus épais.
	const FLinearColor PathColor = Group.bApproachFromNavmesh
		? FLinearColor::Green
		: FLinearColor(1.f, 0.5f, 0.f); // orange : filet terrain, upgrade navmesh en attente
	const FVector Lift(0.f, 0.f, 100.f);
	for (int32 Index = 0; Index < Group.ApproachPath.Num(); ++Index)
	{
		const FVector& Waypoint = Group.ApproachPath[Index];
		if (Index > 0)
		{
			Batcher->DrawLine(Group.ApproachPath[Index - 1] + Lift, Waypoint + Lift,
				PathColor, SDPG_World, 20.f, Duration);
		}
		const bool bCurrent = (Index == Group.ApproachIndex);
		Batcher->DrawLine(Waypoint, Waypoint + FVector(0.f, 0.f, bCurrent ? 3000.f : 1000.f),
			FLinearColor::Yellow, SDPG_World, bCurrent ? 40.f : 15.f, Duration);
	}
}

TArray<FString> AHP_FaunaDirector::GetAssaultReport() const
{
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("assauts : %d/%d — vitesse %.0f m/s"),
		GetAssaultGroupCount(), MaxActiveAssaults, AssaultSpeed / 100.f));

	// La composition de la vague se lit ICI ou nulle part : « 3 groupes en cours » ne dit pas s'ils
	// sont partis ensemble (un salvo) ou s'il en reste des précédents.
	Lines.Add(FString::Printf(TEXT("vague : %d nid(s) max ensemble — derniere : %d nid(s), %d mobs"),
		MaxNestsPerWave, LastWaveNestCount, LastWaveMobCount));

	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		const FHP_CreatureGroup& Group = Pair.Value;
		if (Group.Role != EHP_GroupRole::Assault)
		{
			continue;
		}

		int32 LiveActors = 0;
		for (const FHP_MobRecord& Record : Group.Mobs)
		{
			if (Record.Form != EHP_MobForm::Numeric)
			{
				++LiveActors;
			}
		}

		const float Remaining = FVector::Dist(Group.Position, Group.Destination);
		const TCHAR* State = (LiveActors > 0)
			? TEXT("AU CONTACT")
			: (Remaining <= AssaultArrivalRadius * 1.5f ? TEXT("SUR CIBLE (abstrait)") : TEXT("en route"));

		// Le verdict du corridor dit ce que l'appel navmesh a donné : nav = vrai chemin, sol =
		// filet terrain (upgrade en attente), ligne droite = rien de calculable (hors champ).
		FString Corridor = TEXT("ligne droite");
		if (Group.ApproachPath.Num() > 0)
		{
			Corridor = FString::Printf(TEXT("%s %d/%d pts"),
				Group.bApproachFromNavmesh ? TEXT("nav") : TEXT("sol"),
				FMath::Min(Group.ApproachIndex + 1, Group.ApproachPath.Num()), Group.ApproachPath.Num());
		}

		Lines.Add(FString::Printf(TEXT("  %s : %d mobs, a %.0f m de la cible — %s — corridor %s"),
			*Pair.Key.ToString(), Group.Mobs.Num(), Remaining / 100.f, State, *Corridor));
	}

	return Lines;
}

FHP_MobRecord AHP_FaunaDirector::MakeMobRecord(uint8 SpeciesIndex)
{
	FHP_MobRecord Record;
	Record.Id = NextMobId++;
	Record.SpeciesIndex = SpeciesIndex;

	// `sqrt` pour une densité uniforme sur le disque — même raison que la spirale du benchmark :
	// sans la racine, tout s'agglutine au centre. Et la séparation n'est pas un luxe : des mobs
	// entassés coûtent le double de mobs étalés une fois instanciés (#70).
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	const float Ring = FMath::Max(FormationRadius, 0.f) * FMath::Sqrt(FMath::FRand());
	Record.FormationOffset = FVector(FMath::Cos(Angle) * Ring, FMath::Sin(Angle) * Ring, 0.f);

	return Record;
}

uint8 AHP_FaunaDirector::ResolveSpeciesIndex(const UClass* CreatureClass)
{
	if (!CreatureClass)
	{
		return 0;
	}

	const FName CacheKey = CreatureClass->GetFName();
	if (const uint8* Cached = SpeciesIndexCache.Find(CacheKey))
	{
		return *Cached;
	}

	// Correspondance exacte d'abord, puis en remontant les parents : une variante inconnue
	// (Blueprint enfant, mise à jour du jeu) se range avec son archétype plutôt que de finir hog.
	uint8 Resolved = 0;
	bool bFound = false;
	for (const UClass* Current = CreatureClass; Current && !bFound; Current = Current->GetSuperClass())
	{
		const FSoftObjectPath CurrentPath(Current);
		for (int32 Index = 0; Index < SpeciesTable.Num(); ++Index)
		{
			if (SpeciesTable[Index].ToSoftObjectPath() == CurrentPath)
			{
				Resolved = static_cast<uint8>(Index);
				bFound = true;
				break;
			}
		}
	}

	if (!bFound)
	{
		// Compté et dit (`/fauna list`) : un repli silencieux ferait passer un trou de la table
		// pour une carte peuplée de hogs.
		++UnknownSpeciesCount;
		UE_LOG(LogHPFauna, Warning, TEXT("[HP] Fauna: espece inconnue de la table : %s (repli sur l'index 0)."),
			*CreatureClass->GetPathName());
	}

	SpeciesIndexCache.Add(CacheKey, Resolved);
	return Resolved;
}

int32 AHP_FaunaDirector::GetTotalMobCount() const
{
	int32 Total = 0;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		Total += Pair.Value.Mobs.Num();
	}
	return Total;
}

void AHP_FaunaDirector::CollectNumericMobs(TArray<FHP_MobLocation>& OutMobs) const
{
	// Reset() et pas Empty() : l'appelant réutilise le même tableau à chaque tick de ciblage.
	OutMobs.Reset();

	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		const FHP_CreatureGroup& Group = Pair.Value;

		for (const FHP_MobRecord& Record : Group.Mobs)
		{
			// Les autres formes ont un acteur, déjà indexé par le parcours du monde. Les rendre ici
			// ferait exister deux fois le même mob dans l'index — et tirer deux fois dessus.
			if (Record.Form != EHP_MobForm::Numeric)
			{
				continue;
			}

			FHP_MobLocation& Out = OutMobs.AddDefaulted_GetRef();
			Out.MobId = Record.Id;
			Out.GroupKey = Pair.Key;
			Out.Location = Group.Position + Record.FormationOffset;
			Out.SpeciesIndex = Record.SpeciesIndex;
		}
	}
}

float AHP_FaunaDirector::GetSpeciesMaxHealth(uint8 SpeciesIndex) const
{
	if (const float* Learned = SpeciesMaxHealth.Find(SpeciesIndex))
	{
		return *Learned;
	}

	return NumericFallbackMaxHealth;
}

AHP_FaunaDirector::ERecordDamage AHP_FaunaDirector::DamageMobRecord(FName GroupKey, uint64 MobId, float Damage)
{
	FHP_CreatureGroup* Group = Groups.Find(GroupKey);
	if (!Group)
	{
		return ERecordDamage::Gone; // groupe dissous entre l'indexation et le tir : la cible n'existe plus.
	}

	const int32 Index = Group->Mobs.IndexOfByPredicate(
		[MobId](const FHP_MobRecord& Record) { return Record.Id == MobId; });
	if (Index == INDEX_NONE)
	{
		return ERecordDamage::Gone;
	}

	FHP_MobRecord& Record = Group->Mobs[Index];

	// Un mob promu en acteur entre l'indexation et le tir n'est plus notre affaire : il prendra de
	// vrais dégâts par le chemin normal. Le blesser ici le tuerait deux fois — et l'appelant doit
	// le RE-VISER en tant qu'acteur, d'où `Gone` et pas `Damaged`.
	if (Record.Form != EHP_MobForm::Numeric)
	{
		return ERecordDamage::Gone;
	}

	if (Damage <= 0.f)
	{
		return ERecordDamage::Damaged; // la cible existe, le tir ne fait rien.
	}

	// Health < 0 = « pleine santé quelle qu'elle soit ». La première blessure fixe la valeur.
	if (Record.Health < 0.f)
	{
		Record.Health = GetSpeciesMaxHealth(Record.SpeciesIndex);
	}

	Record.Health -= Damage;
	if (Record.Health > 0.f)
	{
		return ERecordDamage::Damaged;
	}

	// La perte est un RECORD RETIRÉ, jamais un compteur décrémenté (#72) — même règle que CullMobs.
	Group->Mobs.RemoveAt(Index);
	++NumericKills;
	return ERecordDamage::Killed;
}

int32 AHP_FaunaDirector::CullMobs(int32 Count)
{
	int32 Removed = 0;

	// En tourniquet sur les groupes, un record chacun par tour : retirer N au premier groupe venu
	// viderait un seul nid — on veut voir la repopulation repartir un peu partout.
	while (Removed < Count)
	{
		bool bRemovedThisPass = false;
		for (TPair<FName, FHP_CreatureGroup>& Pair : Groups)
		{
			if (Removed >= Count)
			{
				break;
			}
			TArray<FHP_MobRecord>& Mobs = Pair.Value.Mobs;
			if (Mobs.Num() > 0)
			{
				// La perte est un RECORD RETIRÉ, jamais un compteur décrémenté (#72).
				Mobs.RemoveAt(Mobs.Num() - 1);
				++Removed;
				bRemovedThisPass = true;
			}
		}
		if (!bRemovedThisPass)
		{
			break; // plus rien à retirer nulle part
		}
	}

	if (Removed > 0)
	{
		UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: cull — %d mobs retires, %d restants."),
			Removed, GetTotalMobCount());
		RefreshHudCache();
	}
	return Removed;
}

TArray<FString> AHP_FaunaDirector::GetGroupReport(int32 MaxGroups) const
{
	TArray<FString> Lines;

	Lines.Add(FString::Printf(TEXT("peuplement : %s — %d groupes, %d mobs numeriques"),
		bPopulateGroups ? TEXT("ACTIF") : TEXT("ETEINT (/fauna groups on)"),
		Groups.Num(), GetTotalMobCount()));

	int32 Shown = 0;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		if (Shown >= MaxGroups)
		{
			Lines.Add(FString::Printf(TEXT("  ... et %d autres groupes"), Groups.Num() - Shown));
			break;
		}

		const FHP_CreatureGroup& Group = Pair.Value;

		// Le nom d'objet suffit à identifier le spawner dans un log ; le chemin complet noierait le chat.
		FString ShortKey = Group.Key.ToString();
		int32 DotIndex = INDEX_NONE;
		if (ShortKey.FindLastChar(TEXT('.'), DotIndex))
		{
			ShortKey.MidInline(DotIndex + 1);
		}

		const FString Species = SpeciesTable.IsValidIndex(Group.SpeciesIndex)
			? SpeciesTable[Group.SpeciesIndex].ToSoftObjectPath().GetAssetName()
			: FString::Printf(TEXT("espece %d ?"), Group.SpeciesIndex);

		Lines.Add(FString::Printf(TEXT("  %s : %d/%d %s (%s)"),
			*ShortKey, Group.Mobs.Num(), Group.TargetCount, *Species,
			Group.Role == EHP_GroupRole::Assault ? TEXT("assaut") : TEXT("resident")));
		++Shown;
	}

	return Lines;
}

void AHP_FaunaDirector::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// Aplatir : la TMap ne passe pas la sérialisation par tag, le TArray si. Même geste que
	// `AHP_NestDirector::PreSaveGame`, payé une fois par sauvegarde.
	SavedGroups.Reset(Groups.Num());
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		SavedGroups.Add(Pair.Value);
	}
}

void AHP_FaunaDirector::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// ⚠️ RESTAURATION DE DONNÉES UNIQUEMENT. On est dans `AFGGameMode::InitGameState()`, le monde
	// n'a pas commencé à jouer : aucun timer, aucun spawn, aucune API de gameplay ici — ce piège a
	// déjà fait planter le chargement de toute sauvegarde du mod.
	Groups.Reset();
	for (const FHP_CreatureGroup& Group : SavedGroups)
	{
		if (!Group.Key.IsNone())
		{
			Groups.Add(Group.Key, Group);
		}
	}
}

// --- Fenêtre d'instanciation & formes (#73, #76) -----------------------------

void AHP_FaunaDirector::UpdateTickEnabled()
{
	SetActorTickEnabled(bWindowEnabled || bSteerTestActive);
}

void AHP_FaunaDirector::Tick(float DeltaSeconds)
{
	FHP_ScopedPerfTimer PerfTimer(PerfCounters.TickSec);

	Super::Tick(DeltaSeconds);

	// Ces deux valeurs existent pour /fauna diag : « tick = 0 » et « il tourne mais rien ne
	// bouge » sont deux enquêtes complètement différentes.
	++TickCount;
	if (const UWorld* World = GetWorld())
	{
		LastTickTime = World->GetTimeSeconds();
	}

	if (bWindowEnabled)
	{
		ProcessSpawnQueue();
	}
	SteerTick(DeltaSeconds);
	CorpseSweep();
}

void AHP_FaunaDirector::SetWindowEnabled(bool bEnabled)
{
	if (bWindowEnabled == bEnabled)
	{
		return;
	}

	bWindowEnabled = bEnabled;
	UWorld* World = GetWorld();

	if (bEnabled)
	{
		if (World)
		{
			// 2 Hz pour juger les fenêtres, 1 Hz pour recopier PV/offsets. Les spawns, eux, se
			// font au Tick — c'est la frame qui doit étaler la charge, pas un timer.
			World->GetTimerManager().SetTimer(
				WindowTimerHandle, this, &AHP_FaunaDirector::EvaluateWindows, 0.5f, /*bLoop=*/true);
			World->GetTimerManager().SetTimer(
				SyncTimerHandle, this, &AHP_FaunaDirector::SyncInstancedTick, 1.f, /*bLoop=*/true);
		}
		UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: fenetre ON — budget %.1f ms, instanciation a %.0f m, vanilla a %.0f m."),
			FrameBudgetMs, InstantiateDistance / 100.f, VanillaDistance / 100.f);
	}
	else
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(WindowTimerHandle);
			World->GetTimerManager().ClearTimer(SyncTimerHandle);
		}

		// Extinction PROPRE : tout redevient numérique. Laisser des acteurs sans système derrière
		// eux, c'est fabriquer des orphelins que le jeu supprimera dans notre dos.
		int32 Reabsorbed = 0;
		for (TPair<FName, FHP_CreatureGroup>& Pair : Groups)
		{
			for (FHP_MobRecord& Record : Pair.Value.Mobs)
			{
				if (Record.Form == EHP_MobForm::Numeric)
				{
					continue;
				}
				TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
				ReabsorbMob(Pair.Value, Record, Weak ? Weak->Get() : nullptr);
				++Reabsorbed;
			}
			Pair.Value.bInWindow = false;
			Pair.Value.OutOfWindowSince = -1.f;
		}
		PendingSpawns.Reset();
		PendingIds.Reset();

		UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: fenetre OFF — %d mobs re-absorbes."), Reabsorbed);
	}

	UpdateTickEnabled();
	RefreshHudCache();
}

void AHP_FaunaDirector::GetPlayerPositions(TArray<FVector>& OutPositions) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (Pawn)
		{
			OutPositions.Add(Pawn->GetActorLocation());
		}
	}
}

void AHP_FaunaDirector::EvaluateWindows()
{
	FHP_ScopedPerfTimer PerfTimer(PerfCounters.WindowSec);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TArray<FVector> Players;
	GetPlayerPositions(Players);
	if (Players.Num() == 0)
	{
		return; // personne pour regarder = aucune fenêtre, et ce n'est pas une erreur
	}

	const float Now = World->GetTimeSeconds();

	const auto MinDistTo = [&Players](const FVector& Location)
	{
		float BestSq = TNumericLimits<float>::Max();
		for (const FVector& P : Players)
		{
			BestSq = FMath::Min(BestSq, FVector::DistSquared(P, Location));
		}
		return FMath::Sqrt(BestSq);
	};

	// Le coût déjà engagé : les formes vivantes plus ce qui attend en file.
	float CostMs = GetEstimatedCostMs();
	for (const FPendingSpawn& Pending : PendingSpawns)
	{
		CostMs += GetFormCostMs(Pending.Form);
	}

	// --- 1. Fenêtres : entrée, hystérésis, ré-absorption après délai.
	struct FWindowedGroup
	{
		FHP_CreatureGroup* Group = nullptr;
		float Dist = 0.f;
	};
	TArray<FWindowedGroup> InWindow;

	for (TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		FHP_CreatureGroup& Group = Pair.Value;
		const float Dist = MinDistTo(Group.Position);

		// Un assaut se VOIT venir de bien plus loin qu'un troupeau ne se materialise : les
		// distances dependent du ROLE (decision 2026-08-08 — visible a 500 m, combat a 50 m).
		const bool bIsAssault = (Group.Role == EHP_GroupRole::Assault);
		const float EnterDistance = bIsAssault ? AssaultInstantiateDistance : InstantiateDistance;
		const float ExitDistance = EnterDistance * FMath::Max(HysteresisFactor, 1.f);

		if (!Group.bInWindow)
		{
			if (Dist < EnterDistance)
			{
				Group.bInWindow = true;
				Group.OutOfWindowSince = -1.f;
				// Rare (une fois par approche) : le log raconte ainsi tout le cycle de vie d'une
				// fenêtre, et « pas de respawn » devient lisible d'un grep.
				UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: groupe %s ENTRE dans la fenetre (%.0f m, %d mobs)."),
					*ShortGroupKey(Group.Key), Dist / 100.f, Group.Mobs.Num());
			}
		}
		else if (Dist > ExitDistance)
		{
			if (Group.OutOfWindowSince < 0.f)
			{
				Group.OutOfWindowSince = Now;
			}
			if (Now - Group.OutOfWindowSince >= FMath::Max(DeinstantiateDelay, 0.f))
			{
				// La ré-absorption n'est PAS une optimisation : sans elle, le timer d'orphelin du
				// jeu ferait fondre la population (observé, 1500 -> 1140 tout seuls).
				int32 Reabsorbed = 0;
				for (FHP_MobRecord& Record : Group.Mobs)
				{
					if (Record.Form == EHP_MobForm::Numeric)
					{
						continue;
					}
					CostMs -= GetFormCostMs(Record.Form);
					TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
					ReabsorbMob(Group, Record, Weak ? Weak->Get() : nullptr);
					++Reabsorbed;
				}
				Group.bInWindow = false;
				Group.OutOfWindowSince = -1.f;
				UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: groupe %s SORT de la fenetre (%.0f m) — %d re-absorbes."),
					*ShortGroupKey(Group.Key), Dist / 100.f, Reabsorbed);
			}
		}
		else
		{
			Group.OutOfWindowSince = -1.f; // revenu dans la fenêtre avant l'échéance
		}

		if (Group.bInWindow)
		{
			InWindow.Add({ &Group, Dist });
		}
	}

	// --- 2. Priorité : les assauts d'abord, puis du plus proche au plus loin.
	InWindow.Sort([](const FWindowedGroup& A, const FWindowedGroup& B)
	{
		if (A.Group->Role != B.Group->Role)
		{
			return A.Group->Role == EHP_GroupRole::Assault;
		}
		return A.Dist < B.Dist;
	});

	for (const FWindowedGroup& Windowed : InWindow)
	{
		FHP_CreatureGroup& Group = *Windowed.Group;
		const float GroupVanillaDistance = (Group.Role == EHP_GroupRole::Assault)
			? AssaultVanillaDistance
			: VanillaDistance;

		// 2a. Bascules de forme des acteurs VIVANTS, par mob, avec une marge anti-clignotement.
		for (FHP_MobRecord& Record : Group.Mobs)
		{
			if (Record.Form == EHP_MobForm::Numeric)
			{
				continue;
			}
			TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
			AFGCreature* Creature = Weak ? Weak->Get() : nullptr;
			if (!IsValid(Creature))
			{
				continue; // SyncInstancedTick fera le ménage
			}

			float MobDist = MinDistTo(Creature->GetActorLocation());
			// Un assaillant passe en combat près du JOUEUR ou près de sa CIBLE : une base attaquée
			// pendant que le joueur regarde à 100 m doit brûler quand même.
			if (Group.Role == EHP_GroupRole::Assault)
			{
				MobDist = FMath::Min(MobDist, FVector::Dist(Creature->GetActorLocation(), Group.Destination));
			}

			// Les paliers : < VanillaDistance = possédé qui combat ; au-delà = Visual en boids.
			// La marge ×1,2 vaut pour la rétrogradation seulement — l'anti-clignotement par mob.
			// `Instantiated` (forme historique) converge naturellement vers l'un des deux.
			EHP_MobForm Wanted;
			if (Record.Form == EHP_MobForm::Vanilla)
			{
				Wanted = (MobDist > GroupVanillaDistance * 1.2f) ? EHP_MobForm::Visual : EHP_MobForm::Vanilla;
			}
			else
			{
				Wanted = (MobDist < GroupVanillaDistance) ? EHP_MobForm::Vanilla : EHP_MobForm::Visual;
			}

			if (Wanted == Record.Form)
			{
				continue;
			}

			const float DeltaCost = GetFormCostMs(Wanted) - GetFormCostMs(Record.Form);
			if (DeltaCost > 0.f && CostMs + DeltaCost > FrameBudgetMs)
			{
				continue; // l'enveloppe est pleine : il reste dans sa forme, et c'est la dégradation voulue
			}

			CostMs += DeltaCost;
			ApplyFormToActor(Group, Creature, Wanted);
			Record.Form = Wanted;
		}

		// 2a'. Corridor d'un assaut : le recalcul vit à 0,5 Hz dans AssaultTick, ce point d'appel
		// (même throttle, via NextApproachAttempt) couvre juste l'ouverture de fenêtre entre deux
		// tours. Et PAS DE CORRIDOR = PAS DE PROMOTIONS : matérialiser sans lui, c'est l'ancien
		// spawn éparpillé en l'air au-dessus d'une falaise. Exception près de la cible : là où il
		// y a des bâtiments le sol est chargé, et le combat n'attend pas un chemin. Les acteurs
		// déjà vivants (2a), eux, restent gérés quoi qu'il arrive.
		if (Group.Role == EHP_GroupRole::Assault)
		{
			if (Now >= Group.NextApproachAttempt)
			{
				ComputeApproachPath(Group);
			}
			const bool bNearDest =
				FVector::Dist(Group.Position, Group.Destination) <= AssaultArrivalRadius * 1.5f;
			if (Group.ApproachPath.Num() == 0 && !bNearDest)
			{
				continue;
			}
		}

		// 2a''. LA RÈGLE VANILLA « PRÈS D'UNE BASE » (2026-08-09) : un groupe résident ancré dans
		// un secteur bâti ne matérialise plus — le jeu étouffe pareil ses spawners près des usines,
		// c'est pour ça qu'on ne voit jamais de faune y réapparaître. La pression sur les bases
		// revient par les ASSAUTS, pas par des stingers qui popent sur le toit. Le groupe reste
		// vivant en NUMÉRIQUE : démonter la base rend la région à sa faune. Les acteurs déjà
		// vivants (2a), eux, restent gérés — /fauna kill les efface désormais pour de bon.
		if (Group.Role == EHP_GroupRole::Resident && IsAnchorNearBase(Group.Position))
		{
			continue;
		}

		// 2b. Promotions de mobs numériques : les plus proches du joueur d'abord.
		struct FNumericCandidate
		{
			FHP_MobRecord* Record = nullptr;
			float Dist = 0.f;
		};
		TArray<FNumericCandidate> Candidates;
		for (FHP_MobRecord& Record : Group.Mobs)
		{
			if (Record.Form != EHP_MobForm::Numeric || PendingIds.Contains(Record.Id))
			{
				continue;
			}
			float CandidateDist = MinDistTo(Group.Position + Record.FormationOffset);
			if (Group.Role == EHP_GroupRole::Assault)
			{
				CandidateDist = FMath::Min(CandidateDist,
					FVector::Dist(Group.Position + Record.FormationOffset, Group.Destination));
			}
			Candidates.Add({ &Record, CandidateDist });
		}
		Candidates.Sort([](const FNumericCandidate& A, const FNumericCandidate& B)
		{
			return A.Dist < B.Dist;
		});

		for (const FNumericCandidate& Candidate : Candidates)
		{
			EHP_MobForm Wanted = (Candidate.Dist < GroupVanillaDistance)
				? EHP_MobForm::Vanilla
				: EHP_MobForm::Visual;

			// Si un combattant ne rentre plus dans l'enveloppe, on essaie la forme dessinée :
			// c'est ça, « dégrader proprement » — une horde proche devient chair avant de devenir
			// invisible.
			float Cost = GetFormCostMs(Wanted);
			if (CostMs + Cost > FrameBudgetMs && Wanted == EHP_MobForm::Vanilla)
			{
				Wanted = EHP_MobForm::Visual;
				Cost = VisualCostMs;
			}
			if (CostMs + Cost > FrameBudgetMs)
			{
				break; // même un Visual ne rentre plus : l'enveloppe a parlé
			}

			PendingSpawns.Add({ Group.Key, Candidate.Record->Id, Wanted });
			PendingIds.Add(Candidate.Record->Id);
			CostMs += Cost;
		}
	}
}

void AHP_FaunaDirector::ProcessSpawnQueue()
{
	FHP_ScopedPerfTimer PerfTimer(PerfCounters.SpawnQueueSec);

	int32 Budget = FMath::Max(SpawnsPerFrame, 1);
	while (Budget > 0 && PendingSpawns.Num() > 0)
	{
		const FPendingSpawn Pending = PendingSpawns[0];
		PendingSpawns.RemoveAt(0);
		PendingIds.Remove(Pending.MobId);

		FHP_CreatureGroup* Group = Groups.Find(Pending.GroupKey);
		if (!Group || !Group->bInWindow)
		{
			continue; // la fenêtre s'est refermée entre la décision et l'exécution : on jette
		}
		FHP_MobRecord* Record = Group->Mobs.FindByPredicate(
			[&Pending](const FHP_MobRecord& R) { return R.Id == Pending.MobId; });
		if (!Record || Record->Form != EHP_MobForm::Numeric)
		{
			continue;
		}

		// Un spawn TENTÉ consomme le budget, réussi ou non. Un échec n'est pas gratuit : il a payé
		// sa projection navmesh — et quand TOUT échoue (zéro acteur = zéro invoker = zéro tuile de
		// navmesh), l'ancienne règle « seul un succès compte » faisait vider la file entière à
		// chaque frame, en pure perte, pendant qu'EvaluateWindows la re-remplissait à 2 Hz.
		// Suspect des 210 ms/s de dirtick du banc du 2026-08-12 (bench_20260812-132755.csv,
		// vague 3). Seules les entrées PÉRIMÉES (fenêtre refermée, record disparu ou promu),
		// tranchées par une lecture de table sans navmesh, restent gratuites — voir les
		// `continue` ci-dessus.
		SpawnMobActor(*Group, *Record, Pending.Form);
		--Budget;
	}
}

AFGCreature* AHP_FaunaDirector::SpawnMobActor(FHP_CreatureGroup& Group, FHP_MobRecord& Record, EHP_MobForm Form)
{
	UWorld* World = GetWorld();
	if (!World || !SpeciesTable.IsValidIndex(Record.SpeciesIndex))
	{
		return nullptr;
	}

	// `LoadSynchronous` hors constructeur est légal (c'est `ConstructorHelpers` qui ne l'est pas),
	// et en pratique la classe est déjà en mémoire : le monde autour du joueur charge les mêmes
	// créatures que nous.
	UClass* SpeciesClass = SpeciesTable[Record.SpeciesIndex].LoadSynchronous();
	if (!SpeciesClass)
	{
		++SpawnFailClass;
		UE_LOG(LogHPFauna, Warning, TEXT("[HP] Fauna: classe d'espece %d introuvable (%s)."),
			Record.SpeciesIndex, *SpeciesTable[Record.SpeciesIndex].ToString());
		return nullptr;
	}

	const FVector Desired = Group.Position + Record.FormationOffset;

	// ---- OÙ UNE CRÉATURE A LE DROIT DE NAÎTRE : LA NAVMESH LE SAIT, LA TRACE NON ----
	//
	// C'est la règle du spawner vanilla : il ne pose pas ses créatures avec un raycast, il demande à
	// la navigation un point navigable. Un point de navmesh est praticable POUR CETTE ESPÈCE par
	// construction — donc jamais dans la roche, jamais sur une corniche inatteignable, jamais sur le
	// toit de la grotte. La trace au sol, elle, ne sait que « il y a du solide sous ce point ».
	//
	// On garde le décalage de formation comme SOUHAIT et on le recale sur la navmesh la plus proche
	// (extent serré : on veut le corriger de quelques mètres, pas le téléporter d'un étage).
	FVector GroundLocation = FVector::ZeroVector;
	bool bPlaced = false;

	if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
	{
		if (ANavigationData* NavData = GetNavDataForSpecies(Group.SpeciesIndex, Desired))
		{
			FNavLocation NavSpot;
			if (NavSys->ProjectPointToNavigation(Desired, NavSpot, FVector(1500.f, 1500.f, 1000.f), NavData))
			{
				GroundLocation = NavSpot.Location + FVector(0.f, 0.f, 20.f);
				bPlaced = true;
			}
		}
	}

	// REPLI : pas de tuile ici (le cas courant en pleine nature, où le jeu n'a rien généré). La
	// trace au sol reprend la main.
	//
	// ⚠️ MARGE COURTE (30 m) ET PAS LES 200 m PAR DÉFAUT : le Z de l'ancre fait autorité. Le tirage
	// de formation est un disque 2D au Z du groupe ; avec la grande marge, la trace partait
	// au-dessus de la SURFACE et un groupe de grotte faisait naître ses araignées sur le toit de la
	// base, 100 m au-dessus de son spawner (vécu 2026-08-09). 30 m et pas moins : le disque fait
	// 30 m de rayon, le sol peut légitimement monter d'autant sur son bord.
	if (!bPlaced)
	{
		bool bFoundGround = false;
		GroundLocation = ProjectToGround(World, Desired, bFoundGround, 3000.f);
		if (!bFoundGround)
		{
			// Le plus souvent une cellule non chargée : on n'insiste pas, l'évaluation suivante
			// retentera. Spawner sans sol, c'est naître en l'air ou dans la roche.
			++SpawnFailNoGround;
			return nullptr;
		}
	}

	const FTransform SpawnTransform(FRotator::ZeroRotator, GroundLocation);

	// SPAWN NU : ni Owner ni OverrideLevel — c'est ce qui place l'acteur dans le PersistentLevel
	// et le fait survivre au world partition. Donner le nid comme Owner, le réflexe naturel, le
	// ferait naître dans la cellule du nid et mourir avec elle.
	AFGCreature* Creature = World->SpawnActorDeferred<AFGCreature>(
		SpeciesClass, SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Creature)
	{
		return nullptr;
	}

	// ⚠️ ENTRE le spawn différé et FinishSpawning, ou c'est trop tard : le controller — 87 % du
	// coût mesuré — se crée au BeginPlay.
	Creature->AutoPossessAI = EAutoPossessAI::Disabled;
	Creature->FinishSpawning(SpawnTransform);

	// L'étiquette qui relie l'acteur à son record — et la mémoire du réglage d'animation d'usine,
	// que la forme Visual va écraser.
	UHP_MobComponent* Tag = NewObject<UHP_MobComponent>(Creature);
	Tag->MobId = Record.Id;
	Tag->GroupKey = Group.Key;
	if (const USkeletalMeshComponent* Mesh = Creature->GetMesh())
	{
		Tag->OriginalAnimTickOption = Mesh->VisibilityBasedAnimTickOption;
	}
	Tag->RegisterComponent();

	// Les trois verrous du mouvement sans controller — voir EnableUnpossessedMovement.
	EnableUnpossessedMovement(Creature);

	// Le timer d'orphelin supprimerait cette créature « sans spawner » en quelques dizaines de
	// secondes (observé : 1500 -> 1140 tout seuls). Désarmé par reflection — voir ClearOrphanTimer
	// pour le crash qui interdit la fonction du jeu. Le SyncTick le répète en ceinture, et
	// ExternallyDestroyedCount dira la vérité.
	ClearOrphanTimer(Creature);

	// PV du record. Sentinelle négative = jamais blessé : on ne touche pas aux PV d'usine — on ne
	// connaît pas le max d'une espèce sans sa classe, et écrire 100 amputerait un alpha à 250.
	if (Record.Health >= 0.f)
	{
		if (UFGHealthComponent* Health = Creature->GetHealthComponent())
		{
			// `mCurrentHealth` est protected : même mur, même parade que `mNumberOfCreatures`.
			static FFloatProperty* HealthProperty = nullptr;
			static bool bHealthResolved = false;
			if (!bHealthResolved)
			{
				bHealthResolved = true;
				HealthProperty = FindFProperty<FFloatProperty>(
					UFGHealthComponent::StaticClass(), TEXT("mCurrentHealth"));
			}
			if (HealthProperty)
			{
				HealthProperty->SetPropertyValue_InContainer(
					Health, FMath::Min(Record.Health, Health->GetMaxHealth()));
			}
		}
	}

	// La mort retire le record (la promotion du suivant suit à la prochaine évaluation) ; une
	// destruction qu'on n'a pas décidée rend le mob au numérique SANS le tuer.
	if (UFGHealthComponent* Health = Creature->GetHealthComponent())
	{
		Health->DeathDelegate.AddDynamic(this, &AHP_FaunaDirector::OnInstancedMobDied);
	}
	Creature->OnDestroyed.AddDynamic(this, &AHP_FaunaDirector::OnInstancedMobDestroyed);

	ApplyFormToActor(Group, Creature, Form);
	Record.Form = Form;
	InstancedMobs.Add(Record.Id, Creature);
	++SpawnedTotal;

	return Creature;
}

void AHP_FaunaDirector::ApplyFormToActor(const FHP_CreatureGroup& Group, AFGCreature* Creature, EHP_MobForm Form)
{
	if (!IsValid(Creature))
	{
		return;
	}

	// Les leviers de #83 s'appliquent aussi aux mobs qui viennent de naître, sinon chaque vague
	// remettrait la bousculade — et le composant de mouvement — en place derrière nous.
	ApplyInterMobCollision(Creature);
	ApplyMovementComponentForForm(Creature, Form);

	// --- L'animation : coupée en Visual, d'usine autrement.
	if (USkeletalMeshComponent* Mesh = Creature->GetMesh())
	{
		if (Form == EHP_MobForm::Visual && !bVisualAnimation)
		{
			// On retire l'ANIMATION, pas le rendu : le mesh reste dessiné, et c'est quasi gratuit
			// (#70). Les trois drapeaux ensemble, sinon le rendu réveille la pose par un autre chemin.
			Mesh->bNoSkeletonUpdate = true;
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			Mesh->SetComponentTickEnabled(false);
		}
		else if (Form == EHP_MobForm::Visual)
		{
			// L'animation RENDUE, mais seulement pour ce qui est à l'écran : un mob dans le dos du
			// joueur ne coûte toujours rien. C'est la moitié du gain de #70 qu'on garde.
			Mesh->bNoSkeletonUpdate = false;
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			Mesh->SetComponentTickEnabled(true);
		}
		else
		{
			const UHP_MobComponent* Tag = Creature->FindComponentByClass<UHP_MobComponent>();
			Mesh->bNoSkeletonUpdate = false;
			Mesh->VisibilityBasedAnimTickOption = Tag
				? Tag->OriginalAnimTickOption
				: EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Mesh->SetComponentTickEnabled(true);
		}
	}

	// --- Le cerveau : le GROUPE décide de ce qu'est la forme Vanilla.
	// Un RÉSIDENT est possédé par l'IA du jeu (aggro, attaques — le comportement vanilla).
	// Un ASSAILLANT reçoit le composant de SIÈGE : il cible les BÂTIMENTS, l'un après l'autre,
	// coupe lui-même le behavior tree qui viserait le joueur, et assure son propre controller.
	if (Form == EHP_MobForm::Vanilla)
	{
		if (Group.Role == EHP_GroupRole::Assault)
		{
			if (!Creature->FindComponentByClass<UHP_BuildableAttackComponent>())
			{
				UHP_HogLikeBuildableAttackComponent* Siege = NewObject<UHP_HogLikeBuildableAttackComponent>(Creature);
				// La destination du groupe est le repli du composant quand plus rien n'est
				// attaquable ; à poser AVANT RegisterComponent (contrat du composant).
				Siege->SetMarchTarget(Group.Destination);
				Siege->RegisterComponent();
			}
		}
		else
		{
			// Réveil, pas renaissance : le controller de cette créature n'a jamais été détruit.
			// Plus rien à rattacher, donc plus de fenêtre où une action pointe un mort.
			WakeController(Creature);
		}
	}
	else
	{
		// Rétrogradation : le cerveau rend les clés, quel qu'il soit. Le composant de siège
		// d'abord (c'est lui qui tient le controller d'un assaillant), puis le controller
		// lui-même — un AIController orphelin continuerait de payer perception et behavior tree.
		if (UHP_BuildableAttackComponent* Siege = Creature->FindComponentByClass<UHP_BuildableAttackComponent>())
		{
			Siege->DestroyComponent();
		}

		// ⚠️ ON NE DÉTRUIT PLUS LE CONTROLLER. Il reste attaché et endormi — voir la règle en tête
		// de `AHP_FaunaDirector`. Le détruire ici laissait les `UFGAction` de la créature pointer
		// un controller mort, et le behavior tree finissait par en exécuter une (crash du
		// 2026-08-08, ~1 600 avertissements avant la chute).
		SleepController(Creature);

		// Le pawn reste possédé, donc le mouvement fonctionne normalement. On repose quand même
		// les trois verrous : ils sont inoffensifs, et ils couvrent le cas d'une créature qui
		// n'aurait jamais eu de controller.
		EnableUnpossessedMovement(Creature);
	}
}

void AHP_FaunaDirector::SleepController(AFGCreature* Creature)
{
	AController* Controller = IsValid(Creature) ? Creature->GetController() : nullptr;
	AAIController* AIController = Cast<AAIController>(Controller);
	if (!AIController)
	{
		return;
	}

	// On ARRÊTE la logique, on ne la détruit pas. Un cerveau détruit obligerait à recréer un
	// controller entier pour rendre la créature au jeu — et c'est cette recréation qui laissait
	// les actions pointer un controller mort.
	if (UBrainComponent* Brain = AIController->GetBrainComponent())
	{
		Brain->StopLogic(TEXT("HP_Sleep"));
	}

	// La perception est l'autre moitié du coût d'un controller au repos : sans elle, un controller
	// endormi ne fait rien du tout.
	if (UAIPerceptionComponent* Perception = AIController->GetPerceptionComponent())
	{
		Perception->SetComponentTickEnabled(false);
	}
}

void AHP_FaunaDirector::WakeController(AFGCreature* Creature)
{
	if (!IsValid(Creature))
	{
		return;
	}

	AAIController* AIController = Cast<AAIController>(Creature->GetController());
	if (!AIController)
	{
		// Première possession seulement. C'est le SEUL SpawnDefaultController autorisé du mod :
		// partout ailleurs, un controller existe déjà et il suffit de le réveiller.
		Creature->SpawnDefaultController();
		AIController = Cast<AAIController>(Creature->GetController());
		if (!AIController)
		{
			return;
		}

		// Actions rattachées une fois, à la naissance du controller — jamais après, puisqu'il ne
		// changera plus.
		UHP_BuildableAttackComponent::ReinitializeCreatureActions(Creature, AIController);
		return;
	}

	if (UAIPerceptionComponent* Perception = AIController->GetPerceptionComponent())
	{
		Perception->SetComponentTickEnabled(true);
	}
	if (UBrainComponent* Brain = AIController->GetBrainComponent())
	{
		Brain->RestartLogic();
	}
}

void AHP_FaunaDirector::CancelAllActions(AFGCreature* Creature)
{
	if (!IsValid(Creature))
	{
		return;
	}

	for (UFGAction* Action : Creature->GetAllCreatureActions())
	{
		if (Action && Action->IsActionExecuting())
		{
			Action->CancelAction();
		}
	}
}

void AHP_FaunaDirector::ReabsorbMob(FHP_CreatureGroup& Group, FHP_MobRecord& Record, AFGCreature* Creature)
{
	if (IsValid(Creature))
	{
		// Le record est déjà à jour au fil de l'eau (SyncInstancedTick) : il ne reste que l'état
		// de l'instant. Rien à photographier, rien à reconstruire.
		//
		// ⚠️ L'offset est une donnée de FORMATION, donc 2D : le Z vient du trace au respawn. Garder
		// le Z d'un acteur qui est tombé (sol déchargé sous ses pieds) enterrerait le point de
		// respawn sous le terrain, et le trace ne trouverait plus jamais de sol.
		FVector Offset = Creature->GetActorLocation() - Group.Position;
		Offset.Z = 0.f;
		Record.FormationOffset = Offset;
		if (const UFGHealthComponent* Health = Creature->GetHealthComponent())
		{
			Record.Health = Health->GetCurrentHealth();

			// On profite d'avoir l'acteur sous la main pour apprendre les PV max de l'espèce (#110) :
			// c'est la seule occasion de les connaître sans charger la classe, et c'est ce chiffre
			// qui rendra crédible la mort d'un mob purement numérique sous le feu d'une tourelle.
			SpeciesMaxHealth.Add(Record.SpeciesIndex, Health->GetMaxHealth());
		}
		ForgetInstancedActor(Creature, Record.Id);

		// Ici la créature disparaît POUR DE BON : détruire son controller est légitime, il ne
		// restera personne pour le référencer. On annule quand même ses actions d'abord — une
		// action en cours d'exécution au moment où son controller meurt est exactement la
		// séquence du crash du 2026-08-08.
		CancelAllActions(Creature);
		if (AController* Controller = Creature->GetController())
		{
			Controller->UnPossess();
			Controller->Destroy();
		}
		Creature->Destroy();
	}
	else
	{
		InstancedMobs.Remove(Record.Id);
	}
	Record.Form = EHP_MobForm::Numeric;
	++ReabsorbedTotal;
}

bool AHP_FaunaDirector::FindMobByActor(AActor* Actor, FHP_CreatureGroup*& OutGroup, FHP_MobRecord*& OutRecord)
{
	OutGroup = nullptr;
	OutRecord = nullptr;
	if (!Actor)
	{
		return false;
	}

	const UHP_MobComponent* Tag = Actor->FindComponentByClass<UHP_MobComponent>();
	if (!Tag)
	{
		return false;
	}
	FHP_CreatureGroup* Group = Groups.Find(Tag->GroupKey);
	if (!Group)
	{
		return false;
	}
	FHP_MobRecord* Record = Group->Mobs.FindByPredicate(
		[Tag](const FHP_MobRecord& R) { return R.Id == Tag->MobId; });
	if (!Record)
	{
		return false;
	}

	OutGroup = Group;
	OutRecord = Record;
	return true;
}

void AHP_FaunaDirector::ForgetInstancedActor(AFGCreature* Creature, uint64 MobId)
{
	InstancedMobs.Remove(MobId);
	if (IsValid(Creature))
	{
		Creature->OnDestroyed.RemoveDynamic(this, &AHP_FaunaDirector::OnInstancedMobDestroyed);
		if (UFGHealthComponent* Health = Creature->GetHealthComponent())
		{
			Health->DeathDelegate.RemoveDynamic(this, &AHP_FaunaDirector::OnInstancedMobDied);
		}
	}
}

void AHP_FaunaDirector::OnInstancedMobDied(AActor* DeadActor)
{
	FHP_CreatureGroup* Group = nullptr;
	FHP_MobRecord* Record = nullptr;
	if (!FindMobByActor(DeadActor, Group, Record))
	{
		return;
	}

	// LA PERTE : le record disparaît — jamais un compteur décrémenté. Le cadavre, lui, appartient
	// au jeu (ragdoll, butin). La promotion du mob numérique suivant n'est pas faite ici : la
	// prochaine évaluation (0,5 s) verra le budget libéré et promouvra le plus proche — un seul
	// chemin de promotion, pas deux.
	const uint64 MobId = Record->Id;
	ForgetInstancedActor(Cast<AFGCreature>(DeadActor), MobId);
	Group->Mobs.RemoveAll([MobId](const FHP_MobRecord& R) { return R.Id == MobId; });
}

void AHP_FaunaDirector::OnInstancedMobDestroyed(AActor* DestroyedActor)
{
	// On n'arrive ici QUE si la destruction ne vient pas de nous : on se détache toujours avant de
	// détruire. C'est donc le jeu (timer d'orphelin ?) — le mob n'est pas MORT, il redevient
	// numérique, et le compteur dit combien de fois le jeu nous a doublés.
	FHP_CreatureGroup* Group = nullptr;
	FHP_MobRecord* Record = nullptr;
	if (!FindMobByActor(DestroyedActor, Group, Record))
	{
		return;
	}

	++ExternallyDestroyedCount;
	InstancedMobs.Remove(Record->Id);
	Record->Form = EHP_MobForm::Numeric;
}

void AHP_FaunaDirector::SyncInstancedTick()
{
	FHP_ScopedPerfTimer PerfTimer(PerfCounters.SyncSec);

	for (TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		FHP_CreatureGroup& Group = Pair.Value;
		for (FHP_MobRecord& Record : Group.Mobs)
		{
			if (Record.Form == EHP_MobForm::Numeric)
			{
				continue;
			}

			TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
			AFGCreature* Creature = Weak ? Weak->Get() : nullptr;
			if (!IsValid(Creature))
			{
				// Parti sans passer par nos délégués (déchargement...) : retour au numérique.
				InstancedMobs.Remove(Record.Id);
				Record.Form = EHP_MobForm::Numeric;
				continue;
			}

			// Z aplati : même règle que la ré-absorption — l'offset est une donnée de formation.
			FVector Offset = Creature->GetActorLocation() - Group.Position;
			Offset.Z = 0.f;
			Record.FormationOffset = Offset;
			if (const UFGHealthComponent* Health = Creature->GetHealthComponent())
			{
				Record.Health = Health->GetCurrentHealth();
				SpeciesMaxHealth.Add(Record.SpeciesIndex, Health->GetMaxHealth()); // #110
			}
			ClearOrphanTimer(Creature);
		}
	}
}

void AHP_FaunaDirector::GetFormCounts(int32& OutNumeric, int32& OutVisual, int32& OutInstantiated, int32& OutVanilla) const
{
	OutNumeric = 0;
	OutVisual = 0;
	OutInstantiated = 0;
	OutVanilla = 0;
	for (const TPair<FName, FHP_CreatureGroup>& Pair : Groups)
	{
		for (const FHP_MobRecord& Record : Pair.Value.Mobs)
		{
			switch (Record.Form)
			{
			case EHP_MobForm::Visual:       ++OutVisual; break;
			case EHP_MobForm::Instantiated: ++OutInstantiated; break;
			case EHP_MobForm::Vanilla:      ++OutVanilla; break;
			default:                        ++OutNumeric; break;
			}
		}
	}
}

float AHP_FaunaDirector::GetFormCostMs(EHP_MobForm Form) const
{
	switch (Form)
	{
	case EHP_MobForm::Visual:       return VisualCostMs;
	case EHP_MobForm::Instantiated: return InstantiatedCostMs;
	case EHP_MobForm::Vanilla:      return VanillaCostMs;
	default:                        return 0.f;
	}
}

float AHP_FaunaDirector::GetEstimatedCostMs() const
{
	int32 NumNumeric = 0, NumVisual = 0, NumInstantiated = 0, NumVanilla = 0;
	GetFormCounts(NumNumeric, NumVisual, NumInstantiated, NumVanilla);
	return NumInstantiated * InstantiatedCostMs + NumVisual * VisualCostMs + NumVanilla * VanillaCostMs;
}

// --- Pilotage (#76, étape 3) -------------------------------------------------

void AHP_FaunaDirector::SetSteerTest(const FVector& Destination)
{
	SteerTestDestination = Destination;
	bSteerTestActive = true;
	bSteerDiagPending = true;
	UpdateTickEnabled();
	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: pilotage de test vers (%.0f, %.0f, %.0f) — %d creatures enrolees."),
		Destination.X, Destination.Y, Destination.Z, GetSteerTestCreatureCount());
}

void AHP_FaunaDirector::StopSteerTest()
{
	bSteerTestActive = false;
	UpdateTickEnabled();
	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: pilotage de test arrete."));
}

int32 AHP_FaunaDirector::GetSteerTestCreatureCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AFGCreature>& Weak : SteerTestCreatures)
	{
		if (Weak.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

void AHP_FaunaDirector::SteerTick(float DeltaSeconds)
{
	FHP_ScopedPerfTimer PerfTimer(PerfCounters.SteerSec);

	const UWorld* SteerWorld = GetWorld();
	const float Now = SteerWorld ? SteerWorld->GetTimeSeconds() : 0.f;

	FHP_SteeringParams Params;
	Params.MaxSpeed = SteerMaxSpeed;
	Params.SeparationRadius = SteerSeparationRadius;
	Params.NeighborRadius = SteerNeighborRadius;

	// Pousse une volée : une passe de boids, puis la vitesse désirée traduite en entrée de
	// mouvement. `AddMovementInput` sans controller est DÉDUIT des sources du moteur (l'entrée
	// vit sur le Pawn, pas sur le controller) — c'est précisément ce que `/fauna steer` prouve.
	const auto Drive = [&Params](TArray<AFGCreature*>& Creatures, TArray<FHP_SteeringAgent>& Agents,
		const FVector& Destination)
	{
		if (Agents.Num() == 0)
		{
			return;
		}
		{
			// Compteur de perf : la passe de boids SEULE — c'est elle qu'on soupçonne de dégénérer
			// en foule dense (tout le troupeau dans les mêmes cellules de grille).
			FHP_ScopedPerfTimer BoidsTimer(PerfCounters.BoidsSec);
			HP_FaunaSteering::Steer(Agents, &Destination, Params);
			PerfCounters.BoidsAgents += Agents.Num();
		}
		for (int32 Index = 0; Index < Creatures.Num(); ++Index)
		{
			FVector Input = Agents[Index].DesiredVelocity / FMath::Max(Params.MaxSpeed, 1.f);
			Input.Z = 0.f; // marcheurs : le Z attendra les volants (v0.5)
			Creatures[Index]->AddMovementInput(Input);
		}
	};

	// --- La volée de test (étape 3) : les créatures `bench noai`, vers le point du cheat.
	if (bSteerTestActive)
	{
		TArray<AFGCreature*> Creatures;
		TArray<FHP_SteeringAgent> Agents;
		for (int32 Index = SteerTestCreatures.Num() - 1; Index >= 0; --Index)
		{
			AFGCreature* Creature = SteerTestCreatures[Index].Get();
			if (!IsValid(Creature))
			{
				SteerTestCreatures.RemoveAtSwap(Index);
				continue;
			}
			Creatures.Add(Creature);
			FHP_SteeringAgent Agent;
			Agent.Position = Creature->GetActorLocation();
			Agent.Velocity = Creature->GetVelocity();
			Agents.Add(Agent);
		}

		// L'autopsie du « ça ne bouge pas » : l'état complet d'UNE créature pilotée, une fois par
		// commande. Chaque champ correspond à un verrou déjà rencontré ou soupçonné.
		if (bSteerDiagPending && Creatures.Num() > 0)
		{
			bSteerDiagPending = false;
			const AFGCreature* Sample = Creatures[0];
			const UCharacterMovementComponent* Movement = Sample->GetCharacterMovement();
			UE_LOG(LogHPFauna, Log,
				TEXT("[HP] Fauna steer diag: tick=%llu, mode=%d, tickCompMvt=%d, mvtActif=%d, physSansController=%d, controller=%s, vel=%.0f cm/s"),
				TickCount,
				Movement ? static_cast<int32>(Movement->MovementMode.GetValue()) : -1,
				Movement ? (Movement->IsComponentTickEnabled() ? 1 : 0) : -1,
				Movement ? (Movement->IsActive() ? 1 : 0) : -1,
				Movement ? (Movement->bRunPhysicsWithNoController ? 1 : 0) : -1,
				Sample->GetController() ? TEXT("OUI (?)") : TEXT("aucun"),
				Sample->GetVelocity().Size());
		}

		Drive(Creatures, Agents, SteerTestDestination);
	}

	// --- Les groupes : chaque groupe est une volée indépendante. Un résident gravite autour de
	// son ancre ; un assaut marche vers sa destination.
	if (bWindowEnabled && InstancedMobs.Num() > 0)
	{
		for (TPair<FName, FHP_CreatureGroup>& Pair : Groups)
		{
			FHP_CreatureGroup& Group = Pair.Value;
			if (!Group.bInWindow)
			{
				continue;
			}

			TArray<AFGCreature*> Creatures;
			TArray<FHP_SteeringAgent> Agents;
			TArray<const FHP_MobRecord*> AgentRecords;
			for (const FHP_MobRecord& Record : Group.Mobs)
			{
				// Un mob Vanilla appartient à l'IA du jeu : les boids ne le touchent pas — deux
				// pilotes sur le même volant, c'est le vanilla qui gagne.
				if (Record.Form == EHP_MobForm::Numeric || Record.Form == EHP_MobForm::Vanilla)
				{
					continue;
				}
				TWeakObjectPtr<AFGCreature>* Weak = InstancedMobs.Find(Record.Id);
				AFGCreature* Creature = Weak ? Weak->Get() : nullptr;
				if (!IsValid(Creature))
				{
					continue;
				}
				Creatures.Add(Creature);
				AgentRecords.Add(&Record);

				FHP_SteeringAgent Agent;
				Agent.Position = Creature->GetActorLocation();

				// ⚠️ SANS composant de mouvement, `GetVelocity()` rend ZÉRO — l'alignement des boids
				// s'effondrerait et le troupeau perdrait sa cohésion. On lui rend la vitesse qu'on
				// tient nous-mêmes.
				const FHP_VisualMotion* Motion = VisualMotion.Find(Record.Id);
				Agent.Velocity = Motion ? Motion->Velocity : Creature->GetVelocity();

				// Un résident ne fait pas la queue au même point : chaque mob a SON orbite autour
				// de l'ancre — rayon, sens, vitesse et phase tirés de son id. C'est ce qui
				// transforme « un tas qui converge » en troupeau qui vaque.
				if (Group.Role == EHP_GroupRole::Resident)
				{
					const uint64 Seed = Record.Id * 0x9E3779B97F4A7C15ull;
					const float RandRadius = ((Seed >> 8) & 0xFFFF) / 65535.f;
					const float RandPhase = ((Seed >> 24) & 0xFFFF) / 65535.f;
					const float RandSpin = ((Seed >> 40) & 0xFFFF) / 65535.f;

					const float OrbitRadius = 300.f + RandRadius * FMath::Max(FormationRadius - 300.f, 0.f);
					const float Spin = (0.02f + 0.06f * RandSpin) * ((RandSpin > 0.5f) ? 1.f : -1.f);
					const float Angle = RandPhase * 2.f * PI + Now * Spin;
					Agent.SeekTarget = Group.Position
						+ FVector(FMath::Cos(Angle) * OrbitRadius, FMath::Sin(Angle) * OrbitRadius, 0.f);
					Agent.bUseSeekTarget = true;
				}
				Agents.Add(Agent);
			}

			if (Agents.Num() == 0)
			{
				continue;
			}

			// Un assaut marche vers le WAYPOINT COURANT de son corridor, pas vers la cible à vol
			// d'oiseau : c'est ce qui l'empêche de couper par le vide au bord d'une falaise.
			// L'avance des waypoints se fait dans AssaultTick (1 Hz, sur le centroïde).
			const FVector Destination = (Group.Role == EHP_GroupRole::Assault)
				? GetApproachTarget(Group)
				: Group.Position;
			{
				FHP_ScopedPerfTimer BoidsTimer(PerfCounters.BoidsSec);
				HP_FaunaSteering::Steer(Agents, &Destination, Params);
				PerfCounters.BoidsAgents += Agents.Num();
			}

			for (int32 Index = 0; Index < Creatures.Num(); ++Index)
			{
				const uint64 Seed = AgentRecords[Index]->Id * 0x9E3779B97F4A7C15ull;
				const float RandSpeed = ((Seed >> 16) & 0xFFFF) / 65535.f;
				const float RandPause = ((Seed >> 32) & 0xFFFF) / 65535.f;

				// Pauses : ~1/3 du temps à l'arrêt, chacun sur son propre cycle — un troupeau où
				// tout le monde marche en permanence se lit comme un mécanisme. Les assauts, eux,
				// ne flânent pas : une armée qui muse n'arrive jamais.
				if (Group.Role == EHP_GroupRole::Resident
					&& FMath::Sin(Now * 0.11f + RandPause * 2.f * PI) < -0.4f)
				{
					continue;
				}

				const float PaceScale = 0.7f + 0.6f * RandSpeed; // chacun son pas

				// LE MOUVEMENT DIRECT (#83) : pour un mob `Visual`, on POSE la position que les
				// boids viennent de calculer, au lieu de la demander au CharacterMovementComponent.
				// Les autres formes gardent le chemin du moteur.
				if (bDirectVisualMovement && AgentRecords[Index]->Form == EHP_MobForm::Visual)
				{
					StepDirectMotion(Creatures[Index], AgentRecords[Index]->Id,
						Agents[Index].DesiredVelocity * PaceScale, DeltaSeconds);
					continue;
				}

				FVector Input = Agents[Index].DesiredVelocity / FMath::Max(Params.MaxSpeed, 1.f);
				Input.Z = 0.f;
				Input *= PaceScale;
				Creatures[Index]->AddMovementInput(Input);
			}
		}
	}
}

void AHP_FaunaDirector::NotifyVanillaSpawnBlocked(bool bSingle)
{
	if (bSingle)
	{
		++BlockedSingleCalls;
	}
	else
	{
		++BlockedSpawnCalls;
	}
}

void AHP_FaunaDirector::SetVanillaSpawnEnabled(bool bEnabled)
{
	bVanillaSpawnEnabled = bEnabled;

	// C'est CE drapeau que les hooks lisent, pas le nôtre : ils sont globaux au processus et ne
	// doivent pas avoir à retrouver un acteur de monde à chaque appel intercepté.
	HP_SetVanillaSpawnEnabled(bEnabled);

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: spawn vanilla = %s."),
		bEnabled ? TEXT("AUTORISE (comportement du jeu)") : TEXT("COUPE (le mod annule les naissances)"));
	RefreshHudCache();
}

void AHP_FaunaDirector::SetZeroSpawnerPopulation(bool bZero)
{
	bZeroSpawnerPopulation = bZero;
	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: filet population = %s."), bZero ? TEXT("ON") : TEXT("OFF"));

	// LE RENFORCEMENT DES NIDS FAIT L'EXACT CONTRAIRE (#31) : il MONTE `mNumberOfCreatures` pour que
	// les gisements gardés le soient vraiment. Les deux actifs en même temps, c'est un bras de fer
	// dans le même entier — lui à 15, nous à 0, à chaque tourniquet — et la population observée
	// dépendrait de qui est passé en dernier. On coupe donc le renforcement dès qu'on prend la main.
	//
	// Il disparaîtra pour de bon quand le director peuplera lui-même (#72) : renforcer un spawner
	// dont on ne veut plus qu'il spawne n'aura alors plus aucun sens.
	if (bZero)
	{
		if (AHP_NestDirector* Nests = AHP_NestDirector::Get(this))
		{
			Nests->bReinforceSpawners = false;
			UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna: renforcement des nids coupe (il ecrit dans le meme entier)."));
		}
	}

	for (TPair<FObjectKey, FHP_SpawnerEntry>& Pair : Inventory)
	{
		ApplyPopulationPolicy(Pair.Value);
	}

	RefreshHudCache();
}

int32 AHP_FaunaDirector::GetLoadedSpawnerCount() const
{
	int32 Count = 0;
	for (const TPair<FObjectKey, FHP_SpawnerEntry>& Pair : Inventory)
	{
		if (Pair.Value.Spawner.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

int32 AHP_FaunaDirector::GetZeroedSpawnerCount() const
{
	int32 Count = 0;
	for (const TPair<FObjectKey, FHP_SpawnerEntry>& Pair : Inventory)
	{
		if (Pair.Value.bZeroed)
		{
			++Count;
		}
	}
	return Count;
}

TArray<FString> AHP_FaunaDirector::GetReport() const
{
	TArray<FString> Lines;

	Lines.Add(FString::Printf(TEXT("director : %s — %d balayages"),
		bActive ? TEXT("ACTIF") : TEXT("INERTE (/fauna on)"), SweepCount));

	Lines.Add(FString::Printf(TEXT("maitre : %s"),
		bMasterEnabled ? TEXT("ON (sauvegarde — se rearme au chargement)") : TEXT("OFF (/hp on pour tout allumer)")));

	// Le compte de créatures VIVANTES est ce qui répond à la question de #68 : le plafond du jeu
	// (`mMaxNumCreatures = 20`) s'applique-t-il à nos spawns ? Après `/fauna bench 50`, si ce nombre
	// retombe à 20 en trente secondes, la réponse est oui — et #73 comme #76 changent de nature.
	Lines.Add(FString::Printf(TEXT("creatures hostiles chargees : %d"), CountHostileCreatures()));

	Lines.Add(FString::Printf(TEXT("spawners : %d connus, %d charges, %d a zero"),
		Inventory.Num(), GetLoadedSpawnerCount(), GetZeroedSpawnerCount()));

	Lines.Add(FString::Printf(TEXT("spawn vanilla : %s — %d naissances annulees (%d groupes, %d unitaires)"),
		bVanillaSpawnEnabled ? TEXT("ON (le jeu spawne)") : TEXT("OFF (le mod annule)"),
		BlockedSpawnCalls + BlockedSingleCalls, BlockedSpawnCalls, BlockedSingleCalls));

	Lines.Add(FString::Printf(TEXT("filet population : %s"),
		bZeroSpawnerPopulation ? TEXT("ON (populations forcees a 0)") : TEXT("OFF")));

	// L'effectif affiché est TOUJOURS recalculé (somme des Mobs.Num()) — jamais un compteur.
	FString UnknownSuffix;
	if (UnknownSpeciesCount > 0)
	{
		UnknownSuffix = FString::Printf(TEXT(", %d especes inconnues -> hog"), UnknownSpeciesCount);
	}
	Lines.Add(FString::Printf(TEXT("peuplement : %s — %d groupes, %d mobs numeriques%s"),
		bPopulateGroups ? TEXT("ON") : TEXT("OFF (/fauna groups on)"),
		Groups.Num(), GetTotalMobCount(), *UnknownSuffix));

	int32 NumNumeric = 0, NumVisual = 0, NumInstantiated = 0, NumVanilla = 0;
	GetFormCounts(NumNumeric, NumVisual, NumInstantiated, NumVanilla);
	Lines.Add(FString::Printf(
		TEXT("fenetre : %s — %d numeriques, %d visuels, %d vanilla — cout %.2f/%.1f ms, file %d, detruits par le jeu %d"),
		bWindowEnabled ? TEXT("ON") : TEXT("OFF (/fauna window on)"),
		NumNumeric, NumVisual, NumVanilla,
		GetEstimatedCostMs(), FrameBudgetMs, PendingSpawns.Num(), ExternallyDestroyedCount));

	Lines.Add(FString::Printf(
		TEXT("  spawns %d (echecs : %d sans sol, %d classe), re-absorbes %d"),
		SpawnedTotal, SpawnFailNoGround, SpawnFailClass, ReabsorbedTotal));

	// Le compteur d'annulations est LA preuve que le hook est posé ET appelé. À zéro alors que le
	// vanilla est coupé, deux lectures possibles — hook absent, ou aucun spawner n'a encore essayé —
	// que seule l'exploration départage.
	if (!bVanillaSpawnEnabled && BlockedSpawnCalls + BlockedSingleCalls == 0)
	{
		Lines.Add(TEXT("  (aucune naissance annulee pour l'instant : va explorer une zone jamais visitee)"));
	}

	return Lines;
}

TArray<FString> AHP_FaunaDirector::GetDiagnostics() const
{
	TArray<FString> Lines;

	Lines.Add(FString::Printf(TEXT("autorite : %s"),
		HasAuthority() ? TEXT("oui") : TEXT("NON <-- CAUSE (le director ne tourne que serveur)")));

	Lines.Add(FString::Printf(TEXT("inventaire : %s"),
		bActive ? TEXT("ACTIF") : TEXT("INERTE <-- CAUSE si tu attends des spawners (/fauna on)")));

	const bool bCreatureSubsystem = (AFGCreatureSubsystem::Get(const_cast<AHP_FaunaDirector*>(this)) != nullptr);
	Lines.Add(FString::Printf(TEXT("AFGCreatureSubsystem : %s"),
		bCreatureSubsystem ? TEXT("trouve") : TEXT("INTROUVABLE <-- CAUSE (pas d'inventaire possible)")));

	Lines.Add(FString::Printf(TEXT("balayages : %d — %d spawners connus%s"),
		SweepCount, Inventory.Num(),
		(SweepCount > 0 && Inventory.Num() == 0) ? TEXT(" <-- CAUSE (le jeu n'annonce aucun spawner)") : TEXT("")));

	Lines.Add(FString::Printf(TEXT("spawn vanilla : %s"),
		bVanillaSpawnEnabled ? TEXT("ON <-- CAUSE si tu t'attends a ne plus voir naitre de faune") : TEXT("OFF (le mod annule)")));

	const int32 Blocked = BlockedSpawnCalls + BlockedSingleCalls;
	Lines.Add(FString::Printf(TEXT("naissances annulees : %d%s"),
		Blocked,
		(!bVanillaSpawnEnabled && Blocked == 0)
			? TEXT("  (0 = hook jamais appele : soit il n'est pas pose, soit aucun spawner n'a essaye)")
			: TEXT("")));

	Lines.Add(FString::Printf(TEXT("peuplement : %s — %d groupes"),
		bPopulateGroups ? TEXT("ON") : TEXT("OFF <-- CAUSE si tu attends des groupes (/fauna groups on)"),
		Groups.Num()));

	Lines.Add(FString::Printf(TEXT("fenetre : %s"),
		bWindowEnabled ? TEXT("ON") : TEXT("OFF <-- CAUSE si tu attends des creatures instanciees (/fauna window on)")));

	// Le maillon commun du pilotage et de la file de spawn : s'il ne bat pas, RIEN d'autre ne peut
	// marcher, et c'est la premiere chose a regarder.
	const UWorld* DiagWorld = GetWorld();
	const float SinceTick = (DiagWorld && LastTickTime >= 0.f) ? (DiagWorld->GetTimeSeconds() - LastTickTime) : -1.f;
	Lines.Add(FString::Printf(TEXT("tick du director : %llu battements%s"),
		TickCount,
		(TickCount == 0)
			? TEXT("  <-- CAUSE si steer/fenetre sont ON (le tick ne tourne pas)")
			: *FString::Printf(TEXT(" (dernier il y a %.1f s)"), SinceTick)));

	Lines.Add(FString::Printf(TEXT("spawns fenetre : %d ok, %d sans sol, %d classe introuvable, %d re-absorbes"),
		SpawnedTotal, SpawnFailNoGround, SpawnFailClass, ReabsorbedTotal));

	// La reflection est le seul maillon qui peut casser silencieusement à une mise à jour du jeu :
	// une propriété renommée, et le filet ne fait plus rien sans que rien ne le dise.
	const bool bReflectionOk = (FindFProperty<FStructProperty>(
		AFGCreatureSpawner::StaticClass(), TEXT("mNumberOfCreatures")) != nullptr);
	Lines.Add(FString::Printf(TEXT("reflection mNumberOfCreatures : %s"),
		bReflectionOk ? TEXT("ok") : TEXT("INTROUVABLE <-- CAUSE (le filet population ne peut rien faire)")));

	return Lines;
}

void AHP_FaunaDirector::RefreshHudCache()
{
	FaunaHudCache.Reset();
	FaunaHudCache.Add(FString::Printf(TEXT("faune : %s — %d spawners (%d charges), vanilla %s, %d bloques"),
		bActive ? TEXT("actif") : TEXT("inerte"),
		Inventory.Num(), GetLoadedSpawnerCount(),
		bVanillaSpawnEnabled ? TEXT("libre") : TEXT("COUPE"),
		BlockedSpawnCalls + BlockedSingleCalls));
	int32 NumNumeric = 0, NumVisual = 0, NumInstantiated = 0, NumVanilla = 0;
	GetFormCounts(NumNumeric, NumVisual, NumInstantiated, NumVanilla);
	FaunaHudCache.Add(FString::Printf(TEXT("faune : %d groupes, %d mobs (%d vanilla, %d vis) — peuplement %s, fenetre %s"),
		Groups.Num(), GetTotalMobCount(), NumVanilla, NumVisual,
		bPopulateGroups ? TEXT("on") : TEXT("off"),
		bWindowEnabled ? TEXT("on") : TEXT("off")));

	// L'ALERTE d'assaut vit dans le HUD : une ligne qui n'existe que quand quelque chose approche.
	const int32 Assaults = GetAssaultGroupCount();
	if (Assaults > 0)
	{
		FaunaHudCache.Add(FString::Printf(TEXT("!! %d ASSAUT(S) EN COURS — /wave list"), Assaults));
	}
}
