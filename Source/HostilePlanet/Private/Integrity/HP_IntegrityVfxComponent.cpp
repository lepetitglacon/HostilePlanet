#include "Integrity/HP_IntegrityVfxComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Interrupteur global. Statique et non UPROPERTY : purement cosmetique, rien a sauvegarder. */
	bool GHPIntegrityVfxEnabled = true;

	/** Assets empruntes au jeu, resolus UNE fois au premier constructeur. */
	UStaticMesh* GSmokeMesh = nullptr;
	UMaterialInterface* GSmokeMaterial = nullptr;
}

UHP_IntegrityVfxComponent::UHP_IntegrityVfxComponent()
{
	// Aucun tick : c'est le subsystem qui allume et eteint, depuis une boucle unique.
	PrimaryComponentTick.bCanEverTick = false;

	// ⚠️ ConstructorHelpers UNIQUEMENT ici. Le plan de fumee du generateur biomasse et son materiau :
	// deux assets du jeu, aucun a produire.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SmokeMesh(
		TEXT("/Game/FactoryGame/VFX/Mesh/SM_SmokePlane_01.SM_SmokePlane_01"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SmokeMaterial(
		TEXT("/Game/FactoryGame/VFX/Factory/Generator_Biomass/MI_BiomassSmoke.MI_BiomassSmoke"));
	if (SmokeMesh.Succeeded())     { GSmokeMesh = SmokeMesh.Object; }
	if (SmokeMaterial.Succeeded()) { GSmokeMaterial = SmokeMaterial.Object; }
}

bool UHP_IntegrityVfxComponent::IsEnabledGlobally()
{
	return GHPIntegrityVfxEnabled;
}

void UHP_IntegrityVfxComponent::SetEnabledGlobally(bool bEnabled)
{
	GHPIntegrityVfxEnabled = bEnabled;
}

UHP_IntegrityVfxComponent* UHP_IntegrityVfxComponent::Find(const AActor* Building)
{
	return Building ? Building->FindComponentByClass<UHP_IntegrityVfxComponent>() : nullptr;
}

UHP_IntegrityVfxComponent* UHP_IntegrityVfxComponent::FindOrAdd(AActor* Building)
{
	if (!IsValid(Building) || !GHPIntegrityVfxEnabled)
	{
		return nullptr;
	}

	if (UHP_IntegrityVfxComponent* Existing = Find(Building))
	{
		return Existing;
	}

	// Attache en code, comme le composant de sante : un batiment intact n'a RIEN.
	UHP_IntegrityVfxComponent* Component = NewObject<UHP_IntegrityVfxComponent>(Building);
	Component->RegisterComponent();
	return Component;
}

void UHP_IntegrityVfxComponent::OnRegister()
{
	Super::OnRegister();
	BuildComponents();
}

void UHP_IntegrityVfxComponent::BuildComponents()
{
	AActor* Building = GetOwner();
	USceneComponent* Root = Building ? Building->GetRootComponent() : nullptr;
	if (!Root || SmokePlane)
	{
		return;
	}

	// LE PANACHE EST POSE AU-DESSUS DU BATIMENT, calcule depuis sa boite englobante : une fonderie
	// et une fondation n'ont pas la meme hauteur, et une fumee qui sort du sol ne dit rien.
	FVector Origin, Extent;
	Building->GetActorBounds(/*bOnlyCollidingComponents=*/false, Origin, Extent);
	const float TopOffset = FMath::Max(Extent.Z, 100.f);

	SmokePlane = NewObject<UStaticMeshComponent>(Building);
	SmokePlane->SetupAttachment(Root);
	SmokePlane->SetRelativeLocation(FVector(0.f, 0.f, TopOffset));
	SmokePlane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SmokePlane->SetGenerateOverlapEvents(false);
	SmokePlane->SetCastShadow(false);
	SmokePlane->SetMobility(EComponentMobility::Movable);
	if (GSmokeMesh)
	{
		SmokePlane->SetStaticMesh(GSmokeMesh);
	}
	if (GSmokeMaterial)
	{
		SmokePlane->SetMaterial(0, GSmokeMaterial);
	}
	SmokePlane->RegisterComponent();

	// La lueur : ce qui rend le degat lisible de nuit, quand la fumee ne se detache plus du ciel.
	Glow = NewObject<UPointLightComponent>(Building);
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, TopOffset * 0.5f));
	Glow->SetMobility(EComponentMobility::Movable);
	Glow->SetLightColor(FLinearColor(1.f, 0.45f, 0.15f)); // orange braise
	Glow->SetAttenuationRadius(600.f);
	Glow->SetCastShadows(false);
	Glow->SetIntensity(0.f);
	Glow->RegisterComponent();

	SetEffectActive(false);
}

void UHP_IntegrityVfxComponent::SetEffectActive(bool bNewActive)
{
	bActive = bNewActive && GHPIntegrityVfxEnabled;

	if (SmokePlane)
	{
		SmokePlane->SetVisibility(bActive, /*bPropagateToChildren=*/true);
	}
	if (Glow)
	{
		Glow->SetVisibility(bActive, true);
		if (!bActive)
		{
			Glow->SetIntensity(0.f);
		}
	}
}

void UHP_IntegrityVfxComponent::ApplyIntegrity(float Integrity)
{
	if (!bActive)
	{
		return;
	}

	// 100 % -> rien ; 0 % -> plein. La courbe est lineaire sur le MANQUE, pour qu'une machine a
	// peine touchee ne fume pas comme une epave.
	const float Damage = FMath::Clamp(1.f - Integrity, 0.f, 1.f);

	if (SmokePlane)
	{
		// Le panache grossit avec les degats : lisible de loin sans etre envahissant a 90 %.
		const float Scale = FMath::Lerp(0.6f, 2.2f, Damage);
		SmokePlane->SetRelativeScale3D(FVector(Scale));
	}
	if (Glow)
	{
		Glow->SetIntensity(FMath::Lerp(0.f, 2500.f, Damage));
	}
}
