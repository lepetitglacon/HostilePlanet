#include "Weapons/HP_ScopeAlignComponent.h"
#include "Weapons/HP_PrecisionRifle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "FGCharacterPlayer.h"
#include "GameFramework/PlayerController.h"

UHP_ScopeAlignComponent::UHP_ScopeAlignComponent()
{
	// APRÈS l'animation des bras, sinon elle écrase la pose qu'on écrit ici.
	// Tick coupé par défaut : il ne tourne que pendant la visée (StartAlign).
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UHP_ScopeAlignComponent::SetEyeDistance(float NewDistance)
{
	EyeDistance = FMath::Clamp(NewDistance, 12.0f, 60.0f);
}

void UHP_ScopeAlignComponent::StartAlign()
{
	if (bAligning)
	{
		return;
	}

	const AHP_PrecisionRifle* Rifle = Cast<AHP_PrecisionRifle>(GetOwner());
	USkeletalMeshComponent* RifleMesh = Rifle ? Rifle->GetRifleMesh() : nullptr;
	if (!RifleMesh)
	{
		return;
	}

	// La pose d'origine est RELATIVE (au socket de la main) : c'est elle qu'on
	// rend à l'animation à la sortie de visée.
	mSavedRelativeTransform = RifleMesh->GetRelativeTransform();
	bAligning = true;
	SetComponentTickEnabled(true);
}

void UHP_ScopeAlignComponent::StopAlign()
{
	if (!bAligning)
	{
		return;
	}

	bAligning = false;
	SetComponentTickEnabled(false);

	const AHP_PrecisionRifle* Rifle = Cast<AHP_PrecisionRifle>(GetOwner());
	if (USkeletalMeshComponent* RifleMesh = Rifle ? Rifle->GetRifleMesh() : nullptr)
	{
		RifleMesh->SetRelativeTransform(mSavedRelativeTransform);
	}
}

void UHP_ScopeAlignComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AHP_PrecisionRifle* Rifle = Cast<AHP_PrecisionRifle>(GetOwner());
	if (!Rifle)
	{
		return;
	}

	USkeletalMeshComponent* RifleMesh = Rifle->GetRifleMesh();
	USceneComponent* AimPoint = Rifle->GetAimPoint();
	if (!RifleMesh || !AimPoint)
	{
		return;
	}

	// Purement visuel et local : on n'aligne que pour le joueur local, en vue
	// première personne (en 3P la caméra n'est pas dans la tête, ça n'a pas de sens).
	if (!Rifle->IsLocalInstigator() || Rifle->GetInstigatorCameraMode() != ECameraMode::ECM_FirstPerson)
	{
		return;
	}

	const AFGCharacterPlayer* Character = Rifle->GetInstigatorCharacter();
	const APlayerController* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}

	// POV réellement rendu (post-modificateurs de caméra). C'est celui de la frame
	// précédente, mais on le rattrape à chaque tick : imperceptible.
	const FMinimalViewInfo& POV = PC->PlayerCameraManager->GetCameraCacheView();
	const FTransform CamWorld(POV.Rotation, POV.Location);

	// Convention UE : Enfant_monde = Relatif * Parent_monde.
	// On veut AimPoint_monde = [EyeDistance devant la caméra, dans ses axes], soit
	// AimRel * Mesh_monde = EyeOffset * Cam_monde, d'où :
	//   Mesh_monde = AimRel⁻¹ * EyeOffset * Cam_monde
	// AimRel est recalculée au tick : le réglage live du montage (/hp rifle scope)
	// est pris en compte immédiatement, et c'est un calcul trivial.
	const FTransform AimRel =
		AimPoint->GetComponentTransform().GetRelativeTransform(RifleMesh->GetComponentTransform());
	const FTransform EyeOffset(FVector(EyeDistance, 0.0f, 0.0f));
	const FTransform MeshWorld = AimRel.Inverse() * EyeOffset * CamWorld;

	RifleMesh->SetWorldTransform(MeshWorld);
}
