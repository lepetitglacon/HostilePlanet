#pragma once

#include "CoreMinimal.h"
#include "Creature/FGCreature.h"
#include "HP_Creature.generated.h"

/**
 * Une créature qui n'appartient à aucun spawner et que le moteur ne doit pas effacer.
 *
 * LE PROBLÈME EXACT. Les créatures d'assaut sont spawnées en code
 * (`AHP_SiegeSubsystem::SpawnAssaultCreature`), sans `AFGCreatureSpawner`. Or le jeu appelle ça un
 * ORPHELIN et l'a prévu : `AFGCreature` porte un `mKillOrphanHandle`, commenté dans le header du jeu
 * « Timer handle used for killing orphan creatures ( orphan = missing a reference to a spawner ) ».
 * Une créature de mod est donc, par construction, sur une liste de condamnées — et elle disparaît
 * sans que rien ne le signale.
 *
 * Deux leviers publics, et ce sont les seuls :
 *
 *   - `SetIsPersistent(true)` — `mIsPersistent` est LE drapeau anti-despawn du jeu. Le
 *     `AFGCreatureSubsystem` tient trois listes séparées (`mAllCreatures`,
 *     `mAllPersistentCreatures`, `mPersistentCreaturesPendingReactivation` — cette dernière
 *     commentée « waiting for level streaming ») : une persistante n'est pas effacée au
 *     déchargement d'une cellule, elle est mise en attente de réactivation.
 *   - `ClearKillOrphanTimer()` — désamorce le timer ci-dessus. Le jeu s'en sert quand un spawner
 *     « se recouple » avec sa créature ; nous n'avons pas de spawner, donc on désamorce à la main.
 *
 * ⚠️ POURQUOI CETTE CLASSE N'EST PAS LE VÉHICULE DE LA CORRECTION, ET POURQUOI LE TRAVAIL VIT DANS
 * `EnsurePersistent()`. Les créatures qu'on fait naître aujourd'hui sont des `Char_Hog_C`, un
 * **Blueprint du jeu**. On ne peut pas glisser une classe C++ sous un Blueprint existant sans le
 * reparenter, c'est-à-dire sans modifier un asset du jeu — ce que le mod s'interdit. Le traitement
 * est donc dans une fonction STATIQUE, applicable à n'importe quelle `AFGCreature` quelle que soit
 * sa classe, et cette classe de base ne fait que l'appeler pour les créatures qui, un jour, seront
 * les nôtres (v0.5, créatures custom héritant d'ici).
 *
 * ⚠️ CE QUE LE MODÈLE DES VÉHICULES NE DONNE PAS. `AFGVehicle` bascule entre simulation complète et
 * simulation numérique (`mIsSimulated`, `SetSimulated`, `UpdateVehicleSimulationState`, et le hook
 * `OnIsSimulatedChanged()` fait pour être surchargé). **Rien de comparable n'existe côté créature** :
 * pas de `mIsSimulated`, pas de mode allégé, et `AFGCharacterBase` n'implémente même pas
 * `IFGSignificanceInterface`. La forme du modèle reste la bonne — dégrader au lieu de faire
 * disparaître — mais elle est déjà appliquée un cran au-dessus, par la vague elle-même
 * (`AHP_Wave`) : c'est ELLE qui remplace six créatures par quelques nombres quand personne ne
 * regarde. Reconstruire un mode simulé par créature ferait le même travail deux fois.
 *
 * ⚠️ CE QUI N'EST PAS PROUVÉ. Les stubs SML du dépôt ont des corps VIDES : `DespawnCreaturesInlevel`,
 * `ManageCreatures`, `RegisterCreature`, `IsReadyToDespawn` ne montrent aucun comportement. Tout ce
 * qui précède est déduit de signatures, de noms de membres et de commentaires du header. On ne sait
 * notamment PAS si une créature spawnée sans spawner est seulement enregistrée auprès du subsystem,
 * ni à quel moment le timer orphelin s'arme. D'où le ré-assertion périodique dans
 * `UHP_HogLikeBuildableAttackComponent` plutôt qu'un unique appel au spawn : si le timer est armé plus tard, un seul
 * appel ne suffirait pas, et on n'a aucun moyen de le vérifier autrement qu'en jeu.
 */
UCLASS()
class HOSTILEPLANET_API AHP_Creature : public AFGCreature
{
	GENERATED_BODY()

public:
	/**
	 * Met une créature hors de portée du despawn moteur. Idempotent, bon marché, sûr sur nullptr.
	 *
	 * Statique et prenant une `AFGCreature` quelconque : c'est ce qui permet de l'appliquer aux
	 * `Char_Hog_C` du jeu, qu'on ne peut pas faire hériter d'ici (voir l'en-tête de classe).
	 *
	 * ⚠️ NE FAIT RIEN TANT QUE `SetPersistenceEnabled(true)` N'A PAS ÉTÉ APPELÉ (voir plus bas).
	 */
	static void EnsurePersistent(AFGCreature* Creature);

	/**
	 * Interrupteur de la persistance. ÉTEINT PAR DÉFAUT (2026-08-07).
	 *
	 * POURQUOI ÉTEINDRE UN MÉCANISME QU'ON A ÉCRIT EXPRÈS — parce qu'il a coûté DEUX crashes en une
	 * journée, et qu'il repose entièrement sur des suppositions. Tout ce que l'en-tête de classe
	 * décrit est déduit de signatures et de commentaires : les corps SML de `SetIsPersistent`,
	 * `ClearKillOrphanTimer` et de tout le cycle de despawn sont VIDES. On ne sait ni ce que ces
	 * appels déclenchent réellement, ni quand.
	 *
	 *   1. appelé depuis `PostLoadGame`, il plantait le chargement de toute sauvegarde ;
	 *   2. déplacé dans la ré-assertion périodique de `UHP_HogLikeBuildableAttackComponent::UpdateSiege`, il apparaît
	 *      dans la pile du crash au premier tour de boucle sur une partie rechargée.
	 *
	 * Un mécanisme dont on ne peut pas prédire l'effet et qui plante ne se corrige pas à l'aveugle :
	 * il s'éteint, et on va chercher ce qu'il fait vraiment (#68, qui existe exactement pour ça).
	 * `/siege persist on` le rallume pour reproduire à la demande.
	 *
	 * CE QUE ÇA COÛTE tant que c'est éteint : les créatures d'assaut redeviennent des orphelines aux
	 * yeux du jeu, donc susceptibles d'être effacées à distance. C'est le comportement d'avant la
	 * persistance — gênant, jamais fatal. Et #73 le rendra caduc : le director ré-absorbera ses mobs
	 * avant que le moteur n'ait l'occasion de les effacer.
	 */
	static void SetPersistenceEnabled(bool bEnabled);

	static bool IsPersistenceEnabled();

protected:
	virtual void BeginPlay() override;
};
