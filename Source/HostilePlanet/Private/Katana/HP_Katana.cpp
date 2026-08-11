#include "Katana/HP_Katana.h"

#include "Katana/HP_SlashWave.h"

#include "DamageTypes/FGPointDamageType.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AHP_Katana::AHP_Katana()
{
	// La base (AFGEquipmentStunSpear) pose déjà : le RootComponent Movable, l'entrée
	// PrimaryFire (mDefaultEquipmentActions = 1) et la tenue AE_StunSpear — celle du
	// Xeno-Basher, la bonne pour un katana. On complète avec ce qu'elle ne pose pas.
	mEquipmentSlot = EEquipmentSlot::ES_ARMS;
	mAttachSocket = TEXT("hand_rSocket");
	mNeedsDefaultEquipmentMappingContext = true; // sans ça, le clic n'arrive jamais

	// --- Le coup mk1 : même mécanique que le Basher (9 dégâts / 400 / 64), mais LARGE ---
	mAttackDistance = 450.f;
	mAttackSweepRadius = 150.f;
	mSecondSwingMinDelay = 0.32f;
	mSecondSwingUseCoolDown = 0.75f;

	// mDamageTypes est private dans la base -> Friend (Config/AccessTransformers.ini).
	// Énergie ponctuelle, le canal de dégâts du Basher : aggro/flinch/mort vanilla.
	UFGPointDamageType* MeleeDamage = CreateDefaultSubobject<UFGPointDamageType>(TEXT("KatanaMeleeDamage"));
	MeleeDamage->mDamageAmount = 7.f; // entre le Zapper (5) et le Basher (9) : c'est l'early
	MeleeDamage->mShouldDamageDestructible = true;
	mDamageTypes.Add(MeleeDamage);

	// --- La lame visible ---
	KatanaMeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Katana_skl"));
	KatanaMeshComponent->SetMobility(EComponentMobility::Movable);
	KatanaMeshComponent->SetupAttachment(RootComponent);
	KatanaMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KatanaMeshComponent->SetGenerateOverlapEvents(false);
	KatanaMeshComponent->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	// Le mesh Blender (docs/recette_katana_blender_ue5.md) : lame vers +X, origine à la
	// poignée -> se pose sur hand_rSocket sans rotation à compenser, comme le fusil.
	WeaponMeshAsset = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/HostilePlanet/Weapons/SK_HP_Katana.SK_HP_Katana")));

	// --- Matériaux : 3 slots (lame / garnitures / poignée), AUCUN ne doit rester vide ---
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BladeMaterial(
		TEXT("/Game/FactoryGame/Buildable/Building/Pillars/Material/MI_Beams_01.MI_Beams_01"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FittingsMaterial(
		TEXT("/Game/FactoryGame/Equipment/Chainsaw/Material/MI_Chainsaw.MI_Chainsaw"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> HandleMaterial(
		TEXT("/Game/FactoryGame/Resource/Parts/Rubber/Material/MI_Rubber_01.MI_Rubber_01"));
	if (BladeMaterial.Succeeded())    { KatanaMeshComponent->SetMaterial(0, BladeMaterial.Object); }
	if (FittingsMaterial.Succeeded()) { KatanaMeshComponent->SetMaterial(1, FittingsMaterial.Object); }
	if (HandleMaterial.Succeeded())   { KatanaMeshComponent->SetMaterial(2, HandleMaterial.Object); }

	// Table 1P : AUTANT d'entrées que de slots, sinon le remap ne s'applique pas du tout.
	// Seul le matériau de la tronçonneuse a une variante 1P ; les deux autres se réutilisent
	// tels quels (même compromis que le fusil : on perd juste la correction des bords).
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FittingsMaterial1P(
		TEXT("/Game/FactoryGame/Equipment/Chainsaw/Material/MI_Chainsaw_1p.MI_Chainsaw_1p"));
	FFirstPersonMaterialArray FirstPersonMaterials;
	if (BladeMaterial.Succeeded())      { FirstPersonMaterials.FirstPersonMaterials.Add(BladeMaterial.Object); }
	if (FittingsMaterial1P.Succeeded()) { FirstPersonMaterials.FirstPersonMaterials.Add(FittingsMaterial1P.Object); }
	if (HandleMaterial.Succeeded())     { FirstPersonMaterials.FirstPersonMaterials.Add(HandleMaterial.Object); }
	if (FirstPersonMaterials.FirstPersonMaterials.Num() == 3)
	{
		mComponentNameToFirstPersonMaterials.Add(KatanaMeshComponent->GetFName(), FirstPersonMaterials);
	}
}

void AHP_Katana::BeginPlay()
{
	Super::BeginPlay();

	if (KatanaMeshComponent && !KatanaMeshComponent->GetSkeletalMeshAsset())
	{
		if (USkeletalMesh* Mesh = WeaponMeshAsset.LoadSynchronous())
		{
			KatanaMeshComponent->SetSkeletalMeshAsset(Mesh);
		}
	}
	if (KatanaMeshComponent)
	{
		KatanaMeshComponent->SetRelativeLocation(GripOffset);
		KatanaMeshComponent->SetRelativeRotation(GripRotation);
	}
}

void AHP_Katana::SetGripOffset(const FVector& NewOffset)
{
	GripOffset = NewOffset;
	if (KatanaMeshComponent)
	{
		KatanaMeshComponent->SetRelativeLocation(GripOffset);
	}
}

void AHP_Katana::SetGripRotation(const FRotator& NewRotation)
{
	GripRotation = NewRotation;
	if (KatanaMeshComponent)
	{
		KatanaMeshComponent->SetRelativeRotation(GripRotation);
	}
}

void AHP_Katana::HandleDefaultEquipmentActionEvent(EDefaultEquipmentAction action, EDefaultEquipmentActionEvent actionEvent)
{
	// La base gère tout le coup de mêlée (swing, balayage, dégâts).
	Super::HandleDefaultEquipmentActionEvent(action, actionEvent);

	// mk2/mk3 : le même coup lance EN PLUS l'onde de coupe.
	if (bLaunchWave && action == EDefaultEquipmentAction::PrimaryFire && actionEvent == EDefaultEquipmentActionEvent::Pressed)
	{
		SpawnSlashWave();
	}
}

void AHP_Katana::SpawnSlashWave()
{
	// Autorité seulement : en solo c'est nous ; en multi, pas d'onde fantôme côté client.
	if (!HasAuthority())
	{
		return;
	}
	UWorld* World = GetWorld();
	APawn* OwnerPawn = GetInstigator();
	if (!World || !OwnerPawn)
	{
		return;
	}
	AController* Controller = OwnerPawn->GetController();

	// Naissance à la pointe de la lame (os WaveSocket du mesh), direction = la visée.
	FVector SpawnLocation = KatanaMeshComponent ? KatanaMeshComponent->GetSocketLocation(TEXT("WaveSocket"))
	                                            : OwnerPawn->GetActorLocation() + FVector(0.f, 0.f, 50.f);
	const FRotator AimRotation = Controller ? Controller->GetControlRotation() : OwnerPawn->GetActorRotation();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHP_SlashWave* Wave = World->SpawnActor<AHP_SlashWave>(AHP_SlashWave::StaticClass(), SpawnLocation, AimRotation, SpawnParams))
	{
		Wave->Init(Controller, WaveRange, WaveSpeed, WaveDamage, WaveHalfWidth);
	}
}
