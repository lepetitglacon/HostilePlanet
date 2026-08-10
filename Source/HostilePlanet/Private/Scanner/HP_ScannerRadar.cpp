#include "Scanner/HP_ScannerRadar.h"

#include "Equipment/FGObjectScanner.h"
#include "Resources/FGItemDescriptor.h"

#include "Fauna/HP_FaunaDirector.h"
#include "Nests/HP_NestComponent.h"
#include "Scanner/HP_RadarContact.h"
#include "Scanner/HP_RadarScanDescriptor.h"

#include "FGUnlockSubsystem.h"

#include "GameFramework/Pawn.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
	// Le mode de JEU par défaut : le cadran suit la cible sélectionnée sur l'appareil. Les autres
	// modes sont des outils de développement, et il faut les demander.
	EHP_RadarMode GMode = EHP_RadarMode::Auto;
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

	/** Le quad posé devant l'écran. Détruit dès qu'on quitte le mode. */
	TWeakObjectPtr<UStaticMeshComponent> GQuad;

	// Placement du quad dans le repère du mesh du scanner, TROUVÉ À L'ŒIL en jeu le 2026-08-10 avec
	// `/radar offset|rot|size`. Ces valeurs n'ont aucune justification théorique : elles collent au
	// mesh du scanner tel qu'il est, et ne se recalculent pas — elles se remesurent.
	FVector GQuadOffset(0.4f, -1.8f, 4.f);
	FRotator GQuadRotation(180.f, 0.f, 270.f);
	float GQuadScale = 0.074f;

	/** Notre écran est carré : un cadran rond y tient, ce qu'un bandeau 256x64 ne permet pas. */
	constexpr int32 OwnScreenSize = 512;

	/**
	 * Le matériau qui portera notre image — DES MATÉRIAUX DU JEU, et c'est tout l'enjeu.
	 *
	 * ⚠️ NE PAS REMETTRE ICI UN MATÉRIAU DU MOD. Quatre crashes l'ont établi le 2026-08-10 : les
	 * shaders de `M_HP_ScannerScreen` sont bien compilés et bien livrés (retrouvés dans
	 * `ShaderArchive-HostilePlanet-PCD3D_SM6`), mais D3D12 refuse tout pipeline qui les utilise —
	 * sur mesh à os comme sur mesh statique —, et Unreal traite ça comme une erreur FATALE. Ce que
	 * ce cook produit pour un matériau de mod n'est pas consommable par le jeu empaqueté.
	 *
	 * Les matériaux du jeu, eux, ont leurs shaders dans la bibliothèque du jeu : ils marchent par
	 * construction. `MM_SignRT` est celui des panneaux d'affichage — il est FAIT pour montrer une
	 * render target, ce qui est exactement notre besoin.
	 */
	const TCHAR* QuadMaterialPaths[] = {
		TEXT("/Game/FactoryGame/Buildable/Factory/SignDigital/Material/MM_SignRT.MM_SignRT"),
		TEXT("/Game/FactoryGame/Equipment/BoomBox/MI/MI_BoomBox_Display_temp_1p.MI_BoomBox_Display_temp_1p"),
		TEXT("/Game/FactoryGame/Equipment/BoomBox/MI/MI_BoomBox_Display_temp.MI_BoomBox_Display_temp"),
		TEXT("/Game/FactoryGame/Buildable/Factory/BlueprintDesigner/Material/MI_BlueprintDesigner_Display_01.MI_BlueprintDesigner_Display_01"),
		TEXT("/Game/FactoryGame/Buildable/Factory/SmartPowerSwitch/Material/MM_SmartPowerSwitch_Screens.MM_SmartPowerSwitch_Screens"),
		TEXT("/Game/FactoryGame/Buildable/Factory/SignDigital/Material/MM_SignEmissive.MM_SignEmissive"),
		// [6] L'ÉCRAN DU SCANNER LUI-MÊME. C'est le matériau que le jeu utilise pour TOUTES ses
		// cibles : son fond, ses scanlines, son arc de distance. Le mettre sur notre quad, c'est
		// afficher le radar dans exactement la même vitrine que les autres modes — à ceci près que
		// son paramètre `Text` est mappé sur le bandeau de titre, pas sur toute la surface.
		TEXT("/Game/FactoryGame/Equipment/ObjectScanner/Material/ObjectScannerScreenStatic.ObjectScannerScreenStatic"),
	};

	/**
	 * Le matériau retenu après comparaison en jeu : `MI_BlueprintDesigner_Display_01`, le seul des
	 * six à rendre notre image sans la délaver ni la traiter comme un masque à teinter.
	 */
	int32 GMaterialChoice = 3;

	/**
	 * Le mesh du quad : un simple plan. Les formes de base du moteur ne sont pas garanties
	 * présentes dans un jeu empaqueté — d'où la liste, et le repli sur une copie dans le mod.
	 */
	const TCHAR* QuadMeshPaths[] = {
		TEXT("/HostilePlanet/UI/SM_HP_ScreenQuad.SM_HP_ScreenQuad"),
		TEXT("/Engine/BasicShapes/Plane.Plane"),
		TEXT("/Engine/BasicShapes/Cube.Cube"),
	};

	/**
	 * Un paramètre de texture qu'on ne doit PAS écraser avec notre cadran : une normale ou un
	 * masque remplacés par une image verte donnent un rendu absurde. Tout le reste reçoit notre
	 * render target — on ne connaît pas d'avance le nom qu'attend le matériau du jeu, et un
	 * paramètre de trop est sans conséquence là où un paramètre manquant laisse un écran noir.
	 */
	bool IsMaskLikeParameter(const FName& Name)
	{
		const FString Text = Name.ToString().ToLower();
		return Text.Contains(TEXT("normal")) || Text.Contains(TEXT("mask"))
			|| Text.Contains(TEXT("rough")) || Text.Contains(TEXT("noise"));
	}

	// --- Palette du cadran -------------------------------------------------------
	// Le vert phosphore d'un tube : c'est la convention du radar, et surtout ça ne se confond avec
	// rien dans Satisfactory, où tout est orange.
	const FLinearColor RadarColScreen(0.00f, 0.01f, 0.005f, 1.f);
	const FLinearColor RadarColGrid(0.06f, 0.55f, 0.24f, 1.f);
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

	// --- Cadence : un radar ne coûte que ce qu'on le laisse coûter ----------------
	//
	// Redessiner une image de 512x512 à 45 images par seconde, c'est 45 résolutions de render
	// target et quelques centaines d'appels de canvas par seconde, pour un écran de cinq
	// centimètres. Deux fréquences distinctes suffisent, et ce sont celles d'un vrai radar :
	// l'AIGUILLE tourne (assez souvent pour être fluide), les ÉCHOS ne se recalculent qu'au
	// passage de l'aiguille.

	/** Redessins par seconde. 15 suffit pour une aiguille lisible ; 45 ne se voit pas davantage. */
	constexpr float RadarRedrawHz = 15.f;

	/** Durée d'un tour d'aiguille. C'est AUSSI la période de rafraîchissement des échos. */
	constexpr float RadarSweepSeconds = 2.f;

	/** Échos figés au dernier passage de l'aiguille, et l'instant de ce passage. */
	TArray<FHP_RadarContact> GContacts;
	float GContactsRefreshedAt = -1000.f;
	float GLastRedrawAt = -1000.f;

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

	/** Le mesh du quad, premier chemin qui répond. */
	UStaticMesh* LoadQuadMesh()
	{
		for (const TCHAR* Path : QuadMeshPaths)
		{
			// ⚠️ `LoadObject` et pas `ConstructorHelpers` : hors constructeur, un FObjectFinder
			// compile mais tue le chargement de la partie (piège déjà payé sur la tourelle).
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path))
			{
				UE_LOG(LogHPScanner, Log, TEXT("[HP] mesh du quad : %s"), Path);
				return Mesh;
			}
			UE_LOG(LogHPScanner, Warning, TEXT("[HP] mesh absent du paquet : %s"), Path);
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
		const FVector& Origin, const FHP_RadarContact& Contact, bool bHalfDial, float Brightness)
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
		const float Size = (bClamped ? 5.f : 9.f) * FMath::Max(Radius / 120.f, 1.f);

		// La PERSISTANCE DU PHOSPHORE : un écho brille au passage de l'aiguille puis s'éteint
		// lentement. Ce n'est pas qu'une coquetterie — c'est ce qui rend lisible un affichage
		// rafraîchi deux fois par seconde au lieu de quarante-cinq : l'œil lit une trace qui
		// s'efface, pas une image qui saute.
		FLinearColor Color = ContactColor(Contact.Kind);
		Color.R *= Brightness; Color.G *= Brightness; Color.B *= Brightness;

		Canvas->K2_DrawTexture(nullptr, Point - FVector2D(Size * 0.5f, Size * 0.5f),
			FVector2D(Size, Size), FVector2D::ZeroVector, FVector2D::UnitVector,
			Color, BLEND_Opaque);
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

		// L'ÉPAISSEUR SUIT LA RÉSOLUTION. Un trait d'un pixel, dessiné dans une image de 512 puis
		// réduit à la taille d'un écran de 5 cm, devient un pointillé gris : c'est ce qui donnait
		// ce rendu grésillant. On dessine donc en unités relatives, pas en pixels.
		const float Unit = FMath::Max(FMath::Min(W, H) / 128.f, 1.f);

		// En bandeau : origine en bas au centre, et on déborde vers le haut. En carré : au centre.
		const FVector2D Center = bWideBand ? FVector2D(W * 0.5f, H - 6.f) : FVector2D(W * 0.5f, H * 0.5f);
		const float Radius = bWideBand ? (H - 12.f) : (FMath::Min(W, H) * 0.5f - 6.f);

		// Texture nulle = `GWhiteTexture` côté moteur : c'est le rectangle plein du canvas.
		Canvas->K2_DrawTexture(nullptr, FVector2D::ZeroVector, FVector2D(W, H), FVector2D::ZeroVector,
			FVector2D::UnitVector, RadarColScreen, BLEND_Opaque);

		// Trois graduations de distance : la lecture d'un radar tient à ça.
		const int32 Segments = bWideBand ? 48 : 96;
		DrawArc(Canvas, Center, Radius, RadarColGridBright, bWideBand, 3.f * Unit, Segments);
		DrawArc(Canvas, Center, Radius * 0.66f, RadarColGrid, bWideBand, 1.5f * Unit, Segments);
		DrawArc(Canvas, Center, Radius * 0.33f, RadarColGrid, bWideBand, 1.5f * Unit, Segments);

		// L'axe de visée : droit devant, coupé près du porteur.
		Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y - Radius), FVector2D(Center.X, Center.Y - 6.f * Unit),
			1.5f * Unit, RadarColGrid);
		if (!bWideBand)
		{
			Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y + 6.f * Unit), FVector2D(Center.X, Center.Y + Radius), 1.5f * Unit, RadarColGrid);
		}
		Canvas->K2_DrawLine(FVector2D(Center.X - Radius, Center.Y), FVector2D(Center.X - 6.f * Unit, Center.Y), 1.5f * Unit, RadarColGrid);
		Canvas->K2_DrawLine(FVector2D(Center.X + 6.f * Unit, Center.Y), FVector2D(Center.X + Radius, Center.Y), 1.5f * Unit, RadarColGrid);

		// LES ÉCHOS, avant le porteur et l'aiguille : ceux-là doivent rester lisibles par-dessus.
		//
		// Ils ne sont PAS recalculés ici : `GContacts` est figé au dernier passage de l'aiguille
		// (voir OnScannerTick). Un radar qui rafraîchit tout à chaque image coûte cher et ne dit
		// rien de plus — celui-ci fait un tour toutes les deux secondes, comme un vrai.
		const UWorld* DialWorld = Scanner->GetWorld();
		const float DialNow = DialWorld ? DialWorld->GetTimeSeconds() : 0.f;
		const float SweepPhase = FMath::Fmod(DialNow, RadarSweepSeconds) / RadarSweepSeconds;

		FVector CarrierLocation;
		float CarrierYaw = 0.f;
		if (GetCarrier(Scanner, CarrierLocation, CarrierYaw))
		{
			for (const FHP_RadarContact& Contact : GContacts)
			{
				// Depuis combien de tour l'aiguille est-elle passée sur cet écho ? L'angle du blip
				// à l'écran, comparé à celui de l'aiguille, donne la réponse sans rien mémoriser.
				const FVector Delta = Contact.Location - CarrierLocation;
				const float Yaw = FMath::DegreesToRadians(CarrierYaw);
				const float Forward = Delta.X * FMath::Cos(Yaw) + Delta.Y * FMath::Sin(Yaw);
				const float Right = -Delta.X * FMath::Sin(Yaw) + Delta.Y * FMath::Cos(Yaw);

				const float BlipAngle = FMath::Atan2(-Forward, Right) / (2.f * PI) + 0.5f; // 0..1
				float Since = SweepPhase - BlipAngle;
				if (Since < 0.f)
				{
					Since += 1.f;
				}

				// Pleine intensité au passage, puis extinction sur les trois quarts du tour.
				const float Brightness = FMath::Lerp(1.f, 0.25f, FMath::Clamp(Since / 0.75f, 0.f, 1.f));
				DrawContact(Canvas, Center, Radius, CarrierYaw, CarrierLocation, Contact, bWideBand, Brightness);
			}
		}

		// Le porteur : le point autour duquel tout le reste a un sens.
		Canvas->K2_DrawTexture(nullptr, Center - FVector2D(3.f * Unit, 3.f * Unit), FVector2D(6.f * Unit, 6.f * Unit),
			FVector2D::ZeroVector, FVector2D::UnitVector, RadarColSweep, BLEND_Opaque);

		// Le balayage : un aller-retour de 180° en bandeau, un tour complet sur un cadran rond.
		// Il ne révèle rien pour l'instant — il dit que l'appareil VIT, ce qu'un cadran figé ne
		// saurait pas dire.
		const float Phase = SweepPhase;
		const float Angle = bWideBand ? (PI + Phase * PI) : (Phase * 2.f * PI);
		Canvas->K2_DrawLine(Center,
			Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius, 3.f * Unit, RadarColSweep);

		if (UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr)
		{
			Canvas->K2_DrawText(Font, TEXT("HP 100m"), FVector2D(5.f * Unit, 4.f * Unit), FVector2D(Unit, Unit), RadarColText);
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

	// Les sockets et les os donnent des points d'ancrage NOMMÉS : s'il en existe un devant
	// l'écran, le quad s'y attache et on s'épargne le réglage à l'aveugle.
	for (const FName& Socket : Mesh->GetAllSocketNames())
	{
		const FVector Location = Mesh->GetSocketTransform(Socket, RTS_Component).GetLocation();
		UE_LOG(LogHPScanner, Log, TEXT("[HP]   socket %s @ (%.1f, %.1f, %.1f)"),
			*Socket.ToString(), Location.X, Location.Y, Location.Z);
	}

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

	// Déjà en place : on ne fait que rafraîchir son placement, réglable en jeu.
	if (UStaticMeshComponent* Existing = GQuad.Get())
	{
		if (Existing->GetAttachParent() == Mesh)
		{
			Existing->SetRelativeLocationAndRotation(GQuadOffset, GQuadRotation);
			Existing->SetRelativeScale3D(FVector(GQuadScale));
			return true;
		}
		RestoreScreen(); // le scanner a changé (rééquipement) : on repart proprement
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
			// compilation côté matériau, soit un cadran délavé.
			Created->RenderTargetFormat = RTF_RGBA8_SRGB;
			Created->UpdateResource();
		}

		GOwnRT.Reset(Created);
	}

	if (!GOwnMaterial.IsValid())
	{
		// On commence au matériau choisi et on continue dans la liste : `/radar mat n` sert à les
		// comparer en jeu, parce qu'ils ne composent pas tous la texture de la même façon — l'un
		// la prend pour une image, l'autre pour un masque à colorer.
		UMaterialInterface* Parent = nullptr;
		const int32 Count = UE_ARRAY_COUNT(QuadMaterialPaths);
		for (int32 Step = 0; Step < Count && !Parent; ++Step)
		{
			const int32 Index = (GMaterialChoice + Step) % Count;
			Parent = LoadObject<UMaterialInterface>(nullptr, QuadMaterialPaths[Index]);
			if (Parent)
			{
				UE_LOG(LogHPScanner, Log, TEXT("[HP] materiau du quad [%d] : %s"), Index, QuadMaterialPaths[Index]);
			}
			else
			{
				UE_LOG(LogHPScanner, Warning, TEXT("[HP] materiau absent : %s"), QuadMaterialPaths[Index]);
			}
		}

		if (!Parent)
		{
			UE_LOG(LogHPScanner, Error, TEXT("[HP] aucun materiau d'affichage disponible."));
			return false;
		}

		GOwnMaterial.Reset(UMaterialInstanceDynamic::Create(Parent, Scanner));
		if (!GOwnMaterial.IsValid())
		{
			return false;
		}

		// On ne devine pas le nom du paramètre : on les ÉNUMÈRE, on les journalise (pour pouvoir
		// corriger sans une nouvelle partie de devinettes), et on pousse notre render target dans
		// chacun de ceux qui ne sont pas des masques.
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Parent->GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			const bool bSkip = IsMaskLikeParameter(Info.Name);
			UE_LOG(LogHPScanner, Log, TEXT("[HP]   texture '%s'%s"), *Info.Name.ToString(),
				bSkip ? TEXT(" (ignore)") : TEXT(" <- cadran"));
			if (!bSkip)
			{
				GOwnMaterial->SetTextureParameterValue(Info.Name, GOwnRT.Get());
			}
		}

		// Les scalaires et les couleurs du matériau du jeu décident de la façon dont il TEINTE
		// notre image — c'est ce qui rend le cadran délavé. On les journalise avec leur valeur
		// courante : c'est la seule façon de savoir lesquels neutraliser, sans deviner.
		Infos.Reset(); Ids.Reset();
		Parent->GetAllScalarParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			float Value = 0.f;
			Parent->GetScalarParameterValue(Info, Value);
			UE_LOG(LogHPScanner, Log, TEXT("[HP]   scalaire '%s' = %.3f"), *Info.Name.ToString(), Value);
		}

		Infos.Reset(); Ids.Reset();
		Parent->GetAllVectorParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& Info : Infos)
		{
			FLinearColor Value = FLinearColor::Black;
			Parent->GetVectorParameterValue(Info, Value);
			UE_LOG(LogHPScanner, Log, TEXT("[HP]   couleur '%s' = (%.2f, %.2f, %.2f, %.2f)"),
				*Info.Name.ToString(), Value.R, Value.G, Value.B, Value.A);
		}
	}

	UStaticMesh* QuadMesh = LoadQuadMesh();
	if (!QuadMesh)
	{
		UE_LOG(LogHPScanner, Error, TEXT("[HP] aucun mesh de quad disponible — copier un Plane dans /HostilePlanet/UI/."));
		return false;
	}

	UStaticMeshComponent* Quad = NewObject<UStaticMeshComponent>(Scanner);
	Quad->SetStaticMesh(QuadMesh);
	Quad->SetMaterial(0, GOwnMaterial.Get());
	Quad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Quad->SetCastShadow(false);

	// Le quad doit suivre EXACTEMENT les règles de visibilité de l'écran qu'il recouvre : le mesh
	// première personne n'est visible que par son porteur, et un quad qui l'ignorerait flotterait
	// devant les autres joueurs, sans appareil derrière.
	Quad->SetOnlyOwnerSee(Mesh->bOnlyOwnerSee);
	Quad->SetOwnerNoSee(Mesh->bOwnerNoSee);

	Quad->RegisterComponent();
	Quad->AttachToComponent(Mesh, FAttachmentTransformRules::KeepRelativeTransform);
	Quad->SetRelativeLocationAndRotation(GQuadOffset, GQuadRotation);
	Quad->SetRelativeScale3D(FVector(GQuadScale));

	GQuad = Quad;
	return true;
}

void FHP_ScannerRadar::RestoreScreen()
{
	if (UStaticMeshComponent* Quad = GQuad.Get())
	{
		Quad->DestroyComponent();
	}
	GQuad.Reset();
	GOwnMaterial.Reset();
	GOwnRT.Reset();
}

void FHP_ScannerRadar::SetQuadOffset(const FVector& OffsetCm)
{
	// ABSOLU et non cumulatif : une valeur qu'on lit à l'écran est une valeur qu'on peut recopier
	// dans le code. Avec des commandes additives, retrouver un réglage perdu demande de refaire
	// toute la suite de gestes dans le bon ordre.
	GQuadOffset = OffsetCm;
}

void FHP_ScannerRadar::SetQuadRotation(const FRotator& Rotation)
{
	GQuadRotation = Rotation;
}

void FHP_ScannerRadar::SetQuadScale(float Scale)
{
	GQuadScale = FMath::Clamp(Scale, 0.001f, 10.f);
}

void FHP_ScannerRadar::SetMaterialChoice(int32 Index)
{
	GMaterialChoice = FMath::Clamp(Index, 0, UE_ARRAY_COUNT(QuadMaterialPaths) - 1);
	GOwnMaterial.Reset(); // le prochain passage reconstruira l'instance sur le nouveau parent
	if (UStaticMeshComponent* Quad = GQuad.Get())
	{
		Quad->DestroyComponent();
		GQuad.Reset();
	}
}

int32 FHP_ScannerRadar::GetMaterialCount()
{
	return UE_ARRAY_COUNT(QuadMaterialPaths);
}

FString FHP_ScannerRadar::GetQuadPlacement()
{
	return FString::Printf(TEXT("offset (%.1f, %.1f, %.1f) | rot (%.1f, %.1f, %.1f) | echelle %.3f"),
		GQuadOffset.X, GQuadOffset.Y, GQuadOffset.Z,
		GQuadRotation.Pitch, GQuadRotation.Yaw, GQuadRotation.Roll, GQuadScale);
}

bool FHP_ScannerRadar::UnlockRadarTarget(UObject* WorldContext)
{
	AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(WorldContext);
	if (!Unlocks)
	{
		return false;
	}

	FScannableObjectData Data;
	Data.ItemDescriptor = UHP_RadarScanDescriptor::StaticClass();
	// Le radar est une fonction de CET appareil : sans cette restriction, les tours radar du jeu
	// hériteraient de la cible et proposeraient de scanner un mode d'affichage.
	Data.ActorsAllowedToScan.Add(AFGObjectScanner::StaticClass());

	Unlocks->UnlockScannableObject(Data);
	return true;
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
	// LE MODE. En `Auto`, c'est la roue du scanner qui commande : le cadran n'existe que si le
	// joueur a choisi notre cible. Sortir de cette cible rend l'écran au jeu, sans rien à défaire —
	// le quad est détruit, pas caché, pour ne rien coûter quand il ne sert pas.
	const bool bRadarSelected = (Descriptor == UHP_RadarScanDescriptor::StaticClass());
	if (GMode == EHP_RadarMode::Auto && !bRadarSelected && GQuad.IsValid())
	{
		RestoreScreen();
	}

	const bool bWantQuad = (GMode == EHP_RadarMode::Full)
		|| (GMode == EHP_RadarMode::Auto && bRadarSelected);

	UCanvasRenderTarget2D* Target = nullptr;
	if (bWantQuad && InstallFullScreen(Scanner))
	{
		Target = GOwnRT.Get();
	}
	else if (GMode == EHP_RadarMode::Mire)
	{
		Target = RT;
	}

	const float Now = World->GetTimeSeconds();

	// LE SCAN. Les échos ne se relèvent qu'une fois par tour d'aiguille : c'est la partie chère
	// (parcours des groupes du director et des nids), et deux relevés par seconde suffisent à
	// suivre une créature qui court. Entre deux, l'écran affiche la dernière image du monde —
	// exactement ce que fait un radar.
	if (Target && Now - GContactsRefreshedAt >= RadarSweepSeconds)
	{
		GContactsRefreshedAt = Now;
		GContacts.Reset();

		FVector CarrierLocation;
		float CarrierYaw = 0.f;
		if (GetCarrier(Scanner, CarrierLocation, CarrierYaw))
		{
			GatherContacts(Scanner, CarrierLocation, GContacts);
		}
	}

	// LE DESSIN, plafonné. Redessiner 45 fois par seconde une image de 512x512 pour un écran de
	// cinq centimètres, c'est payer plein tarif une différence que personne ne voit.
	if (Target && Now - GLastRedrawAt < 1.f / RadarRedrawHz)
	{
		Target = nullptr;
	}

	if (Target)
	{
		GLastRedrawAt = Now;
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
