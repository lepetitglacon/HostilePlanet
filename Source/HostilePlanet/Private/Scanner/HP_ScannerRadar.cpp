#include "Scanner/HP_ScannerRadar.h"

#include "Equipment/FGObjectScanner.h"
#include "Resources/FGItemDescriptor.h"

#include "Fauna/HP_FaunaDirector.h"
#include "Nests/HP_NestComponent.h"
#include "Scanner/HP_RadarContact.h"

#include "GameFramework/Pawn.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Patching/NativeHookManager.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPScanner, Log, All);

namespace
{
	EHP_RadarMode GMode = EHP_RadarMode::Off;
	FString GLastProbe;

	/** Secondes accumulées depuis le dernier relevé : la sonde parle à 1 Hz, pas à 120. */
	float GSinceReport = 0.f;

	/** Ticks du scanner et peintures d'écran depuis le dernier relevé. */
	int32 GTicks = 0;
	int32 GPaints = 0;

	/** Appels reçus de `PaintScannerScreen` — mesuré à 0/s : le jeu ne repeint qu'au changement. */
	int32 GBpPaints = 0;

	/** Inventaire des matériaux demandé par `/radar mats`, servi au prochain tick. */
	bool GWantMaterialDump = false;

	// --- Prise de contrôle de l'écran entier (mode Full) --------------------------
	//
	// `TStrongObjectPtr` et pas des pointeurs nus : ces objets ne sont référencés par rien d'autre
	// que ces variables globales, le ramasse-miettes les emporterait au premier passage.

	TStrongObjectPtr<UCanvasRenderTarget2D> GOwnRT;
	TStrongObjectPtr<UMaterialInstanceDynamic> GOwnMaterial;

	/** Le mesh dont on a détourné un slot, et de quoi le lui rendre intact. */
	TWeakObjectPtr<USkeletalMeshComponent> GOverriddenMesh;
	TWeakObjectPtr<UMaterialInterface> GOriginalMaterial;
	int32 GOverriddenSlot = INDEX_NONE;

	/** Notre écran est carré : un cadran rond y tient, ce qu'un bandeau 256x64 ne permet pas. */
	constexpr int32 OwnScreenSize = 256;

	/**
	 * Les matériaux capables d'afficher notre image, du meilleur au pire.
	 *
	 * ⚠️ LE PREMIER EST LE SEUL QUI MARCHE VRAIMENT, et il faut le créer à la main une fois (voir
	 * docs/recette_materiau_ecran_radar.md). Ceux du moteur sont gardés en repli mais échouent sur
	 * l'écran du scanner : ils n'ont pas été cuits avec `bUsedWithSkeletalMesh`, et Unreal leur
	 * substitue alors le matériau par défaut — le damier gris observé le 2026-08-10. Ce drapeau se
	 * décide à l'empaquetage : aucun code ne peut l'ajouter après coup.
	 */
	const TCHAR* ScreenMaterialPaths[] = {
		TEXT("/HostilePlanet/UI/M_HP_ScannerScreen.M_HP_ScannerScreen"),
		TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque_OneSided"),
		TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque"),
	};

	/** Noms de paramètre de texture tentés : le nôtre, celui des widgets 3D, celui du jeu. */
	const TCHAR* ScreenTextureParams[] = { TEXT("HP_Screen"), TEXT("SlateUI"), TEXT("Text") };

	// --- Palette du cadran -------------------------------------------------------
	// Le vert phosphore d'un tube : c'est la convention du radar, et surtout ça ne se confond avec
	// rien dans Satisfactory, où tout est orange.
	const FLinearColor RadarColScreen(0.01f, 0.04f, 0.02f, 1.f);
	const FLinearColor RadarColGrid(0.10f, 0.45f, 0.22f, 1.f);
	const FLinearColor RadarColGridBright(0.16f, 0.70f, 0.34f, 1.f);
	const FLinearColor RadarColSweep(0.45f, 1.00f, 0.60f, 1.f);
	const FLinearColor RadarColText(0.55f, 1.00f, 0.70f, 1.f);

	// Les échos tranchent SUR le vert du cadran, et se distinguent entre eux même en petit : rouge
	// pour ce qui vient te chercher, ambre pour ce qui vit là, violet pour ce qui les produit.
	const FLinearColor RadarColAssault(1.00f, 0.24f, 0.20f, 1.f);
	const FLinearColor RadarColFauna(1.00f, 0.70f, 0.20f, 1.f);
	const FLinearColor RadarColNest(0.72f, 0.40f, 1.00f, 1.f);

	/** Portée du cadran, en centimètres — les 100 m décidés à la conception. */
	constexpr float RadarRangeCm = 10000.f;

	FLinearColor ContactColor(EHP_ContactKind Kind)
	{
		switch (Kind)
		{
		case EHP_ContactKind::Assault: return RadarColAssault;
		case EHP_ContactKind::Nest:    return RadarColNest;
		default:                       return RadarColFauna;
		}
	}

	FString DescribeDescriptor(TSubclassOf<UFGItemDescriptor> Descriptor)
	{
		return Descriptor ? Descriptor->GetName() : FString(TEXT("aucune"));
	}

	/**
	 * Le slot d'écran du mesh. On le cherche par son NOM (`ScreenMaterialInstance`, relevé par
	 * `/radar mats`) plutôt qu'en codant l'indice 2 en dur : une mise à jour du jeu qui ajoute un
	 * slot au mesh décalerait l'indice sans rien casser de visible, et on peindrait sur le boîtier.
	 */
	int32 FindScreenSlot(const USkeletalMeshComponent* Mesh)
	{
		if (!Mesh)
		{
			return INDEX_NONE;
		}

		for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
		{
			const UMaterialInterface* Material = Mesh->GetMaterial(Index);
			if (Material && Material->GetName().Contains(TEXT("Screen")))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/**
	 * Le premier matériau de la liste qui répond présent ET qui accepte un mesh squelettique.
	 *
	 * ⚠️ LE SECOND TEST EST VITAL, il a été payé par un crash le 2026-08-10 : poser sur un mesh
	 * squelettique un matériau cuit sans sa variante pour ce type de mesh fait échouer la création
	 * du pipeline graphique (`error 80070057`, le vertex shader n'accepte pas le format de sommets),
	 * et Unreal traite un shader manquant comme une ERREUR FATALE — le jeu ferme, sans dialogue.
	 * Aucun repli n'existe en build cuit : un matériau qui ne passe pas ce test ne doit jamais
	 * approcher le mesh.
	 */
	UMaterialInterface* LoadScreenMaterial()
	{
		for (const TCHAR* Path : ScreenMaterialPaths)
		{
			// ⚠️ `LoadObject` et pas `ConstructorHelpers` : hors constructeur, un FObjectFinder
			// compile mais tue le chargement de la partie (piège déjà payé sur la tourelle).
			UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path);
			if (!Material)
			{
				UE_LOG(LogHPScanner, Verbose, TEXT("[HP] materiau absent du paquet : %s"), Path);
				continue;
			}

			if (!Material->CheckMaterialUsage_Concurrent(MATUSAGE_SkeletalMesh))
			{
				UE_LOG(LogHPScanner, Warning,
					TEXT("[HP] %s refuse les mesh squelettiques (case « Used with Skeletal Mesh » non cochee) — ignore."),
					Path);
				continue;
			}

			UE_LOG(LogHPScanner, Log, TEXT("[HP] materiau d'ecran : %s"), Path);
			return Material;
		}
		return nullptr;
	}

	/**
	 * Un arc, en segments : le canvas ne sait pas tracer de courbe, il sait tracer des lignes.
	 * `bHalf` ne dessine que la moitié SUPÉRIEURE (les 180° devant le porteur).
	 */
	void DrawArc(UCanvas* Canvas, const FVector2D& Center, float Radius,
		const FLinearColor& Color, bool bHalf, float Thickness = 1.f, int32 Segments = 48)
	{
		const float Span = bHalf ? PI : 2.f * PI;
		const float Start = bHalf ? PI : 0.f;
		const float Step = Span / Segments;

		FVector2D Previous(Center.X + FMath::Cos(Start) * Radius, Center.Y + FMath::Sin(Start) * Radius);
		for (int32 Index = 1; Index <= Segments; ++Index)
		{
			const float Angle = Start + Step * Index;
			const FVector2D Point(Center.X + FMath::Cos(Angle) * Radius,
				Center.Y + FMath::Sin(Angle) * Radius);
			Canvas->K2_DrawLine(Previous, Point, Thickness, Color);
			Previous = Point;
		}
	}


	/**
	 * Qui porte le scanner, et où il regarde.
	 *
	 * Le CAP vient du contrôleur et non de l'acteur : en vue première personne le corps ne tourne
	 * pas avec la caméra, et un radar calé sur le corps serait faux dès que le joueur regarde de
	 * côté — l'écho apparaîtrait à gauche alors qu'il est droit devant.
	 */
	bool GetCarrier(const AFGObjectScanner* Scanner, FVector& OutLocation, float& OutYawDegrees)
	{
		const APawn* Pawn = Scanner->GetInstigator();
		if (!IsValid(Pawn))
		{
			return false;
		}

		OutLocation = Pawn->GetActorLocation();
		OutYawDegrees = Pawn->GetControlRotation().Yaw;
		return true;
	}

	/** Les échos à afficher : ceux du director (créatures) plus les nids, dans la portée. */
	void GatherContacts(const AFGObjectScanner* Scanner, const FVector& Origin,
		TArray<FHP_RadarContact>& OutContacts)
	{
		if (const AHP_FaunaDirector* Director = AHP_FaunaDirector::Get(Scanner))
		{
			Director->GetRadarContacts(Origin, RadarRangeCm, OutContacts);
		}

		for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
		{
			const UHP_NestComponent* Nest = Weak.Get();
			const AActor* Owner = IsValid(Nest) ? Nest->GetOwner() : nullptr;
			if (!IsValid(Owner))
			{
				continue;
			}

			const FVector Location = Owner->GetActorLocation();
			if (FVector::DistSquared2D(Location, Origin) <= FMath::Square(RadarRangeCm))
			{
				OutContacts.Add({ Location, EHP_ContactKind::Nest });
			}
		}
	}

	/**
	 * Un écho sur le cadran.
	 *
	 * Un contact HORS PORTÉE est collé au bord au lieu d'être écarté : c'est tout l'intérêt de
	 * l'appareil pour retrouver le dernier survivant d'une vague, qui est justement celui qui est
	 * trop loin pour tenir dans le disque. Le point est alors dessiné plus petit, pour qu'on ne
	 * confonde pas « au bord » avec « à 100 m pile ».
	 */
	void DrawContact(UCanvas* Canvas, const FVector2D& Center, float Radius, float YawDegrees,
		const FVector& Origin, const FHP_RadarContact& Contact, bool bHalfDial)
	{
		const FVector Delta = Contact.Location - Origin;

		// Repère du porteur : X vers l'avant, Y vers la droite, une rotation de -cap.
		const float Yaw = FMath::DegreesToRadians(YawDegrees);
		const float Forward = Delta.X * FMath::Cos(Yaw) + Delta.Y * FMath::Sin(Yaw);
		const float Right = -Delta.X * FMath::Sin(Yaw) + Delta.Y * FMath::Cos(Yaw);

		// Le cadran en bandeau ne montre que l'avant : ce qui est derrière n'a pas de place.
		if (bHalfDial && Forward < 0.f)
		{
			return;
		}

		FVector2D Offset(Right, -Forward);
		const float Distance = Offset.Size();
		const float Scale = Radius / RadarRangeCm;

		bool bClamped = false;
		if (Distance * Scale > Radius)
		{
			Offset = Offset / FMath::Max(Distance, 1.f) * (RadarRangeCm * 0.98f);
			bClamped = true;
		}

		const FVector2D Point = Center + Offset * Scale;
		const float Size = bClamped ? 2.f : 4.f;

		Canvas->K2_DrawTexture(nullptr, Point - FVector2D(Size * 0.5f, Size * 0.5f),
			FVector2D(Size, Size), FVector2D::ZeroVector, FVector2D::UnitVector,
			ContactColor(Contact.Kind), BLEND_Opaque);
	}

	/**
	 * Le cadran, sur toute la surface de la render target.
	 *
	 * ⚠️ CETTE SURFACE EST UN BANDEAU (256x64 mesuré), pas un écran : c'est la zone du nom de la
	 * cible, la seule que le jeu dessine en 2D. Un disque y tiendrait dans 64 pixels de haut et
	 * serait illisible — d'où un cadran DEMI-CIRCULAIRE ancré en bas, qui utilise toute la
	 * largeur : 180° devant le porteur, ce qui est exactement ce qu'on veut d'un radar de menace.
	 * Le format s'adapte si la surface devient carrée (notre propre matériau, plus tard).
	 */
	void PaintDial(AFGObjectScanner* Scanner, UCanvas* Canvas, float W, float H)
	{
		const bool bWideBand = (W > H * 1.6f);

		// En bandeau : origine en bas au centre, et on déborde vers le haut. En carré : au centre.
		const FVector2D Center = bWideBand ? FVector2D(W * 0.5f, H - 6.f) : FVector2D(W * 0.5f, H * 0.5f);
		const float Radius = bWideBand ? (H - 12.f) : (FMath::Min(W, H) * 0.5f - 6.f);

		// Texture nulle = `GWhiteTexture` côté moteur : c'est le rectangle plein du canvas.
		Canvas->K2_DrawTexture(nullptr, FVector2D::ZeroVector, FVector2D(W, H), FVector2D::ZeroVector,
			FVector2D::UnitVector, RadarColScreen, BLEND_Opaque);

		// Trois graduations de distance : la lecture d'un radar tient à ça.
		const int32 Segments = bWideBand ? 32 : 48;
		DrawArc(Canvas, Center, Radius, RadarColGridBright, bWideBand, 2.f, Segments);
		DrawArc(Canvas, Center, Radius * 0.66f, RadarColGrid, bWideBand, 1.f, Segments);
		DrawArc(Canvas, Center, Radius * 0.33f, RadarColGrid, bWideBand, 1.f, Segments);

		// L'axe de visée : droit devant, coupé près du porteur.
		Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y - Radius), FVector2D(Center.X, Center.Y - 6.f),
			1.f, RadarColGrid);
		if (!bWideBand)
		{
			Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y + 6.f), FVector2D(Center.X, Center.Y + Radius), 1.f, RadarColGrid);
		}
		Canvas->K2_DrawLine(FVector2D(Center.X - Radius, Center.Y), FVector2D(Center.X - 6.f, Center.Y), 1.f, RadarColGrid);
		Canvas->K2_DrawLine(FVector2D(Center.X + 6.f, Center.Y), FVector2D(Center.X + Radius, Center.Y), 1.f, RadarColGrid);

		// LES ÉCHOS, avant le porteur et le balayage : ceux-là doivent rester lisibles par-dessus.
		FVector CarrierLocation;
		float CarrierYaw = 0.f;
		if (GetCarrier(Scanner, CarrierLocation, CarrierYaw))
		{
			TArray<FHP_RadarContact> Contacts;
			GatherContacts(Scanner, CarrierLocation, Contacts);
			for (const FHP_RadarContact& Contact : Contacts)
			{
				DrawContact(Canvas, Center, Radius, CarrierYaw, CarrierLocation, Contact, bWideBand);
			}
		}

		// Le porteur : le point autour duquel tout le reste a un sens.
		Canvas->K2_DrawTexture(nullptr, Center - FVector2D(2.f, 2.f), FVector2D(4.f, 4.f),
			FVector2D::ZeroVector, FVector2D::UnitVector, RadarColSweep, BLEND_Opaque);

		// Le balayage : un aller-retour de 180° en bandeau, un tour complet sur un cadran rond.
		// Il ne révèle rien pour l'instant — il dit que l'appareil VIT, ce qu'un cadran figé ne
		// saurait pas dire.
		const UWorld* World = Scanner->GetWorld();
		const float Now = World ? World->GetTimeSeconds() : 0.f;
		const float Phase = FMath::Fmod(Now, 2.f) / 2.f;
		const float Angle = bWideBand ? (PI + Phase * PI) : (Phase * 2.f * PI);
		Canvas->K2_DrawLine(Center,
			Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius, 2.f, RadarColSweep);

		if (UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr)
		{
			Canvas->K2_DrawText(Font, TEXT("HP 100m"), FVector2D(4.f, 2.f), FVector2D(1.f, 1.f), RadarColText);
		}
	}
}

void FHP_ScannerRadar::RegisterHooks()
{
	// La doc SML est formelle : poser des hooks au temps de l'éditeur a un comportement
	// imprévisible et peut empêcher l'éditeur de s'ouvrir. `if (!WITH_EDITOR)` plutôt qu'un `#if` :
	// les erreurs de compilation restent visibles en build éditeur.
	if (!WITH_EDITOR)
	{
		// La sonde. `Tick` est VIRTUEL : macro UOBJECT, qui passe le CDO comme instance témoin
		// pour retrouver l'entrée de vtable — `SUBSCRIBE_METHOD` n'attraperait pas les appels qui
		// passent par la table (même leçon que `GetProductionCycleTime`, HP_IntegrityHooks.cpp).
		SUBSCRIBE_UOBJECT_METHOD_AFTER(AFGObjectScanner, Tick,
			[](AFGObjectScanner* Self, float DeltaTime)
			{
				FHP_ScannerRadar::OnScannerTick(Self, DeltaTime);
			});

		// LE DESSIN. `PaintScannerScreen` est un `BlueprintImplementableEvent` : le corps est dans
		// un Blueprint du jeu, mais son AMORCE C++ (celle qui appelle `ProcessEvent`) est une
		// fonction ordinaire, donc hookable. En *after*, on récupère la main sur le canvas du jeu
		// une fois qu'il a fini de peindre — et on peut donc le recouvrir entièrement.
		SUBSCRIBE_METHOD_AFTER(AFGObjectScanner::PaintScannerScreen,
			[](AFGObjectScanner* Self, UCanvas* Canvas, int32 Width, int32 Height)
			{
				FHP_ScannerRadar::OnPaintScreen(Self, Canvas, Width, Height);
			});
	}
}

void FHP_ScannerRadar::SetMode(EHP_RadarMode Mode)
{
	// Quitter `Full` doit TOUJOURS rendre son écran au scanner, y compris en passant à `Mire` ou
	// `Probe` : sinon l'appareil garde notre matériau et le jeu n'a plus aucun moyen de le reprendre.
	if (GMode == EHP_RadarMode::Full && Mode != EHP_RadarMode::Full)
	{
		RestoreScreen();
	}

	GMode = Mode;
	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
	GBpPaints = 0;
}

EHP_RadarMode FHP_ScannerRadar::GetMode()
{
	return GMode;
}

FString FHP_ScannerRadar::GetLastProbe()
{
	return GLastProbe;
}

/**
 * L'inventaire des matériaux du scanner, dans le log du jeu.
 *
 * Ce n'est pas de la curiosité : le canvas du jeu se limite au bandeau de titre, donc un radar
 * plein écran passera par NOTRE matériau posé sur le slot de l'écran. Encore faut-il savoir
 * lequel c'est, et sous quel nom de paramètre il attend sa texture.
 */
void FHP_ScannerRadar::DumpMaterials(AFGObjectScanner* Scanner)
{
	UE_LOG(LogHPScanner, Log, TEXT("[HP] ---- materiaux du scanner ----"));

	if (const UMaterialInterface* Screen1P = Scanner->mScreenMaterial1P)
	{
		UE_LOG(LogHPScanner, Log, TEXT("[HP] mScreenMaterial1P = %s"), *Screen1P->GetName());
	}
	if (const UMaterialInterface* Screen3P = Scanner->mScreenMaterial3P)
	{
		UE_LOG(LogHPScanner, Log, TEXT("[HP] mScreenMaterial3P = %s"), *Screen3P->GetName());
	}

	const USkeletalMeshComponent* Mesh = Scanner->mScannerSkeletalMesh;
	if (!Mesh)
	{
		UE_LOG(LogHPScanner, Warning, TEXT("[HP] mScannerSkeletalMesh est nul — rien a inventorier."));
		return;
	}

	const int32 Count = Mesh->GetNumMaterials();
	UE_LOG(LogHPScanner, Log, TEXT("[HP] mesh %s : %d slot(s)"), *Mesh->GetName(), Count);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		UMaterialInterface* Material = Mesh->GetMaterial(Index);
		if (!Material)
		{
			UE_LOG(LogHPScanner, Log, TEXT("[HP]   slot %d : (vide)"), Index);
			continue;
		}

		UE_LOG(LogHPScanner, Log, TEXT("[HP]   slot %d : %s"), Index, *Material->GetName());

		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Material->GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			UE_LOG(LogHPScanner, Log, TEXT("[HP]       texture: %s"), *Info.Name.ToString());
		}

		Infos.Reset();
		Ids.Reset();
		Material->GetAllScalarParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			UE_LOG(LogHPScanner, Log, TEXT("[HP]       scalaire: %s"), *Info.Name.ToString());
		}
	}

	UE_LOG(LogHPScanner, Log, TEXT("[HP] ---- fin inventaire ----"));
}

bool FHP_ScannerRadar::InstallFullScreen(AFGObjectScanner* Scanner)
{
	USkeletalMeshComponent* Mesh = Scanner->mScannerSkeletalMesh;
	if (!Mesh)
	{
		return false;
	}

	// Déjà installé sur ce mesh : le jeu recrée son matériau d'écran à chaque équipement et à
	// chaque changement de vue, donc on revérifie — mais on ne réinstalle que si on a perdu la place.
	if (GOverriddenMesh.Get() == Mesh && GOwnMaterial.IsValid()
		&& Mesh->GetMaterial(GOverriddenSlot) == GOwnMaterial.Get())
	{
		return true;
	}

	const int32 Slot = FindScreenSlot(Mesh);
	if (Slot == INDEX_NONE)
	{
		UE_LOG(LogHPScanner, Warning, TEXT("[HP] pas de slot d'ecran sur le mesh du scanner."));
		return false;
	}

	if (!GOwnRT.IsValid())
	{
		UCanvasRenderTarget2D* Created = UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(
			Scanner, UCanvasRenderTarget2D::StaticClass(), OwnScreenSize, OwnScreenSize);

		if (Created)
		{
			// sRGB EXPLICITE. Par défaut une render target naît en `RTF_RGBA16f`, donc LINÉAIRE,
			// alors qu'un `TextureSampleParameter2D` d'éditeur est réglé sur `Color` (sRGB) — sa
			// texture par défaut l'étant. Laisser les deux en désaccord donne soit un refus de
			// compilation côté matériau, soit un cadran délavé. On s'aligne sur le matériau, et
			// 8 bits suffisent largement pour un cadran de 256 pixels.
			Created->RenderTargetFormat = RTF_RGBA8_SRGB;
			Created->UpdateResource();
		}

		GOwnRT.Reset(Created);
	}

	if (!GOwnMaterial.IsValid())
	{
		UMaterialInterface* Parent = LoadScreenMaterial();
		if (!Parent)
		{
			UE_LOG(LogHPScanner, Error,
				TEXT("[HP] aucun materiau d'ecran chargeable — voir docs/recette_materiau_ecran_radar.md."));
			return false;
		}

		GOwnMaterial.Reset(UMaterialInstanceDynamic::Create(Parent, Scanner));
		if (!GOwnMaterial.IsValid())
		{
			return false;
		}

		// On pousse la texture sous les TROIS noms possibles : un paramètre inconnu est ignoré sans
		// dégât, alors qu'un nom manquant laisse un écran noir sans le moindre message.
		for (const TCHAR* Param : ScreenTextureParams)
		{
			GOwnMaterial->SetTextureParameterValue(Param, GOwnRT.Get());
		}
	}

	// L'original, pour pouvoir le rendre. Sans ça, `/radar off` laisserait l'écran à nous jusqu'au
	// rechargement de la partie.
	if (GOverriddenMesh.Get() != Mesh)
	{
		GOriginalMaterial = Mesh->GetMaterial(Slot);
	}
	GOverriddenMesh = Mesh;
	GOverriddenSlot = Slot;

	Mesh->SetMaterial(Slot, GOwnMaterial.Get());
	return true;
}

void FHP_ScannerRadar::RestoreScreen()
{
	if (USkeletalMeshComponent* Mesh = GOverriddenMesh.Get())
	{
		if (GOverriddenSlot != INDEX_NONE)
		{
			// Rendre `nullptr` remet le matériau du mesh d'origine : c'est le bon comportement même
			// si l'original a été ramassé entre-temps.
			Mesh->SetMaterial(GOverriddenSlot, GOriginalMaterial.Get());
		}
	}

	GOverriddenMesh.Reset();
	GOriginalMaterial.Reset();
	GOverriddenSlot = INDEX_NONE;
	GOwnMaterial.Reset();
	GOwnRT.Reset();
}

void FHP_ScannerRadar::RequestMaterialDump()
{
	GWantMaterialDump = true;
}

void FHP_ScannerRadar::OnPaintScreen(AFGObjectScanner* Scanner, UCanvas* Canvas, int32 Width, int32 Height)
{
	++GBpPaints;

	if (GMode != EHP_RadarMode::Mire || !IsValid(Scanner) || !Canvas || Width <= 0 || Height <= 0)
	{
		return;
	}

	// Le jeu vient de réécrire le nom de la cible : on repasse derrière lui, sur SON canvas déjà
	// ouvert (surtout pas de Begin/EndDrawCanvasToRenderTarget ici, qui écraserait le contexte de
	// rendu en cours). Ça n'arrive qu'au changement de cible — le dessin de chaque frame, lui, est
	// dans OnScannerTick.
	PaintDial(Scanner, Canvas, static_cast<float>(Width), static_cast<float>(Height));
}

void FHP_ScannerRadar::OnScannerTick(AFGObjectScanner* Scanner, float DeltaTime)
{
	if (GMode == EHP_RadarMode::Off || !IsValid(Scanner))
	{
		return;
	}

	// ⚠️ Un hook natif est posé sur le PROCESSUS : il se déclenche pour tous les mondes, y compris
	// un serveur dédié ou une session PIE. Sans monde ni viewport, il n'y a pas d'écran à peindre.
	const UWorld* World = Scanner->GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// Les deux membres privés qu'on lit, et la raison de la déclaration `Friend`.
	UCanvasRenderTarget2D* RT = Scanner->mScreenCanvasRenderTarget2D;
	const TSubclassOf<UFGItemDescriptor> Descriptor = Scanner->mCurrentScannableDescriptor;

	++GTicks;

	if (GWantMaterialDump)
	{
		GWantMaterialDump = false;
		DumpMaterials(Scanner);
	}

	// LE DESSIN DE CHAQUE FRAME. C'est ici et pas dans OnPaintScreen : mesuré à 0 appel/s, le jeu
	// ne repeint son bandeau qu'au changement de cible. Une image qui doit vivre (balayage, blips)
	// se redessine donc depuis le tick, sur notre propre contexte de rendu.
	//
	// En mode `Full` on peint DANS NOTRE render target, celle que notre matériau affiche sur tout
	// l'écran ; en mode `Mire`, dans celle du jeu, c'est-à-dire son bandeau de titre.
	UCanvasRenderTarget2D* Target = nullptr;
	if (GMode == EHP_RadarMode::Full && InstallFullScreen(Scanner))
	{
		Target = GOwnRT.Get();
	}
	else if (GMode == EHP_RadarMode::Mire)
	{
		Target = RT;
	}

	if (Target)
	{
		UCanvas* Canvas = nullptr;
		FVector2D Size = FVector2D::ZeroVector;
		FDrawToRenderTargetContext Context;

		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(Scanner, Target, Canvas, Size, Context);
		if (Canvas && Size.X > 0.f && Size.Y > 0.f)
		{
			PaintDial(Scanner, Canvas, Size.X, Size.Y);
			++GPaints;
		}
		UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(Scanner, Context);
	}

	if ((GSinceReport += DeltaTime) < 1.f)
	{
		return;
	}

	const TCHAR* Surface = (GMode == EHP_RadarMode::Full)
		? (GOwnMaterial.IsValid() ? TEXT("ecran entier (notre materiau)") : TEXT("ECHEC de la prise d'ecran"))
		: TEXT("bandeau du jeu");

	GLastProbe = RT
		? FString::Printf(TEXT("%s | RT %dx%d | cible: %s | %d tick/s | %d dessin/s"),
			Surface, RT->SizeX, RT->SizeY, *DescribeDescriptor(Descriptor), GTicks, GPaints)
		: FString::Printf(TEXT("%s | PAS DE RENDER TARGET | cible: %s | %d tick/s"),
			Surface, *DescribeDescriptor(Descriptor), GTicks);

	UE_LOG(LogHPScanner, Log, TEXT("[HP] scanner: %s"), *GLastProbe);

	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
	GBpPaints = 0;
}
