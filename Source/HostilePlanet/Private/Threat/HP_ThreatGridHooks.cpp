#include "Threat/HP_ThreatGridHooks.h"

#include "Threat/HP_ThreatSubsystem.h"

#include "FGBuildableSubsystem.h"
#include "Buildables/FGBuildable.h"
#include "Patching/NativeHookManager.h"

/**
 * Grille de menace : mise à jour incrémentale (carte #17).
 *
 * CE QUE ÇA REMPLACE — `ComputeBreakdown()` appelait `GetAllBuildablesRef().Num()` toutes les
 * RecomputeInterval, et le premier jet de la grille rescannait de même TOUS les bâtiments. C'est
 * acceptable en début de partie et intenable à 20 000 : un coût qui grandit avec l'usine, payé en
 * boucle pour apprendre le plus souvent que rien n'a changé. Ici le coût suit le nombre de
 * CHANGEMENTS — poser une machine touche une cellule, en O(1).
 *
 * POURQUOI DES HOOKS ET PAS UN DELEGATE — le jeu n'expose aucun événement « un buildable est
 * apparu ». `AFGBuildableSubsystem::AddBuildable` / `RemoveBuildable` sont les deux points de
 * passage obligés, et le hooking natif de SML est fait pour ça. Les deux sont publiques : pas
 * besoin de déclaration `friend` ni d'AccessTransformer.
 *
 * HOOKS *AFTER* — on veut l'état APRÈS que le jeu a fait son travail, et on ne veut surtout pas
 * pouvoir annuler l'ajout d'un bâtiment par accident. Un hook « after » ne peut rien casser dans
 * le jeu : au pire notre grille est fausse, jamais l'usine du joueur.
 */
void HP_RegisterThreatGridHooks()
{
	// La doc SML est formelle : poser des hooks au temps de l'éditeur a un comportement
	// imprévisible et peut empêcher l'éditeur de s'ouvrir — au point qu'il faille éditer le code
	// depuis l'extérieur pour s'en sortir. `if (!WITH_EDITOR)` plutôt qu'un `#if` : les erreurs
	// de compilation restent visibles en build éditeur au lieu de n'apparaître qu'en Shipping.
	if (!WITH_EDITOR)
	{
		SUBSCRIBE_METHOD_AFTER(AFGBuildableSubsystem::AddBuildable,
			[](AFGBuildableSubsystem* Self, AFGBuildable* Buildable)
			{
				// `Self` porte le contexte de monde : indispensable, un hook natif est global au
				// processus et peut donc être appelé pour n'importe quel monde (PIE, serveur).
				if (AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(Self))
				{
					Threat->OnBuildableAdded(Buildable);
				}
				// Subsystem absent = on est appelé pendant le chargement, avant que l'acteur
				// singleton n'existe. Ce n'est pas une perte : son BeginPlay fait un RebuildGrid()
				// complet, qui rattrape tout ce qui a été posé avant lui.
			});

		SUBSCRIBE_METHOD_AFTER(AFGBuildableSubsystem::RemoveBuildable,
			[](AFGBuildableSubsystem* Self, AFGBuildable* Buildable)
			{
				if (AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(Self))
				{
					Threat->OnBuildableRemoved(Buildable);
				}
			});
	}
}
