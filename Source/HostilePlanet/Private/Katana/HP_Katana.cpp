#include "Katana/HP_Katana.h"

#include "Katana/HP_SlashWave.h"

#include "DamageTypes/FGPointDamageType.h"

#include "AkAudioEvent.h"
#include "AkGameplayStatics.h"
#include "Animation/AnimMontage.h"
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
	// UNE attaque, cooldown fixe (AttackCooldown) : la fenêtre du second coup de la base
	// est rendue VIDE (max < min) pour que son état interne ne déclenche jamais de stinger.
	mSecondSwingMinDelay = 10.f;
	mSecondSwingMaxDelay = 0.f;
	mSecondSwingUseCoolDown = 0.f;

	// mDamageTypes est private dans la base -> Friend (Config/AccessTransformers.ini).
	// Instance native de secours ; au BeginPlay elle est remplacée par la classe de dégâts
	// énergie VANILLA (celle du Basher), qui porte les effets d'impact du jeu.
	UFGPointDamageType* FallbackDamage = CreateDefaultSubobject<UFGPointDamageType>(TEXT("KatanaMeleeDamage"));
	FallbackDamage->mDamageAmount = MeleeDamage; // entre le Zapper (5) et le Basher (9) : c'est l'early
	FallbackDamage->mShouldDamageDestructible = true;
	mDamageTypes.Add(FallbackDamage);

	// --- Montages de swing, routés 1P/3P par PlayWeightedEquipmentMontage ---
	// UNE attaque : chaque coup TIRE AU SORT parmi six tranchés — les deux du Basher +
	// les quatre du combo du Zapper (animations de BRAS du dossier FirstPerson ; celles
	// du dossier de l'arme animent le squelette du Basher, testé et écarté). Pondération
	// égale : c'est le rôle natif de la liste (le vanilla fait pareil). Pas le stinger :
	// l'uppercut qui part du bas casse le rythme d'un katana.
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Attack1P_A(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/StunSpearAttack_Montage.StunSpearAttack_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Attack3P_A(
		TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/StunSpearAttack_01_Montage.StunSpearAttack_01_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Attack3P_B(
		TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/StunSpearAttack_02_Montage.StunSpearAttack_02_Montage"));

	if (Attack1P_A.Succeeded() || Attack3P_A.Succeeded())
	{
		FFGWeightedEquipmentMontage Swing;
		Swing.Weight = 1.f;
		if (Attack1P_A.Succeeded()) { Swing.Montage_1P = Attack1P_A.Object; }
		if (Attack3P_A.Succeeded()) { Swing.Montage_3P = Attack3P_A.Object; }
		FirstSwingMontages.Montages.Add(Swing);
	}

	static ConstructorHelpers::FObjectFinder<UAnimMontage> Attack1P_B(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/StunSpearAttack_Right_02_Montage.StunSpearAttack_Right_02_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Shank1P_01(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_01_Montage.ShockShankAttack_01_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Shank1P_02(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_02_Montage.ShockShankAttack_02_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Shank1P_03(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_03_Montage.ShockShankAttack_03_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimMontage> Shank1P_04(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_04_Montage.ShockShankAttack_04_Montage"));

	const ConstructorHelpers::FObjectFinder<UAnimMontage>* SecondSwingFinders[] = {
		&Attack1P_B, &Shank1P_01, &Shank1P_02, &Shank1P_03, &Shank1P_04,
	};
	for (int32 i = 0; i < UE_ARRAY_COUNT(SecondSwingFinders); ++i)
	{
		if (!SecondSwingFinders[i]->Succeeded())
		{
			continue;
		}
		FFGWeightedEquipmentMontage Swing;
		Swing.Weight = 1.f;
		Swing.Montage_1P = SecondSwingFinders[i]->Object;
		// 3P : on alterne les deux tranchés troisième personne disponibles.
		UAnimMontage* Montage3P = (i % 2 == 0) ? Attack3P_B.Object : Attack3P_A.Object;
		if (Montage3P) { Swing.Montage_3P = Montage3P; }
		FirstSwingMontages.Montages.Add(Swing); // un seul pool : chaque coup pioche dedans
	}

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

	// Son de coupe : chargé une fois ici (LoadClass/LoadObject au BeginPlay, jamais
	// ConstructorHelpers hors constructeur).
	SwingSound = LoadObject<UAkAudioEvent>(nullptr,
		TEXT("/Game/WwiseAudio/Events/Equipment/RebarGun/Play_RebarGun_StunFire.Play_RebarGun_StunFire"));
	SecondSwingSound = LoadObject<UAkAudioEvent>(nullptr,
		TEXT("/Game/WwiseAudio/Events/Equipment/RebarGun/Play_RebarGun_Scatter_Fire.Play_RebarGun_Scatter_Fire"));

	// Bascule des dégâts sur la classe énergie VANILLA (celle de l'instance du Basher) :
	// elle porte les effets d'impact du jeu (étincelles, son) en plus du canal de dégâts.
	// LoadClass au BeginPlay (PAS ConstructorHelpers hors constructeur — crash au chargement).
	if (UClass* EnergyClass = LoadClass<UFGDamageType>(nullptr,
		TEXT("/Game/FactoryGame/-Shared/Blueprint/DamageTypes/BP_PointDamageType_Energy.BP_PointDamageType_Energy_C")))
	{
		UFGDamageType* EnergyDamage = NewObject<UFGDamageType>(this, EnergyClass);
		EnergyDamage->mDamageAmount = MeleeDamage;
		EnergyDamage->mShouldDamageDestructible = true;
		mDamageTypes.Empty();
		mDamageTypes.Add(EnergyDamage);
	}
}

void AHP_Katana::Multicast_PlaySwingEffects_Implementation(bool secondSwing)
{
	Super::Multicast_PlaySwingEffects_Implementation(secondSwing);

	// Un seul pool : chaque coup pioche une variante, quel que soit le flag de la base
	// (sa fenêtre de second coup est neutralisée dans le constructeur).
	FFGWeightedEquipmentMontage PickedMontage;
	PlayWeightedEquipmentMontage(FirstSwingMontages, PickedMontage);

	// Les deux events en alternance : rejouer le même trop vite se fait couper par son
	// limiteur d'instances Wwise.
	UAkAudioEvent* Sound = bNextSoundIsSecond && SecondSwingSound ? SecondSwingSound.Get() : SwingSound.Get();
	bNextSoundIsSecond = !bNextSoundIsSecond;
	if (Sound)
	{
		UAkGameplayStatics::PostAkEventAtLocation(GetWorld(), Sound, GetActorLocation(), GetActorRotation());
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
	// CADENCE : une attaque, cooldown fixe. Le clic pendant le cooldown n'existe pas —
	// sans ce garde-fou, dégâts et salves partiraient à la vitesse de la souris.
	if (action == EDefaultEquipmentAction::PrimaryFire && actionEvent == EDefaultEquipmentActionEvent::Pressed)
	{
		const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		if (Now < NextAllowedSwingTime)
		{
			return;
		}
		NextAllowedSwingTime = Now + AttackCooldown;
	}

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

	// Naissance DEVANT LE JOUEUR, à hauteur de poitrine, plein axe de visée — pas au bout
	// de la lame : pendant un swing la pointe part dans tous les sens et l'onde suivait.
	const FRotator AimRotation = Controller ? Controller->GetControlRotation() : OwnerPawn->GetActorRotation();
	const FVector SpawnLocation = OwnerPawn->GetActorLocation() + FVector(0.f, 0.f, 50.f) + AimRotation.Vector() * 100.f;

	// La vitesse du joueur (projetée sur la visée) s'ajoute à l'onde : en sprint ou en
	// zipline, sans ça, on rattrape sa propre salve et elle « passe derrière ».
	const float VelocityBoost = FMath::Max(0.f, FVector::DotProduct(OwnerPawn->GetVelocity(), AimRotation.Vector()));

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHP_SlashWave* Wave = World->SpawnActor<AHP_SlashWave>(AHP_SlashWave::StaticClass(), SpawnLocation, AimRotation, SpawnParams))
	{
		Wave->Init(Controller, WaveRange, WaveSpeed + VelocityBoost, WaveDamage, WaveHalfWidth);
	}
}

void AHP_Katana::SetFirstSwingMontage1P(UAnimMontage* Montage)
{
	if (FirstSwingMontages.Montages.Num() == 0)
	{
		FirstSwingMontages.Montages.AddDefaulted();
		FirstSwingMontages.Montages[0].Weight = 1.f;
	}
	// Une seule variante pendant la calibration : les entrées surnuméraires fausseraient
	// le test (le jeu tire au poids parmi elles).
	FirstSwingMontages.Montages.SetNum(1);
	FirstSwingMontages.Montages[0].Montage_1P = Montage;
}
