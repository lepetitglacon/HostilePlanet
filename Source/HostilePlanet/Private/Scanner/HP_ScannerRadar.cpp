#include "Scanner/HP_ScannerRadar.h"

#include "Equipment/FGObjectScanner.h"
#include "Resources/FGItemDescriptor.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Patching/NativeHookManager.h"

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

	// --- Palette du cadran -------------------------------------------------------
	// Le vert phosphore d'un tube : c'est la convention du radar, et surtout ça ne se confond avec
	// rien dans Satisfactory, où tout est orange.
	const FLinearColor RadarColScreen(0.01f, 0.04f, 0.02f, 1.f);
	const FLinearColor RadarColGrid(0.10f, 0.45f, 0.22f, 1.f);
	const FLinearColor RadarColGridBright(0.16f, 0.70f, 0.34f, 1.f);
	const FLinearColor RadarColSweep(0.45f, 1.00f, 0.60f, 1.f);
	const FLinearColor RadarColText(0.55f, 1.00f, 0.70f, 1.f);

	FString DescribeDescriptor(TSubclassOf<UFGItemDescriptor> Descriptor)
	{
		return Descriptor ? Descriptor->GetName() : FString(TEXT("aucune"));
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
	GMode = Mode;
	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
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
	if (GMode == EHP_RadarMode::Mire && RT)
	{
		UCanvas* Canvas = nullptr;
		FVector2D Size = FVector2D::ZeroVector;
		FDrawToRenderTargetContext Context;

		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(Scanner, RT, Canvas, Size, Context);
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

	GLastProbe = RT
		? FString::Printf(TEXT("RT %dx%d | cible: %s | %d tick/s | %d dessin/s | %d repeinte(s) du jeu/s"),
			RT->SizeX, RT->SizeY, *DescribeDescriptor(Descriptor), GTicks, GPaints, GBpPaints)
		: FString::Printf(TEXT("PAS DE RENDER TARGET | cible: %s | %d tick/s"),
			*DescribeDescriptor(Descriptor), GTicks);

	UE_LOG(LogHPScanner, Log, TEXT("[HP] scanner: %s"), *GLastProbe);

	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
	GBpPaints = 0;
}
