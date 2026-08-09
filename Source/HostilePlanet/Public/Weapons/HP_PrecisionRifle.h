#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGWeapon.h"
#include "HP_PrecisionRifle.generated.h"

/**
 * Fusil de précision bolt-action avec viseur (clic droit).
 *
 * Hérite de AFGWeapon et ajoute un mode visée qui réduit le FOV
 * et la dispersion. Tir projectile via les munitions UHP_PrecisionRifleAmmo.
 *
 * Caractéristiques :
 *   - Magasin 1 balle (bolt-action)
 *   - Visée (clic droit maintenu) : baisse le FOV à ScopeFOV, réduit la dispersion
 *   - Sans visée : dispersion x3 (tir de hanche imprécis)
 */
UCLASS()
class HOSTILEPLANET_API AHP_PrecisionRifle : public AFGWeapon
{
	GENERATED_BODY()

public:
	AHP_PrecisionRifle();

	/**
	 * Met le fusil et ses munitions dans l'inventaire du joueur (commande /hp rifle).
	 * Si l'inventaire principal refuse, retombe sur le slot de main (ce qui equipe
	 * l'arme directement). Dans les deux cas c'est le jeu qui fait le pipeline.
	 *
	 * @param OutMessage compte-rendu a afficher dans le chat : ou est passe le
	 *                   fusil, ou pourquoi ca a echoue (autorisation / place /
	 *                   autorite reseau). Renseigne dans les deux cas.
	 * @return false si le fusil n'a pu etre place nulle part.
	 */
	static bool GiveTo(class AFGCharacterPlayer* Player, FString& OutMessage);

	// Begin AActor interface
	virtual void BeginPlay() override;
	// End AActor interface

	// Begin AFGWeapon interface
	virtual void Equip(AFGCharacterPlayer* character) override;
	virtual void UnEquip() override;
	virtual void UpdateDispersion(float DeltaSeconds) override;
	// End AFGWeapon interface

	// Begin AFGEquipment interface
	virtual void HandleDefaultEquipmentActionEvent(
		EDefaultEquipmentAction action,
		EDefaultEquipmentActionEvent actionEvent) override;
	// End AFGEquipment interface

	/** Active le mode visée : réduit le FOV et applique le bonus de précision. */
	void EnterScope();

	/** Désactive le mode visée : restaure le FOV par défaut. */
	void ExitScope();

	UFUNCTION(BlueprintPure, Category = "Scope")
	bool IsScoped() const { return mIsScoped; }

protected:
	/** FOV en mode visée (défaut 30°, champ étroit). */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float ScopeFOV = 30.0f;

	/** Multiplicateur de dispersion quand on N'EST PAS en visée.
	 *  1.0 = dispersion de base des munitions, 3.0 = tir de hanche imprécis. */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float UnscopedDispersionMultiplier = 3.0f;

	/** Multiplicateur de dispersion quand on est en visée.
	 *  0.2 = 5x plus précis que la dispersion de base. */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float ScopedDispersionMultiplier = 0.2f;

	/**
	 * Mesh de l'arme.
	 *
	 * AFGWeapon::mWeaponMesh est documenté « Set it in construction script of BP » :
	 * le jeu compte sur le Blueprint pour le remplir et ne le crée JAMAIS en C++.
	 * Comme on est full C++ sans Blueprint, il restait nul et AFGWeapon::Equip
	 * plantait dessus (EXCEPTION_ACCESS_VIOLATION à l'offset 0x170).
	 * On crée donc le composant ici et on le branche sur mWeaponMesh.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<class USkeletalMeshComponent> RifleMeshComponent;

	/** Idem pour mCurrentMagazineMesh, que le jeu attend aussi du Blueprint
	 *  (utilisé au rechargement — garanti sur une arme à 1 balle). */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<class USkeletalMeshComponent> MagazineMeshComponent;

	/** Assets de mesh empruntés au Rifle vanilla, chargés au BeginPlay
	 *  (pas dans le constructeur : le CDO est construit avant que le content
	 *  du jeu ne soit disponible). */
	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	TSoftObjectPtr<class USkeletalMesh> WeaponMeshAsset;

	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	TSoftObjectPtr<class USkeletalMesh> MagazineMeshAsset;

private:
	bool mIsScoped = false;
	float mDefaultFOV = 90.0f;
};
