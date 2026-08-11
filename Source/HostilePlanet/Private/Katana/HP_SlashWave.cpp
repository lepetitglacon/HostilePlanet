#include "Katana/HP_SlashWave.h"

#include "DamageTypes/FGPointDamageType.h"
#include "AkAudioEvent.h"
#include "AkGameplayStatics.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

DEFINE_LOG_CATEGORY(LogHPKatana);

AHP_SlashWave::AHP_SlashWave()
{
	PrimaryActorTick.bCanEverTick = true;

	// Pas de composant de collision : l'onde détecte par sweep dans Tick, elle n'a
	// besoin que d'un transform pour voyager.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Movable);

	// Le croissant visible : décor pur, aucune collision (les dégâts viennent du sweep).
	ArcMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SlashArc"));
	ArcMeshComponent->SetMobility(EComponentMobility::Movable);
	ArcMeshComponent->SetupAttachment(RootComponent);
	ArcMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArcMeshComponent->SetGenerateOverlapEvents(false);
	ArcMeshComponent->SetCastShadow(false);
}

void AHP_SlashWave::Init(AController* InInstigatorController, float InRange, float InSpeed, float InDamage, float InHalfWidth)
{
	InstigatorController = InInstigatorController;
	Range = InRange;
	Speed = InSpeed;
	Damage = InDamage;
	HalfWidth = InHalfWidth;

	// Type de dégâts : la classe énergie VANILLA (celle du Basher) si elle charge — elle
	// porte les effets d'impact du jeu — sinon un UFGPointDamageType nu. LoadClass au
	// runtime, PAS ConstructorHelpers hors constructeur (crash au chargement).
	if (UClass* EnergyClass = LoadClass<UFGDamageType>(nullptr,
		TEXT("/Game/FactoryGame/-Shared/Blueprint/DamageTypes/BP_PointDamageType_Energy.BP_PointDamageType_Energy_C")))
	{
		DamageType = NewObject<UFGDamageType>(this, EnergyClass);
	}
	else
	{
		DamageType = NewObject<UFGPointDamageType>(this);
	}
	DamageType->mDamageAmount = Damage;

	// Le visuel : croissant Blender + un matériau translucide animé du jeu. Le choix qui
	// marche : les HOLOGRAMMES du build gun — conçus pour être plaqués sur N'IMPORTE QUEL
	// mesh de bâtiment, translucides, animés. Les matériaux de PARTICULES (spitter, beam)
	// sont pilotés par la couleur/alpha de la particule : sur un static mesh, alpha 0 ->
	// invisible — constaté en jeu, ne pas y revenir. CeilingLight = gris opaque, idem.
	// Les SetParameterValue sur un nom absent sont des no-op : on pose les noms usuels
	// sans craindre le matériau retenu.
	if (UStaticMesh* ArcMesh = LoadObject<UStaticMesh>(nullptr,
		TEXT("/HostilePlanet/Weapons/SM_HP_SlashArc.SM_HP_SlashArc")))
	{
		ArcMeshComponent->SetStaticMesh(ArcMesh);
		ArcMeshComponent->SetRelativeScale3D(FVector(1.f, HalfWidth / 100.f, 1.f));

		static const TCHAR* MaterialCandidates[] = {
			// Le dome d'energie de l'Alien Power Augmenter : translucide, ANIME, applique
			// a un mesh statique par le jeu lui-meme — exactement le rendu « onde ».
			TEXT("/Game/FactoryGame/VFX/Factory/AlienPower/MI_AlienPower_Dome_01.MI_AlienPower_Dome_01"),
			// Replis : le tourbillon du portail, puis l'hologramme (gris mais visible).
			TEXT("/Game/FactoryGame/Buildable/Factory/Portal/Material/MI_Portal_Inst.MI_Portal_Inst"),
			TEXT("/Game/FactoryGame/Equipment/BuildGun/Material/Hologram_Blue_Inst.Hologram_Blue_Inst"),
		};
		for (const TCHAR* Path : MaterialCandidates)
		{
			if (UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(nullptr, Path))
			{
				ArcMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
				ArcMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.15f, 0.85f, 1.f));
				ArcMaterial->SetVectorParameterValue(TEXT("Emissive Color"), FLinearColor(0.15f, 0.85f, 1.f));
				ArcMaterial->SetScalarParameterValue(TEXT("Emissive Strenght"), 40.f);
				ArcMeshComponent->SetMaterial(0, ArcMaterial);
				UE_LOG(LogHPKatana, Log, TEXT("[HP] Onde : materiau retenu %s"), Path);
				break;
			}
		}
	}
	else
	{
		UE_LOG(LogHPKatana, Log, TEXT("[HP] SM_HP_SlashArc absent : onde invisible (fonctionnelle). Importer le croissant (recette katana)."));
	}

	// Sons : les events du projectile d'énergie du spitter — les seuls chemins Wwise
	// VÉRIFIABLES extraits des BPs vanilla (le « split » au départ, le « land » à l'impact).
	if (UAkAudioEvent* LaunchSound = LoadObject<UAkAudioEvent>(nullptr,
		TEXT("/Game/WwiseAudio/Events/Character/Enemy/Spitter/Play_E_Spitter_Projectile_Split.Play_E_Spitter_Projectile_Split")))
	{
		// PostAkEventAtLocation (variante CSS) : la PostEventAtLocation standard est
		// compilee hors de cette config par le Wwise du projet.
		UAkGameplayStatics::PostAkEventAtLocation(GetWorld(), LaunchSound, GetActorLocation(), GetActorRotation());
	}
	HitSound = LoadObject<UAkAudioEvent>(nullptr,
		TEXT("/Game/WwiseAudio/Events/Character/Enemy/Spitter/Play_E_Spitter_Projectile_Land.Play_E_Spitter_Projectile_Land"));

	// Les particules : le système Niagara du projectile du spitter, attaché au croissant.
	// Chemin PLAUSIBLE (déduit du dossier de son matériau — les systèmes Niagara ne sont
	// pas distribués dans le starter project, impossible de vérifier sur disque) : si le
	// jeu ne le trouve pas, on le lit dans le log et on cherchera un autre chemin.
	if (UNiagaraSystem* TrailSystem = LoadObject<UNiagaraSystem>(nullptr,
		TEXT("/Game/FactoryGame/VFX/Character/Creature/Spitter/NS_Spitter_SingleShot_01.NS_Spitter_SingleShot_01")))
	{
		TrailComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
			TrailSystem, RootComponent, NAME_None,
			FVector::ZeroVector, FRotator::ZeroRotator,
			EAttachLocation::SnapToTarget, /*bAutoDestroy*/ true);
		UE_LOG(LogHPKatana, Log, TEXT("[HP] Onde : particules NS_Spitter_SingleShot_01 attachees."));
	}
	else
	{
		UE_LOG(LogHPKatana, Log, TEXT("[HP] Onde : NS_Spitter_SingleShot_01 introuvable a ce chemin — pas de particules ce coup-ci."));
	}
}

void AHP_SlashWave::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || !DamageType)
	{
		Destroy();
		return;
	}

	// Avance de la frame, bornée à la portée restante.
	const float Step = FMath::Min(Speed * DeltaSeconds, Range - Traveled);
	const FVector Start = GetActorLocation();
	const FVector End = Start + GetActorForwardVector() * Step;

	// Seuls les pawns sont testés : l'onde traverse les murs par design.
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);

	FCollisionQueryParams QueryParams(FName(TEXT("HPSlashWave")), /*bTraceComplex*/ false, this);
	if (InstigatorController.IsValid())
	{
		QueryParams.AddIgnoredActor(InstigatorController->GetPawn());
	}

	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, Start, End, GetActorQuat(), ObjectParams,
		FCollisionShape::MakeBox(FVector(10.f, HalfWidth, HalfHeight)), QueryParams);

	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || AlreadyHit.Contains(HitActor))
		{
			continue;
		}
		AlreadyHit.Add(HitActor);
		++HitCount;
		DamageType->ProcessDamage(Hit, InstigatorController.Get(), this, Damage, TArray<AActor*>());
		if (HitSound)
		{
			UAkGameplayStatics::PostAkEventAtLocation(World, HitSound, Hit.ImpactPoint, FRotator::ZeroRotator);
		}
	}

	SetActorLocation(End);
	Traveled += Step;

	// Animation du croissant : une pulsation d'échelle et un léger roulis — l'onde vit
	// moins d'une demi-seconde, l'œil n'a besoin que d'une trace lumineuse qui vibre.
	if (ArcMeshComponent && ArcMeshComponent->GetStaticMesh())
	{
		AnimTime += DeltaSeconds;
		const float Pulse = 1.f + 0.12f * FMath::Sin(AnimTime * 40.f);
		const float WidthScale = HalfWidth / 100.f;
		ArcMeshComponent->SetRelativeScale3D(FVector(Pulse, WidthScale * Pulse, Pulse));
		ArcMeshComponent->SetRelativeRotation(FRotator(0.f, 0.f, 8.f * FMath::Sin(AnimTime * 25.f)));
		// La trace s'éteint en fin de course.
		if (ArcMaterial)
		{
			const float Fade = 1.f - FMath::Clamp(Traveled / Range, 0.f, 1.f);
			ArcMaterial->SetScalarParameterValue(TEXT("Emissive Strenght"), 10.f + 30.f * Fade);
		}
	}

	if (Traveled >= Range - UE_KINDA_SMALL_NUMBER)
	{
		Destroy();
	}
}

void AHP_SlashWave::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UE_LOG(LogHPKatana, Log, TEXT("[HP] Onde de coupe dissipee : %d touche(s) sur %.0f cm."), HitCount, Traveled);
	Super::EndPlay(EndPlayReason);
}
