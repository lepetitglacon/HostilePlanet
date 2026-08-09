#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGWeapon.h"
#include "HP_PrecisionRifle.generated.h"

/**
 * Fusil de précision bolt-action avec lunette ACOG semi-réaliste (clic droit).
 *
 * Hérite de AFGWeapon et ajoute un mode visée « dans le tube » : une lunette 3D
 * assemblée en C++ depuis des meshes vanilla (tube = tuyau d'acier, réticule =
 * deux cylindres émissifs croisés), et pendant la visée l'œil est amené sur
 * l'axe optique par UHP_ScopeAlignComponent — réticule au centre de l'écran,
 * monde zoomé (FOV), impact sous le réticule (l'origine du tir est recalée sur
 * la vue, voir UHP_PrecisionRifleAmmo). Pas d'overlay 2D, pas de SceneCapture.
 *
 * Caractéristiques :
 *   - Magasin 1 balle (bolt-action)
 *   - Visée (clic droit maintenu) : œil dans la lunette, FOV à ScopeFOV,
 *     sensibilité souris proportionnelle au zoom, dispersion réduite
 *   - Sans visée : dispersion x3 (tir de hanche imprécis)
 *   - Montage de la lunette réglable en jeu : /hp rifle scope ...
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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// End AActor interface

	// Begin AFGWeapon interface
	virtual void Equip(AFGCharacterPlayer* character) override;
	virtual void UnEquip() override;
	virtual void UpdateDispersion(float DeltaSeconds) override;
	/** Le hook de RETOUR de tir du jeu — appelé serveur ET clients, c'est donc
	 *  le bon endroit pour le recul et la secousse (contrairement au tir
	 *  lui-même, qui ne part que côté autorité). */
	virtual void PlayFireEffect_Implementation(class UFGAmmoType* AmmoTypeObject) override;
	// End AFGWeapon interface

	/**
	 * Fait avancer le recul d'une frame. Appelé par UHP_ScopeAlignComponent, qui
	 * tick désormais tant que l'arme est équipée (et plus seulement en visée).
	 *
	 * Le recul est appliqué en DELTA sur la rotation de contrôle : la courbe part
	 * de zéro et y revient, donc le net est nul et la visée du joueur n'est pas
	 * volée. C'est aussi ce qui garde « réticule = impact » vrai, puisque le tir
	 * part de la caméra.
	 */
	void TickRecoil(float DeltaSeconds);

	// --- Réglage live du recul (/hp rifle recoil ...) ---------------------
	float GetRecoilPitch() const { return RecoilPitch; }
	float GetRecoilYaw() const { return RecoilYaw; }
	float GetRecoilDuration() const { return RecoilDuration; }
	float GetRecoilShake() const { return RecoilShake; }
	void SetRecoilPitch(float V) { RecoilPitch = FMath::Clamp(V, 0.0f, 20.0f); }
	void SetRecoilYaw(float V) { RecoilYaw = FMath::Clamp(V, 0.0f, 10.0f); }
	void SetRecoilDuration(float V) { RecoilDuration = FMath::Clamp(V, 0.02f, 1.0f); }
	void SetRecoilShake(float V) { RecoilShake = FMath::Clamp(V, 0.0f, 5.0f); }

	// Begin AFGEquipment interface
	virtual void HandleDefaultEquipmentActionEvent(
		EDefaultEquipmentAction action,
		EDefaultEquipmentActionEvent actionEvent) override;
	// End AFGEquipment interface

	/** Active le mode visée : aligne l'œil sur la lunette, zoome le FOV,
	 *  adapte la sensibilité. Caméra/sensibilité : joueur local uniquement. */
	void EnterScope();

	/** Désactive le mode visée : rend la pose à l'animation, le FOV et la
	 *  sensibilité au joueur. */
	void ExitScope();

	UFUNCTION(BlueprintPure, Category = "Scope")
	bool IsScoped() const { return mIsScoped; }

	/** Accès pour le composant d'alignement (tout l'alignement repose sur AimPoint). */
	USkeletalMeshComponent* GetRifleMesh() const { return RifleMeshComponent; }
	USceneComponent* GetAimPoint() const { return AimPointComponent; }

	/**
	 * Applique l'avancement de la transition de visée (0 = mains, 1 = œil dans la
	 * lunette). Appelé CHAQUE FRAME par UHP_ScopeAlignComponent, qui possède
	 * l'alpha : la pose de l'arme et le FOV avancent ainsi ensemble.
	 *
	 * POURQUOI LE FOV PASSE PAR ICI — UFGCameraModifierLimitFOV::SetTargetFOV()
	 * engage le zoom INSTANTANÉMENT (seul ResetTargetFOV a un fondu). On lui
	 * fournit donc un FOV déjà interpolé à chaque frame.
	 */
	void ApplyScopeBlend(float Alpha);

	/** Fin de la descente (alpha revenu à 0) : c'est là qu'on rend vraiment le
	 *  FOV au joueur, pas à l'instant du relâchement du clic droit. */
	void OnScopeBlendFinished();

	// --- Prise en main (/hp rifle grip ...) ------------------------------
	// AE_Rifle pose la main du personnage pour la géométrie du fusil VANILLA :
	// notre mesh n'ayant pas la même poignée, il faut pouvoir le décaler dans la
	// main. Même logique que le montage de lunette : on cale en jeu, puis on fige.
	FVector GetGripOffset() const { return GripOffset; }
	void SetGripOffset(const FVector& NewOffset);

	FRotator GetGripRotation() const { return GripRotation; }
	void SetGripRotation(const FRotator& NewRotation);

	/**
	 * FOV RÉELLEMENT rendu par la caméra, et avancement de la transition.
	 *
	 * Diagnostic : « la lunette paraît loin » a deux causes possibles et
	 * opposées — l'œil trop reculé (EyeDistance), ou le zoom qui ne s'applique
	 * pas du tout. Lire le FOV effectif les sépare en une ligne, au lieu de
	 * tâtonner à l'aveugle.
	 */
	float GetCurrentCameraFOV() const;
	float GetScopeBlendAlpha() const;

	/** Réglage live des durées de transition (/hp rifle scope in|out N). */
	float GetScopeBlendInTime() const;
	float GetScopeBlendOutTime() const;
	void SetScopeBlendInTime(float NewTime);
	void SetScopeBlendOutTime(float NewTime);

	// --- Réglage live du montage (/hp rifle scope ..., « les cheats d'abord ») ---
	// Le but : caler le montage visuellement en jeu, noter les valeurs, puis les
	// figer en dur ici (défauts des UPROPERTY) une fois le rendu bon.

	FVector GetScopeMountOffset() const { return ScopeMountOffset; }
	void SetScopeMountOffset(const FVector& NewOffset);

	FRotator GetScopeMountRotation() const { return ScopeMountRotation; }
	void SetScopeMountRotation(const FRotator& NewRotation);

	float GetScopeFOV() const { return ScopeFOV; }
	void SetScopeFOV(float NewFOV);

	float GetScopeEyeDistance() const;
	void SetScopeEyeDistance(float NewDistance);

	/**
	 * Change le mesh du tube de lunette à chaud (/hp rifle scope tube N).
	 *
	 * POURQUOI CE SÉLECTEUR : on ne peut PAS juger la géométrie d'un mesh vanilla
	 * depuis le disque (les .uasset sont binaires, seuls les noms sont lisibles).
	 * Premier essai : SM_SteelPipe_01, « tuyau en acier » — c'était en réalité le
	 * mesh de l'objet d'inventaire, un FAGOT DE TROIS TUYAUX, d'où trois ouvertures
	 * en jeu. Plutôt que de payer un ship de 35 min par candidat, on les embarque
	 * tous et on cycle en jeu jusqu'au bon.
	 *
	 * @return false si l'index est hors bornes ; OutLabel décrit toujours l'état.
	 */
	bool SetScopeTubeVariant(int32 Index, FString& OutLabel);

	/** Index courant + nombre de candidats, pour l'affichage de /hp rifle scope. */
	int32 GetScopeTubeVariant() const { return ScopeTubeVariant; }
	int32 GetScopeTubeVariantCount() const { return ScopeTubeMeshCandidates.Num(); }

protected:
	/** FOV en mode visée (défaut 30° ≈ zoom 3,7x depuis 90°). Plafond utile :
	 *  ~19° (6x) — au-delà le mesh 1P se déforme, voir la doc de conception. */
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
	 *  (utilisé au rechargement — garanti sur une arme à 1 balle).
	 *  Attaché à RifleMeshComponent : il suit l'alignement de visée tout seul. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<class USkeletalMeshComponent> MagazineMeshComponent;

	/** Assets de mesh empruntés au Rifle vanilla, chargés au BeginPlay
	 *  (pas dans le constructeur : le CDO est construit avant que le content
	 *  du jeu ne soit disponible). */
	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	TSoftObjectPtr<class USkeletalMesh> WeaponMeshAsset;

	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	TSoftObjectPtr<class USkeletalMesh> MagazineMeshAsset;

	// --- Lunette 3D assemblée depuis des meshes vanilla -----------------------
	// v1 sans Blender : importer un FBX exigerait l'éditeur ; on reste dans la
	// boucle « éditer le .cpp → Ship → relancer » en scalant des meshes du jeu.

	/** Racine du montage : posée sur le mesh de l'arme à ScopeMountOffset /
	 *  ScopeMountRotation. Son X+ est l'AXE OPTIQUE (vers l'avant). */
	UPROPERTY(VisibleAnywhere, Category = "Scope")
	TObjectPtr<class USceneComponent> ScopeMountComponent;

	/** Le tube : un tuyau d'acier vanilla (creux, ouvert aux deux bouts) scalé
	 *  aux dimensions d'une lunette. On regarde À TRAVERS, jamais dedans
	 *  (parois single-face vers l'extérieur). */
	UPROPERTY(VisibleAnywhere, Category = "Scope")
	TObjectPtr<class UStaticMeshComponent> ScopeTubeComponent;

	/** Réticule : deux cylindres fins croisés en + dans le tube, émissifs. */
	UPROPERTY(VisibleAnywhere, Category = "Scope")
	TObjectPtr<class UStaticMeshComponent> ReticleHComponent;

	UPROPERTY(VisibleAnywhere, Category = "Scope")
	TObjectPtr<class UStaticMeshComponent> ReticleVComponent;

	/** LE point de visée : centre de l'ouverture ARRIÈRE du tube (l'oculaire),
	 *  X+ vers l'avant le long de l'axe optique. Équivalent C++ du SOCKET_Aim
	 *  de la doc de conception : tout l'alignement de visée repose dessus. */
	UPROPERTY(VisibleAnywhere, Category = "Scope")
	TObjectPtr<class USceneComponent> AimPointComponent;

	/** L'alignement œil-lunette pendant la visée (tick TG_PostUpdateWork). */
	UPROPERTY(VisibleAnywhere, Category = "Scope")
	TObjectPtr<class UHP_ScopeAlignComponent> ScopeAlignComponent;

	/** Position du montage sur le mesh de l'arme (cm). Les axes de SK_Rifle_01
	 *  sont inconnus : valeur de départ « au-dessus du récepteur », à caler en
	 *  jeu via /hp rifle scope offset puis à figer ici. */
	// Centre de l'OCULAIRE du mesh custom, mesuré sous Blender sur l'ouverture
	// ARRIÈRE du tube (l'os `scope_aim` est au même endroit). Le mesh étant
	// modélisé canon vers +X, la rotation reste nulle : c'est tout l'intérêt
	// d'avoir modélisé aux bonnes conventions.
	//
	// ⚠️ À REMESURER à chaque retouche du modèle : ces valeurs viennent de la
	// géométrie, pas d'un choix. (Révision du 2026-08-09 : le tube retravaillé a
	// déplacé l'oculaire de (6, 0, 11.5) à (-6.71, 0, 8.93).)
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	FVector ScopeMountOffset = FVector(-6.71f, 0.0f, 8.93f);

	/** Orientation du montage (degrés), même logique de calage en jeu. */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	FRotator ScopeMountRotation = FRotator::ZeroRotator;

	/**
	 * true quand la lunette fait PARTIE du mesh de l'arme (cas du mesh custom).
	 *
	 * On saute alors tout l'assemblage de secours (tube + réticule + anneaux en
	 * meshes vanilla) : il ne servait qu'à avoir une optique sans passer par
	 * l'éditeur. Seuls restent le montage et le point de visée, qui positionnent
	 * l'œil. Le réticule est un SLOT DE MATÉRIAU du mesh, pas un objet séparé.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	bool bScopeIsPartOfWeaponMesh = true;

	// --- Recul ------------------------------------------------------------
	/** Cabrage vers le haut, en degrés, au sommet du recul. */
	UPROPERTY(EditDefaultsOnly, Category = "Recoil")
	float RecoilPitch = 2.2f;

	/** Écart latéral maximal (degrés), tiré au hasard à chaque coup — un recul
	 *  strictement vertical fait « mécanique ». */
	UPROPERTY(EditDefaultsOnly, Category = "Recoil")
	float RecoilYaw = 0.5f;

	/** Durée totale du cycle monter-redescendre (s). Bolt-action : lent. */
	UPROPERTY(EditDefaultsOnly, Category = "Recoil")
	float RecoilDuration = 0.22f;

	/** Amplitude de la secousse haute fréquence surimposée (degrés). */
	UPROPERTY(EditDefaultsOnly, Category = "Recoil")
	float RecoilShake = 0.35f;

	/** Décalage du mesh de l'arme DANS la main (cm et degrés), relatif au socket
	 *  hand_rSocket. Valeurs calées en jeu le 2026-08-09 via /hp rifle grip. */
	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	FVector GripOffset = FVector(25.0f, 2.0f, -6.0f);

	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	FRotator GripRotation = FRotator(0.0f, 0.0f, 10.0f);

	/** Matériaux du corps de l'arme (slot 0), empruntés au Rifle vanilla — 3P et
	 *  sa variante 1P (celle qui a le switch panini pour la vue première personne). */
	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	TSoftObjectPtr<class UMaterialInterface> BodyMaterialAsset;

	UPROPERTY(EditDefaultsOnly, Category = "Mesh")
	TSoftObjectPtr<class UMaterialInterface> BodyMaterial1pAsset;

	/** Longueur du tube (cm) et diamètre extérieur visés après scale. */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float ScopeTubeLength = 32.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float ScopeTubeOuterDiameter = 5.0f;

	/** Assets vanilla de la lunette (soft paths posés au constructeur,
	 *  LoadSynchronous au BeginPlay — même pattern que les meshes de l'arme). */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	TSoftObjectPtr<class UStaticMesh> ScopeTubeMeshAsset;

	/** Les candidats pour le corps de la lunette, cyclables en jeu
	 *  (voir SetScopeTubeVariant). Le [0] est celui posé au démarrage. */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	TArray<TSoftObjectPtr<class UStaticMesh>> ScopeTubeMeshCandidates;

	/** Index du candidat actuellement monté. */
	UPROPERTY(VisibleAnywhere, Category = "Scope")
	int32 ScopeTubeVariant = 0;

	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	TSoftObjectPtr<class UStaticMesh> ReticleBarMeshAsset;

	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	TSoftObjectPtr<class UMaterialInterface> ReticleMaterialAsset;

	/** Repli si le MID échoue : matériau rouge fixe du signal de train. */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	TSoftObjectPtr<class UMaterialInterface> ReticleMaterialFallbackAsset;

private:
	/** Charge les meshes vanilla, mesure le tube et pose toute la géométrie
	 *  de la lunette dans le repère du montage. Appelé au BeginPlay. */
	void BuildScopeAssembly();

	/** Applique GripOffset / GripRotation au mesh de l'arme. Appelé à l'Equip et
	 *  à chaque réglage live. */
	void ApplyGripTransform();

	/** Le MID émissif du réticule (rouge-orangé). Utilisé soit sur les barres de
	 *  l'assemblage de secours, soit sur le slot 1 du mesh custom. */
	class UMaterialInterface* CreateReticleMaterial();

	/** Pose les matériaux du mesh custom : slot 0 le corps, slot 1 le réticule
	 *  émissif — plus la table 1P, qui doit avoir AUTANT D'ENTRÉES QUE DE SLOTS,
	 *  sinon le remap première personne ne s'applique pas du tout. */
	void ApplyCustomMeshMaterials();

	/** Rend le FOV au joueur (fondu du modificateur, ou déverrouillage du repli).
	 *  Séparé d'ExitScope : la sortie de visée est désormais PROGRESSIVE, le FOV
	 *  ne doit être rendu qu'à la fin de la descente — sauf arrachage
	 *  (déséquipement, mort), où il faut le rendre sur-le-champ. */
	void ReleaseScopeCamera();

	bool mIsScoped = false;

	/** Temps écoulé dans le cycle de recul, et l'offset DÉJÀ appliqué à la
	 *  rotation de contrôle — c'est en retirant cet offset qu'on garantit un net
	 *  nul en fin de cycle. */
	float mRecoilElapsed = -1.0f;
	float mRecoilRandomYaw = 0.0f;
	float mRecoilAppliedPitch = 0.0f;
	float mRecoilAppliedYaw = 0.0f;

	/** FOV du joueur juste avant la visée (pour le ratio de sensibilité). */
	float mPreScopeFOV = 90.0f;

	/** Sensibilité souris sauvegardée à l'entrée en visée (axe X — mono-axe
	 *  acceptable en v1, SetMouseSensitivity règle les deux axes ensemble). */
	float mSavedSensitivityX = 0.0f;
	bool mSensitivityScaled = false;

	/** true si on est retombé sur SetFOV/UnlockFOV (LimitFOV indisponible). */
	bool mUsedDirectFOVLock = false;

	/** Le modificateur de FOV appartient au CameraManager du joueur : on garde
	 *  des refs faibles pour restaurer/retirer même si l'instigator a disparu. */
	TWeakObjectPtr<class UFGCameraModifierLimitFOV> mScopeFOVModifier;
	TWeakObjectPtr<class APlayerCameraManager> mScopeCameraManager;
	TWeakObjectPtr<class AFGPlayerControllerBase> mScopedController;
};
