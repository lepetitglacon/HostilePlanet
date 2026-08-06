#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_DevUnlockSubsystem.generated.h"

/**
 * Donne au joueur l'accès à TOUS les schematics du mod, au chargement du monde.
 *
 * LE PROBLÈME QU'IL RÈGLE — enregistrer un schematic dans le GameWorldModule ne le débloque pas.
 * Un `EST_Custom` n'appartient à aucun arbre de milestone, donc **rien ne le donne jamais** : la
 * recette reste verrouillée et le bâtiment n'apparaît nulle part dans le menu de construction.
 * Symptôme vécu : « je ne trouve pas le nid ». La tourelle s'en était sortie avec un
 * `/turret unlock` à taper à la main — une rustine par bâtiment, à réécrire à chaque nouveau,
 * et à oublier une fois sur deux.
 *
 * POURQUOI PAR DÉCOUVERTE ET PAS PAR LISTE — on ramasse toutes les sous-classes de `UFGSchematic`
 * déclarées dans le module HostilePlanet. Un nouveau bâtiment est donc débloqué du seul fait
 * d'exister : aucune liste à tenir, donc aucune liste à oublier de mettre à jour. C'est
 * exactement le genre d'entretien manuel qui produit le bug qu'on vient d'avoir.
 *
 * ⚠️ C'EST UN OUTIL DE DÉV. La vraie progression (milestones, coûts, tiers) est une carte par
 * bâtiment — #58 pour la chaîne des tourelles. Quand elle arrivera, on coupe
 * `bAutoUnlockModSchematics` et les schematics repassent par l'arbre de recherche.
 */
UCLASS()
class HOSTILEPLANET_API AHP_DevUnlockSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Débloquer automatiquement tout le contenu du mod au chargement ?
	 * Non sauvegardé : c'est un réglage de dév, pas un état de partie.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Dev")
	bool bAutoUnlockModSchematics = true;

	/** Débloque maintenant. Renvoie le nombre de schematics effectivement donnés. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Dev")
	int32 UnlockAllModSchematics();

protected:
	virtual void BeginPlay() override;

private:
	FTimerHandle UnlockTimerHandle;
};
