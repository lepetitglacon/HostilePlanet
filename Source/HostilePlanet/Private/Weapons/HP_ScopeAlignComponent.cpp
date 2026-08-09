#include "Weapons/HP_ScopeAlignComponent.h"
#include "Weapons/HP_PrecisionRifle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "FGCharacterPlayer.h"
#include "GameFramework/PlayerController.h"

UHP_ScopeAlignComponent::UHP_ScopeAlignComponent()
{
	// APRÈS l'animation des bras, sinon elle écrase la pose qu'on écrit ici.
	// Tick coupé par défaut : il ne tourne que pendant la transition et la visée.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UHP_ScopeAlignComponent::SetEyeDistance(float NewDistance)
{
	EyeDistance = FMath::Clamp(NewDistance, 12.0f, 60.0f);
}

void UHP_ScopeAlignComponent::SetBlendInTime(float NewTime)
{
	// 0 serait un épaulé instantané — précisément ce qu'on corrige ici.
	BlendInTime = FMath::Clamp(NewTime, 0.02f, 2.0f);
}

void UHP_ScopeAlignComponent::SetBlendOutTime(float NewTime)
{
	BlendOutTime = FMath::Clamp(NewTime, 0.02f, 2.0f);
}

void UHP_ScopeAlignComponent::StartAlign()
{
	const AHP_PrecisionRifle* Rifle = Cast<AHP_PrecisionRifle>(GetOwner());
	USkeletalMeshComponent* RifleMesh = Rifle ? Rifle->GetRifleMesh() : nullptr;
	if (!RifleMesh)
	{
		return;
	}

	// La pose d'origine n'est capturée QUE si on part vraiment des mains : si on
	// re-vise alors que la descente n'est pas finie, le mesh porte déjà une pose
	// écrite par nous et la sauvegarder figerait l'arme en position de visée.
	if (!bAligning)
	{
		mSavedRelativeTransform = RifleMesh->GetRelativeTransform();
	}

	bAligning = true;
	mTargetAlpha = 1.0f;
	SetComponentTickEnabled(true);
}

void UHP_ScopeAlignComponent::SetEquipped(bool bEquipped)
{
	// Le tick porte DEUX choses : la transition de visée et le recul. Le recul
	// devant marcher en tir de hanche, le tick tourne tant que l'arme est en main.
	SetComponentTickEnabled(bEquipped);

	if (!bEquipped)
	{
		bAligning = false;
		mAlpha = 0.0f;
		mTargetAlpha = 0.0f;
	}
}

void UHP_ScopeAlignComponent::StopAlign()
{
	if (!bAligning)
	{
		return;
	}

	// On ne coupe RIEN ici : le tick redescend l'alpha jusqu'à 0, restaure la
	// pose et se désactive lui-même. Couper maintenant ferait revenir l'arme
	// d'un coup — exactement le défaut qu'on corrige.
	mTargetAlpha = 0.0f;
}

FTransform UHP_ScopeAlignComponent::ComputeHipWorldTransform(const USkeletalMeshComponent* RifleMesh) const
{
	// Convention UE : Enfant_monde = Relatif * Parent_monde. Le parent, ici,
	// c'est le SOCKET de la main sur le mesh 1P du joueur — pas le composant nu.
	if (const USceneComponent* Parent = RifleMesh->GetAttachParent())
	{
		const FName SocketName = RifleMesh->GetAttachSocketName();
		const FTransform ParentWorld = (SocketName != NAME_None)
			? Parent->GetSocketTransform(SocketName, RTS_World)
			: Parent->GetComponentTransform();

		return mSavedRelativeTransform * ParentWorld;
	}

	// Arme non attachée (ne devrait pas arriver une fois équipée) : la pose
	// sauvegardée est alors déjà une pose monde.
	return mSavedRelativeTransform;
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

	// Le recul vit sa vie qu'on soit en visée ou non : il doit donc passer AVANT
	// toutes les sorties anticipées ci-dessous.
	Rifle->TickRecoil(DeltaTime);

	// Hors transition et hors visée, il n'y a plus rien à faire.
	if (!bAligning)
	{
		return;
	}

	USkeletalMeshComponent* RifleMesh = Rifle->GetRifleMesh();
	USceneComponent* AimPoint = Rifle->GetAimPoint();
	if (!RifleMesh || !AimPoint)
	{
		return;
	}

	// --- Avancement de la transition ------------------------------------
	// Montée et descente ont des durées DIFFÉRENTES : on épaule posément, on
	// relâche vite (sans que ce soit instantané pour autant).
	const float Duration = (mTargetAlpha > mAlpha) ? BlendInTime : BlendOutTime;
	const float Step = (Duration > KINDA_SMALL_NUMBER) ? (DeltaTime / Duration) : 1.0f;
	mAlpha = FMath::Clamp(
		mAlpha + FMath::Sign(mTargetAlpha - mAlpha) * Step,
		0.0f, 1.0f);

	// Lissage aux deux extrémités (smoothstep) : un alpha linéaire donne des
	// départs et des arrêts secs, très visibles sur une arme tenue en main.
	const float Eased = mAlpha * mAlpha * (3.0f - 2.0f * mAlpha);

	// Le FOV suit le MÊME alpha que la pose : le zoom et le geste d'épaulé
	// arrivent ensemble, c'est ce qui rend la visée crédible.
	Rifle->ApplyScopeBlend(Eased);

	// --- Fin de la descente : on rend tout à l'animation ------------------
	if (mAlpha <= 0.0f && mTargetAlpha <= 0.0f)
	{
		RifleMesh->SetRelativeTransform(mSavedRelativeTransform);
		bAligning = false;
		// On NE coupe PAS le tick : il porte aussi le recul, qui doit fonctionner
		// en tir de hanche. C'est UnEquip qui l'arrête.
		Rifle->OnScopeBlendFinished();
		return;
	}

	// --- Pose de l'arme ---------------------------------------------------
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
	const FTransform ScopedWorld = AimRel.Inverse() * EyeOffset * CamWorld;

	// Interpolation mains -> visée. La pose de hanche est RECONSTRUITE depuis la
	// pose relative sauvegardée : on ne peut pas la relire sur le composant, on y
	// a déjà écrit à la frame précédente.
	FTransform Blended;
	Blended.Blend(ComputeHipWorldTransform(RifleMesh), ScopedWorld, Eased);

	RifleMesh->SetWorldTransform(Blended);
}
