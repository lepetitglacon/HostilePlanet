#include "Integrity/HP_IntegrityHooks.h"

#include "Siege/HP_BuildingHealthComponent.h"

#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Patching/NativeHookManager.h"

namespace
{
	/**
	 * Multiplicateur de TEMPS DE CYCLE : l'inverse du facteur de production.
	 *
	 * Borne basse a 1 % et non a 0 : a integrite nulle, diviser par zero donnerait un temps de
	 * cycle infini (ou NaN) qui remonterait dans l'UI et dans les calculs de puissance du jeu.
	 * L'arret complet est le travail de CanProduce, pas celui-ci.
	 */
	float CycleTimeMultiplierFor(const AActor* Building)
	{
		const float Scale = UHP_BuildingHealthComponent::GetProductionScaleOf(Building);
		return 1.f / FMath::Max(Scale, 0.01f);
	}
}

void HP_RegisterIntegrityHooks()
{
	// Comme pour la grille de menace : pas de hooks au temps de l'editeur. La doc SML est formelle,
	// le comportement y est imprevisible et peut empecher l'editeur de s'ouvrir. `if (!WITH_EDITOR)`
	// plutot qu'un `#if` pour que les erreurs de compilation restent visibles en build editeur.
	if (!WITH_EDITOR)
	{
		// --- 1. ARRET COMPLET a 0 % -----------------------------------------
		//
		// ON HOOKE LE WRAPPER `CanProduce()`, PAS `CanProduce_Implementation()`. Deux raisons, et
		// la premiere suffirait :
		//
		//   - l'implementation est PROTECTED (l'atteindre demanderait un AccessTransformer et une
		//     classe amie, pour un gain nul) ;
		//   - surtout, le wrapper d'un BlueprintNativeEvent est defini UNE FOIS sur
		//     AFGBuildableFactory et n'est jamais surcharge — seule l'implementation l'est. Un
		//     seul hook couvre donc constructeurs, assembleuses, raffineries, mineurs et pompes,
		//     la ou viser les implementations obligerait a les enumerer et a en oublier.
		//
		// ⚠️ AFGBuildableManufacturer MET CE RESULTAT EN CACHE (mCachedCanProduce, invalide par les
		// mouvements d'inventaire). Une machine qui vient d'etre cassee peut donc finir le cycle en
		// cours avant de s'arreter — un retard d'un cycle, pas une panne du systeme.

		SUBSCRIBE_METHOD(AFGBuildableFactory::CanProduce,
			[](auto& Scope, const AFGBuildableFactory* Self)
			{
				if (UHP_BuildingHealthComponent::GetProductionScaleOf(Self) <= 0.f)
				{
					Scope.Override(false);
				}
			});

		// --- 2. RALENTISSEMENT PROGRESSIF ------------------------------------
		//
		// On appelle le scope pour obtenir le temps de cycle que le jeu aurait rendu — recette,
		// overclocking, boost compris — puis on l'allonge. Recalculer nous-memes ce temps
		// reviendrait a reimplementer l'economie du jeu et a diverger a la premiere mise a jour.

		SUBSCRIBE_METHOD(AFGBuildableManufacturer::GetProductionCycleTime,
			[](auto& Scope, const AFGBuildableManufacturer* Self)
			{
				const float Multiplier = CycleTimeMultiplierFor(Self);
				if (Multiplier > 1.f)
				{
					Scope.Override(Scope(Self) * Multiplier);
				}
			});

		SUBSCRIBE_METHOD(AFGBuildableFactory::GetProductionCycleTime,
			[](auto& Scope, const AFGBuildableFactory* Self)
			{
				const float Multiplier = CycleTimeMultiplierFor(Self);
				if (Multiplier > 1.f)
				{
					Scope.Override(Scope(Self) * Multiplier);
				}
			});
	}
}
