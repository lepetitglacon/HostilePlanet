#include "Core/HP_ModConfiguration.h"

#include "Configuration/ConfigManager.h"
#include "Configuration/Properties/ConfigPropertyBool.h"
#include "Configuration/Properties/ConfigPropertyFloat.h"
#include "Configuration/Properties/ConfigPropertyInteger.h"
#include "Configuration/Properties/ConfigPropertySection.h"
#include "Configuration/Properties/WidgetExtension/CP_Float.h"
#include "Configuration/Properties/WidgetExtension/CP_Integer.h"
#include "Configuration/Properties/WidgetExtension/CP_Section.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPConfig, Log, All);

#define LOCTEXT_NAMESPACE "HostilePlanet"

namespace
{
	/**
	 * ⚠️ LES CLASSES C++ DE BASE N'ONT PAS D'INTERFACE.
	 *
	 * UConfigProperty::CreateEditorWidget_Implementation renvoie NULL : tout le rendu de l'écran
	 * de config vit dans des Blueprints livrés avec SML. Une RootSection peuplée de
	 * UConfigPropertyFloat « nus » fonctionne parfaitement côté données — le .cfg se génère, les
	 * valeurs se lisent — mais l'écran du menu Mods reste DÉSESPÉRÉMENT VIDE, sans le moindre
	 * warning. C'est ce que veut dire la doc SML par « Set the Root Section to BP Config Property
	 * Section ».
	 *
	 * Ces Blueprints héritent de UCP_Section / UCP_Float / UCP_Integer (SML,
	 * Configuration/Properties/WidgetExtension/), qui sont du C++ : on charge la classe Blueprint
	 * pour avoir le widget, et on règle son apparence via ces bases typées.
	 */
	const TCHAR* BP_PATH_SECTION = TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertySection");
	const TCHAR* BP_PATH_FLOAT   = TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertyFloat");
	const TCHAR* BP_PATH_INT     = TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertyInteger");
	const TCHAR* BP_PATH_BOOL    = TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertyBool");

	/** Les classes Blueprint résolues une fois, passées de main en main pendant la construction. */
	struct FPropertyClasses
	{
		UClass* Section = nullptr;
		UClass* Float = nullptr;
		UClass* Integer = nullptr;
		UClass* Bool = nullptr;
	};

	/** Crée une section, en liste VERTICALE (le défaut de SML est horizontal, avec scroll). */
	UConfigPropertySection* MakeSection(
		const FObjectInitializer& ObjectInitializer,
		const FPropertyClasses& Classes,
		UObject* Outer,
		const TCHAR* Name,
		const FText& DisplayName,
		const FText& Tooltip,
		const bool bHeader)
	{
		UConfigPropertySection* Section = Cast<UConfigPropertySection>(ObjectInitializer.CreateDefaultSubobject(
			Outer, FName(Name), UConfigPropertySection::StaticClass(), Classes.Section,
			/*bIsRequired=*/true, /*bIsTransient=*/false));

		if (Section == nullptr)
		{
			return nullptr;
		}

		Section->DisplayName = DisplayName;
		Section->Tooltip = Tooltip;

		if (UCP_Section* Presentation = Cast<UCP_Section>(Section))
		{
			// Sans ça, tous les réglages s'alignent sur UNE SEULE LIGNE avec une barre de
			// défilement horizontale — illisible dès qu'il y en a plus de deux.
			Presentation->WidgetType = ECP_SectionWidgetType::CPS_Vertical;
			Presentation->HasHeader = bHeader;
			Presentation->HeaderText = DisplayName;
		}

		return Section;
	}

	/**
	 * Réglages communs à toute propriété.
	 *
	 * bRequiresWorldReload : le mod ne relit la config qu'au démarrage du monde (ApplyConfig).
	 * Le dire à SML évite de laisser croire au joueur qu'un curseur agit en cours de partie —
	 * le réglage devient grisé depuis le menu pause.
	 */
	void Finish(UConfigProperty* Property, UConfigPropertySection* Section, const TCHAR* Key,
		const FText& DisplayName, const FText& Tooltip)
	{
		Property->DisplayName = DisplayName;
		Property->Tooltip = Tooltip;
		Property->bRequiresWorldReload = true;
		Section->SectionProperties.Add(Key, Property);
	}

	/**
	 * Ajoute un réglage flottant borné.
	 *
	 * Le default subobject a pour Outer la SECTION, pas la configuration : c'est cette hiérarchie
	 * qui permet à SML de dupliquer proprement tout l'arbre au démarrage. Un sous-objet outeré à
	 * la config elle-même ne serait pas ré-instancié avec la section.
	 */
	void AddFloat(
		const FObjectInitializer& ObjectInitializer, const FPropertyClasses& Classes,
		UConfigPropertySection* Section, const TCHAR* Key,
		const float DefaultValue, const float MinValue, const float MaxValue,
		const FText& DisplayName, const FText& Tooltip)
	{
		UConfigPropertyFloat* Property = Cast<UConfigPropertyFloat>(ObjectInitializer.CreateDefaultSubobject(
			Section, FName(Key), UConfigPropertyFloat::StaticClass(), Classes.Float,
			/*bIsRequired=*/true, /*bIsTransient=*/false));

		if (Property == nullptr)
		{
			return;
		}

		Property->DefaultValue = DefaultValue;
		Property->Value = DefaultValue;

		if (UCP_Float* Presentation = Cast<UCP_Float>(Property))
		{
			// Spinbox plutôt que zone de texte libre : c'est le seul widget qui applique Min/Max,
			// donc le seul qui empêche de saisir une valeur qui casse le jeu.
			Presentation->WidgetType = ECP_FloatWidgetType::CPF_Spinbox;
			Presentation->MinValue = MinValue;
			Presentation->MaxValue = MaxValue;
		}

		Finish(Property, Section, Key, DisplayName, Tooltip);
	}

	/** Ajoute un réglage entier borné. */
	void AddInt(
		const FObjectInitializer& ObjectInitializer, const FPropertyClasses& Classes,
		UConfigPropertySection* Section, const TCHAR* Key,
		const int32 DefaultValue, const int32 MinValue, const int32 MaxValue,
		const FText& DisplayName, const FText& Tooltip)
	{
		UConfigPropertyInteger* Property = Cast<UConfigPropertyInteger>(ObjectInitializer.CreateDefaultSubobject(
			Section, FName(Key), UConfigPropertyInteger::StaticClass(), Classes.Integer,
			/*bIsRequired=*/true, /*bIsTransient=*/false));

		if (Property == nullptr)
		{
			return;
		}

		Property->DefaultValue = DefaultValue;
		Property->Value = DefaultValue;

		if (UCP_Integer* Presentation = Cast<UCP_Integer>(Property))
		{
			Presentation->WidgetType = ECP_IntegerWidgetType::CPI_Spinbox;
			Presentation->MinValue = MinValue;
			Presentation->MaxValue = MaxValue;
		}

		Finish(Property, Section, Key, DisplayName, Tooltip);
	}

	/** Ajoute une case à cocher. */
	void AddBool(
		const FObjectInitializer& ObjectInitializer, const FPropertyClasses& Classes,
		UConfigPropertySection* Section, const TCHAR* Key, const bool DefaultValue,
		const FText& DisplayName, const FText& Tooltip)
	{
		UConfigPropertyBool* Property = Cast<UConfigPropertyBool>(ObjectInitializer.CreateDefaultSubobject(
			Section, FName(Key), UConfigPropertyBool::StaticClass(), Classes.Bool,
			/*bIsRequired=*/true, /*bIsTransient=*/false));

		if (Property == nullptr)
		{
			return;
		}

		Property->DefaultValue = DefaultValue;
		Property->Value = DefaultValue;

		Finish(Property, Section, Key, DisplayName, Tooltip);
	}
}

UHP_ModConfiguration::UHP_ModConfiguration(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// ConstructorHelpers n'est légal QUE dans un constructeur — c'est le cas ici. Les `static`
	// évitent de refaire la recherche à chaque construction d'instance.
	static ConstructorHelpers::FClassFinder<UConfigPropertySection> SectionFinder(BP_PATH_SECTION);
	static ConstructorHelpers::FClassFinder<UConfigPropertyFloat> FloatFinder(BP_PATH_FLOAT);
	static ConstructorHelpers::FClassFinder<UConfigPropertyInteger> IntFinder(BP_PATH_INT);
	static ConstructorHelpers::FClassFinder<UConfigPropertyBool> BoolFinder(BP_PATH_BOOL);

	// Repli sur les classes C++ si le contenu de SML n'est pas montable : la config reste
	// fonctionnelle côté fichier, seul l'écran manque. Mieux que planter au chargement.
	FPropertyClasses Classes;
	Classes.Section = SectionFinder.Succeeded() ? SectionFinder.Class.Get() : UConfigPropertySection::StaticClass();
	Classes.Float = FloatFinder.Succeeded() ? FloatFinder.Class.Get() : UConfigPropertyFloat::StaticClass();
	Classes.Integer = IntFinder.Succeeded() ? IntFinder.Class.Get() : UConfigPropertyInteger::StaticClass();
	Classes.Bool = BoolFinder.Succeeded() ? BoolFinder.Class.Get() : UConfigPropertyBool::StaticClass();

	if (!SectionFinder.Succeeded() || !FloatFinder.Succeeded()
		|| !IntFinder.Succeeded() || !BoolFinder.Succeeded())
	{
		UE_LOG(LogHPConfig, Error,
			TEXT("Blueprints de config SML introuvables : l'ecran du menu Mods sera vide ou incomplet."));
	}

	ConfigId = GetConfigId();
	DisplayName = LOCTEXT("HP_ConfigName", "Hostile Planet");
	Description = LOCTEXT("HP_ConfigDesc",
		"Réglages de la planète hostile. Les changements prennent effet au prochain chargement de partie.");

	// La racine empile les sections les unes sous les autres ; pas d'en-tête, elle n'a pas de nom
	// à afficher.
	RootSection = MakeSection(ObjectInitializer, Classes, this, TEXT("RootSection"),
		FText::GetEmpty(), FText::GetEmpty(), /*bHeader=*/false);

	// --- Menace -------------------------------------------------------------------------
	UConfigPropertySection* Threat = MakeSection(ObjectInitializer, Classes, RootSection, TEXT("Threat"),
		LOCTEXT("HP_SecThreat", "Menace"),
		LOCTEXT("HP_SecThreatTip", "L'empreinte industrielle que la faune ressent, et sa vitesse de variation."),
		/*bHeader=*/true);
	RootSection->SectionProperties.Add(TEXT("Threat"), Threat);

	AddFloat(ObjectInitializer, Classes, Threat, TEXT("MaxThreat"), 100.f, 10.f, 1000.f,
		LOCTEXT("HP_MaxThreat", "Menace maximale"),
		LOCTEXT("HP_MaxThreatTip", "Plafond de la jauge de menace. La valeur de référence est 100 : au-delà, tout ce qui lit la menace devient plus agressif."));

	AddFloat(ObjectInitializer, Classes, Threat, TEXT("ThreatRiseRate"), 100.f, 0.1f, 200.f,
		LOCTEXT("HP_RiseRate", "Vitesse de montée"),
		LOCTEXT("HP_RiseRateTip", "Points de menace gagnés par seconde. Élevé = la menace suit l'usine presque instantanément."));

	AddFloat(ObjectInitializer, Classes, Threat, TEXT("ThreatFallRate"), 1.f, 0.1f, 200.f,
		LOCTEXT("HP_FallRate", "Vitesse de descente"),
		LOCTEXT("HP_FallRateTip", "Points de menace perdus par seconde. Faible = démolir ne calme pas la planète tout de suite."));

	AddFloat(ObjectInitializer, Classes, Threat, TEXT("WeightBuildings"), 0.05f, 0.f, 1.f,
		LOCTEXT("HP_WBuildings", "Poids des bâtiments"),
		LOCTEXT("HP_WBuildingsTip", "Menace ajoutée par bâtiment posé. 0 = construire ne dérange personne."));

	AddFloat(ObjectInitializer, Classes, Threat, TEXT("WeightPowerMW"), 0.05f, 0.f, 1.f,
		LOCTEXT("HP_WPower", "Poids de la consommation"),
		LOCTEXT("HP_WPowerTip", "Menace ajoutée par MW consommé."));

	AddFloat(ObjectInitializer, Classes, Threat, TEXT("WeightPlaytimeHours"), 0.5f, 0.f, 5.f,
		LOCTEXT("HP_WPlaytime", "Poids du temps de jeu"),
		LOCTEXT("HP_WPlaytimeTip", "Menace ajoutée par heure de partie. C'est le terme qui garantit que la pression monte même si on ne construit rien."));

	// --- Faune --------------------------------------------------------------------------
	UConfigPropertySection* Fauna = MakeSection(ObjectInitializer, Classes, RootSection, TEXT("Fauna"),
		LOCTEXT("HP_SecFauna", "Faune"),
		LOCTEXT("HP_SecFaunaTip", "Comportement des créatures et rythme des assauts."),
		/*bHeader=*/true);
	RootSection->SectionProperties.Add(TEXT("Fauna"), Fauna);

	AddBool(ObjectInitializer, Classes, Fauna, TEXT("bVanillaSpawnEnabled"), true,
		LOCTEXT("HP_VanillaSpawn", "Apparition vanilla"),
		LOCTEXT("HP_VanillaSpawnTip", "Laisser le jeu faire apparaître ses créatures normalement, en plus de celles du mod."));

	AddFloat(ObjectInitializer, Classes, Fauna, TEXT("AssaultCooldownSeconds"), 90.f, 10.f, 3600.f,
		LOCTEXT("HP_AssaultCd", "Délai entre assauts (s)"),
		LOCTEXT("HP_AssaultCdTip", "Temps minimum entre deux assauts sur la même base. Court = harcèlement permanent."));

	AddInt(ObjectInitializer, Classes, Fauna, TEXT("MaxActiveAssaults"), 8, 0, 32,
		LOCTEXT("HP_MaxAssaults", "Assauts simultanés"),
		LOCTEXT("HP_MaxAssaultsTip", "Plafond de sécurité : nombre de groupes en mouvement en même temps sur toute la carte. 0 désactive les assauts."));

	AddInt(ObjectInitializer, Classes, Fauna, TEXT("MaxNestsPerWave"), 4, 1, 16,
		LOCTEXT("HP_NestsPerWave", "Nids par vague"),
		LOCTEXT("HP_NestsPerWaveTip", "Combien de nids attaquent ENSEMBLE. Monter ce chiffre donne des vagues plus grosses, venant de plusieurs directions — et plus espacées, puisque le délai ne repart qu'une fois toute la vague résolue. 1 = une seule attaque à la fois."));

	AddFloat(ObjectInitializer, Classes, Fauna, TEXT("AbstractDamagePerCreaturePerSecond"), 2.f, 0.f, 50.f,
		LOCTEXT("HP_AbstractDmg", "Dégâts hors champ / créature / s"),
		LOCTEXT("HP_AbstractDmgTip", "Dégâts infligés à une base attaquée pendant que le joueur est ailleurs."));

	AddInt(ObjectInitializer, Classes, Fauna, TEXT("MinGamePhaseForAssaults"), 1, 0, 5,
		LOCTEXT("HP_MinPhase", "Phase minimale pour les assauts"),
		LOCTEXT("HP_MinPhaseTip", "Phase de jeu (palier) à partir de laquelle les assauts commencent. Monter ce chiffre laisse un début de partie tranquille."));

	AddFloat(ObjectInitializer, Classes, Fauna, TEXT("AssaultSpeed"), 300.f, 50.f, 2000.f,
		LOCTEXT("HP_AssaultSpeed", "Vitesse de déplacement en assaut"),
		LOCTEXT("HP_AssaultSpeedTip", "Vitesse à laquelle un groupe traverse la carte pour rejoindre sa cible (cm/s)."));

	// --- Nids ---------------------------------------------------------------------------
	UConfigPropertySection* Nests = MakeSection(ObjectInitializer, Classes, RootSection, TEXT("Nests"),
		LOCTEXT("HP_SecNests", "Nids"),
		LOCTEXT("HP_SecNestsTip", "Vitesse à laquelle un nid accumule de la force et déclenche une attaque."),
		/*bHeader=*/true);
	RootSection->SectionProperties.Add(TEXT("Nests"), Nests);

	AddFloat(ObjectInitializer, Classes, Nests, TEXT("StrengthPerSecond"), 0.02f, 0.f, 1.f,
		LOCTEXT("HP_StrPerSec", "Force gagnée par seconde"),
		LOCTEXT("HP_StrPerSecTip", "Croissance de base d'un nid, indépendante de la menace."));

	AddFloat(ObjectInitializer, Classes, Nests, TEXT("StrengthPerThreatPerSecond"), 0.01f, 0.f, 1.f,
		LOCTEXT("HP_StrPerThreat", "Force gagnée par point de menace / s"),
		LOCTEXT("HP_StrPerThreatTip", "Croissance supplémentaire proportionnelle à la menace locale. C'est le lien entre l'usine et l'agressivité des nids."));

	AddFloat(ObjectInitializer, Classes, Nests, TEXT("AttackThreshold"), 50.f, 1.f, 100.f,
		LOCTEXT("HP_AtkThreshold", "Seuil d'attaque"),
		LOCTEXT("HP_AtkThresholdTip", "Force qu'un nid doit atteindre avant de lancer un assaut."));

	AddInt(ObjectInitializer, Classes, Nests, TEXT("MaxCreaturesPerAssault"), 6, 1, 50,
		LOCTEXT("HP_MaxPerAssault", "Créatures par assaut"),
		LOCTEXT("HP_MaxPerAssaultTip", "Taille maximale d'un groupe envoyé par un nid."));

	AddFloat(ObjectInitializer, Classes, Nests, TEXT("TerritoryRadius"), 15000.f, 1000.f, 100000.f,
		LOCTEXT("HP_Territory", "Rayon de territoire"),
		LOCTEXT("HP_TerritoryTip", "Zone qu'un nid considère comme sienne (cm). Construire dedans le nourrit."));

	// --- Tourelles ----------------------------------------------------------------------
	UConfigPropertySection* Turrets = MakeSection(ObjectInitializer, Classes, RootSection, TEXT("Turrets"),
		LOCTEXT("HP_SecTurrets", "Tourelles"),
		LOCTEXT("HP_SecTurretsTip", "Puissance de feu de la tourelle du mod."),
		/*bHeader=*/true);
	RootSection->SectionProperties.Add(TEXT("Turrets"), Turrets);

	AddFloat(ObjectInitializer, Classes, Turrets, TEXT("Damage"), 10.f, 0.f, 500.f,
		LOCTEXT("HP_TurretDmg", "Dégâts par tir"),
		LOCTEXT("HP_TurretDmgTip", "Dégâts d'un tir sur une créature."));

	AddFloat(ObjectInitializer, Classes, Turrets, TEXT("Range"), 3000.f, 500.f, 20000.f,
		LOCTEXT("HP_TurretRange", "Portée"),
		LOCTEXT("HP_TurretRangeTip", "Distance maximale d'engagement (cm)."));

	AddFloat(ObjectInitializer, Classes, Turrets, TEXT("FireInterval"), 0.5f, 0.05f, 10.f,
		LOCTEXT("HP_TurretRof", "Délai entre deux tirs (s)"),
		LOCTEXT("HP_TurretRofTip", "Court = cadence élevée, et consommation de munitions proportionnelle."));

	AddInt(ObjectInitializer, Classes, Turrets, TEXT("MaxTurretsPerTarget"), 2, 1, 64,
		LOCTEXT("HP_MaxPerTarget", "Tourelles par cible"),
		LOCTEXT("HP_MaxPerTargetTip", "Combien de tourelles s'acharnent au maximum sur la même créature. Bas = le feu se répartit sur la vague ; haut = les cibles isolées tombent plus vite. La limite saute s'il ne reste qu'une créature."));

	AddFloat(ObjectInitializer, Classes, Turrets, TEXT("LosLostGraceS"), 1.f, 0.f, 30.f,
		LOCTEXT("HP_LosGrace", "Délai avant d'abandonner une cible (s)"),
		LOCTEXT("HP_LosGraceTip", "Temps pendant lequel une tourelle garde sa cible après l'avoir perdue de vue. 0 = elle change de cible dès qu'un obstacle passe devant."));

	// --- Maintenance --------------------------------------------------------------------
	UConfigPropertySection* Maintenance = MakeSection(ObjectInitializer, Classes, RootSection, TEXT("Maintenance"),
		LOCTEXT("HP_SecMaint", "Maintenance"),
		LOCTEXT("HP_SecMaintTip", "Portée et rythme du poste de maintenance automatique."),
		/*bHeader=*/true);
	RootSection->SectionProperties.Add(TEXT("Maintenance"), Maintenance);

	AddFloat(ObjectInitializer, Classes, Maintenance, TEXT("RepairRadius"), 30000.f, 1000.f, 100000.f,
		LOCTEXT("HP_RepairRadius", "Rayon de réparation"),
		LOCTEXT("HP_RepairRadiusTip", "Zone couverte par un poste de maintenance (cm)."));

	AddFloat(ObjectInitializer, Classes, Maintenance, TEXT("RepairInterval"), 5.f, 0.5f, 120.f,
		LOCTEXT("HP_RepairInterval", "Intervalle de réparation (s)"),
		LOCTEXT("HP_RepairIntervalTip", "Temps entre deux passes de réparation."));

	// --- Performance --------------------------------------------------------------------
	UConfigPropertySection* Performance = MakeSection(ObjectInitializer, Classes, RootSection, TEXT("Performance"),
		LOCTEXT("HP_SecPerf", "Performance"),
		LOCTEXT("HP_SecPerfTip", "Ces réglages ne changent pas les règles du jeu : ils achètent des images par seconde."),
		/*bHeader=*/true);
	RootSection->SectionProperties.Add(TEXT("Performance"), Performance);

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("FrameBudgetMs"), 6.f, 1.f, 33.f,
		LOCTEXT("HP_FrameBudget", "Budget par image (ms)"),
		LOCTEXT("HP_FrameBudgetTip", "Temps que le mod s'autorise par image pour la faune. Baisser si le jeu saccade en horde."));

	AddInt(ObjectInitializer, Classes, Performance, TEXT("SpawnsPerFrame"), 5, 1, 50,
		LOCTEXT("HP_SpawnsPerFrame", "Apparitions par image"),
		LOCTEXT("HP_SpawnsPerFrameTip", "Créatures instanciées au maximum par image. Baisser lisse les à-coups d'arrivée de horde."));

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("InstantiateDistance"), 25000.f, 5000.f, 100000.f,
		LOCTEXT("HP_InstDist", "Distance d'instanciation"),
		LOCTEXT("HP_InstDistTip", "Au-delà, les créatures ne sont plus des acteurs : elles continuent d'exister en simulation abstraite, sans coût de rendu (cm)."));

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("VanillaDistance"), 10000.f, 2000.f, 50000.f,
		LOCTEXT("HP_VanillaDist", "Distance de créature complète"),
		LOCTEXT("HP_VanillaDistTip", "En deçà, la créature reçoit son IA et ses animations complètes. C'est le réglage le plus coûteux (cm)."));

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("VfxVisibleDistance"), 8000.f, 1000.f, 50000.f,
		LOCTEXT("HP_VfxDist", "Distance des effets de dégâts"),
		LOCTEXT("HP_VfxDistTip", "Au-delà, un bâtiment endommagé n'affiche plus ses effets (cm)."));

	AddInt(ObjectInitializer, Classes, Performance, TEXT("VfxMaxSimultaneous"), 24, 0, 128,
		LOCTEXT("HP_VfxMax", "Effets de dégâts simultanés"),
		LOCTEXT("HP_VfxMaxTip", "Nombre maximum de bâtiments affichant des effets en même temps. 0 les désactive."));

	// Ciblage des tourelles (#54). Rangés en Performance et pas en Tourelles à dessein : à
	// scénario identique, ils ne changent ni les cibles choisies ni les munitions consommées.

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("TargetingTickHz"), 5.f, 0.5f, 60.f,
		LOCTEXT("HP_TargetHz", "Rafraîchissement du ciblage (Hz)"),
		LOCTEXT("HP_TargetHzTip", "Combien de fois par seconde les tourelles réévaluent qui est à portée. Baisser économise du CPU au prix d'une visée qui suit les créatures rapides avec un peu de retard."));

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("IndexCellSizeCm"), 5000.f, 500.f, 50000.f,
		LOCTEXT("HP_IndexCell", "Maille de recherche des cibles"),
		LOCTEXT("HP_IndexCellTip", "Taille des cases dans lesquelles les créatures sont rangées pour être retrouvées vite (cm). À laisser tel quel sauf mesure contraire."));

	AddInt(ObjectInitializer, Classes, Performance, TEXT("MaxLosTracesPerFrame"), 64, 1, 4096,
		LOCTEXT("HP_MaxTraces", "Vérifications de vue par image"),
		LOCTEXT("HP_MaxTracesTip", "Plafond des tests « la cible est-elle derrière un mur ? » par image, toutes tourelles confondues. C'est le poste le plus cher de la défense : baisser si une grosse base fait chuter les images par seconde."));

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("LosCacheTtlS"), 0.4f, 0.f, 10.f,
		LOCTEXT("HP_LosTtl", "Mémoire des vérifications de vue (s)"),
		LOCTEXT("HP_LosTtlTip", "Durée pendant laquelle le résultat d'un test de vue est réutilisé au lieu d'être refait. 0 = tout est retesté en permanence (très coûteux)."));

	AddFloat(ObjectInitializer, Classes, Performance, TEXT("PresentationDistanceCm"), 15000.f, 0.f, 200000.f,
		LOCTEXT("HP_PresDist", "Distance d'animation des tourelles"),
		LOCTEXT("HP_PresDistTip", "Au-delà, une tourelle continue de viser, de tirer et de consommer, mais ne fait plus tourner sa tête ni ses effets (cm). C'est ce qui permet d'en poser beaucoup."));

	AddBool(ObjectInitializer, Classes, Performance, TEXT("bAsyncLos"), true,
		LOCTEXT("HP_AsyncLos", "Vérifications de vue différées"),
		LOCTEXT("HP_AsyncLosTip", "Étale les tests de vue sur l'image suivante au lieu d'attendre la réponse. À laisser activé : couper ne sert qu'à mesurer la différence."));
}

FConfigId UHP_ModConfiguration::GetConfigId()
{
	FConfigId ConfigId;
	ConfigId.ModReference = TEXT("HostilePlanet");
	ConfigId.ConfigCategory = TEXT("");
	return ConfigId;
}

bool UHP_ModConfiguration::Read(const UObject* WorldContext, FHP_Config& OutConfig)
{
	const UWorld* World = GEngine
		? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull)
		: nullptr;

	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (GameInstance == nullptr)
	{
		UE_LOG(LogHPConfig, Warning, TEXT("Config non lue : pas de GameInstance (appel trop tot ?)"));
		return false;
	}

	UConfigManager* Manager = GameInstance->GetSubsystem<UConfigManager>();
	if (Manager == nullptr)
	{
		UE_LOG(LogHPConfig, Warning, TEXT("Config non lue : UConfigManager introuvable."));
		return false;
	}

	// FillConfigurationStruct ne signale pas une config inconnue : elle sort sans rien écrire.
	// On vérifie donc nous-mêmes, sinon un oubli d'enregistrement ressemblerait à des valeurs
	// par défaut parfaitement normales.
	if (Manager->GetConfigurationById(GetConfigId()) == nullptr)
	{
		UE_LOG(LogHPConfig, Warning,
			TEXT("Config non lue : « HostilePlanet » n'est pas enregistree. UHP_GameInstanceModule est-il bien module racine ?"));
		return false;
	}

	FDynamicStructInfo StructInfo;
	StructInfo.Struct = FHP_Config::StaticStruct();
	StructInfo.StructValue = &OutConfig;
	Manager->FillConfigurationStruct(GetConfigId(), StructInfo);

	return true;
}

#undef LOCTEXT_NAMESPACE
