#include "Fauna/HP_FaunaDirector.h"

#include "Debug/HP_DebugHud.h"
#include "Fauna/HP_FaunaHooks.h"
#include "Nests/HP_NestDirector.h"

#include "Creature/FGCreatureSpawner.h"
#include "Creature/Enemy/FGEnemy.h"
#include "FGCreatureSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Misc/App.h" // FApp::GetDeltaTime pour le compteur de fps du HUD
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator
#include "GameFramework/CharacterMovementComponent.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPFauna, Log, All);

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
	 * Pose une position sur le terrain. Duplique volontairement `AHP_WaveSubsystem::ProjectToGround`.
	 *
	 * Les deux disparaîtront ensemble en #74, quand le director absorbera les vagues ; factoriser
	 * maintenant créerait une dépendance du director vers un système qu'on est en train de démonter.
	 *
	 * On part de très haut et on descend très bas : le point demandé peut être sous le terrain.
	 */
	FVector ProjectToGround(const UWorld* World, const FVector& Location, bool& bOutFoundGround)
	{
		bOutFoundGround = false;
		if (!World)
		{
			return Location;
		}

		FHitResult GroundHit;
		const FVector TraceStart = Location + FVector(0.f, 0.f, 20000.f);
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
}

AHP_FaunaDirector::AHP_FaunaDirector()
{
	// ⚠️ RÉSOLUTION EN CODE, ET SEULEMENT ICI. `ConstructorHelpers` hors constructeur compile mais
	// plante fatalement au chargement — piège déjà payé par le mod. Même chemin que le siège : le
	// director prendra sa suite en #72, autant qu'il possède sa classe de créature dès maintenant.
	static ConstructorHelpers::FClassFinder<AFGCreature> HogClass(
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C"));
	if (HogClass.Succeeded())
	{
		BenchCreatureClass = HogClass.Class;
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

void AHP_FaunaDirector::BeginPlay()
{
	Super::BeginPlay();

	// ⚠️ ON NE FAIT RIEN ICI, ET C'EST LE POINT. Le premier jet s'abonnait aux délégués et armait un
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

	// Compteur toujours actif, meme director inerte : le benchmark en a besoin sans avoir a
	// allumer l'inventaire des spawners.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			CountTimerHandle, this, &AHP_FaunaDirector::CountTick, 1.f, /*bLoop=*/true);
	}

	CountTick();
	RefreshHudCache();

	UE_LOG(LogHPFauna, Log, TEXT("[HP] Fauna director pret, INERTE (bActive=false). /fauna on pour demarrer l'inventaire."));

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

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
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
}
