#include "Fauna/HP_FaunaSteering.h"

void HP_FaunaSteering::Steer(TArrayView<FHP_SteeringAgent> Agents, const FVector* Destination,
	const FHP_SteeringParams& Params)
{
	const int32 Num = Agents.Num();
	if (Num == 0)
	{
		return;
	}

	// La cellule fait le rayon de voisinage : tout voisin possible d'un agent est dans les 27
	// cellules autour de la sienne, jamais plus loin.
	const float CellSize = FMath::Max(Params.NeighborRadius, 100.f);
	const auto CellOf = [CellSize](const FVector& P)
	{
		return FIntVector(
			FMath::FloorToInt(P.X / CellSize),
			FMath::FloorToInt(P.Y / CellSize),
			FMath::FloorToInt(P.Z / CellSize));
	};

	TMap<FIntVector, TArray<int32>> Grid;
	Grid.Reserve(Num);
	for (int32 Index = 0; Index < Num; ++Index)
	{
		Grid.FindOrAdd(CellOf(Agents[Index].Position)).Add(Index);
	}

	const float SeparationRadiusSq = FMath::Square(Params.SeparationRadius);
	const float NeighborRadiusSq = FMath::Square(Params.NeighborRadius);

	for (int32 Index = 0; Index < Num; ++Index)
	{
		FHP_SteeringAgent& Agent = Agents[Index];
		const FVector& P = Agent.Position;

		FVector Separation = FVector::ZeroVector;
		FVector VelocitySum = FVector::ZeroVector;
		FVector PositionSum = FVector::ZeroVector;
		int32 NeighborCount = 0;

		const FIntVector Cell = CellOf(P);
		for (int32 dZ = -1; dZ <= 1; ++dZ)
		for (int32 dY = -1; dY <= 1; ++dY)
		for (int32 dX = -1; dX <= 1; ++dX)
		{
			const TArray<int32>* Bucket = Grid.Find(Cell + FIntVector(dX, dY, dZ));
			if (!Bucket)
			{
				continue;
			}
			for (const int32 Other : *Bucket)
			{
				if (Other == Index)
				{
					continue;
				}
				const FVector Delta = P - Agents[Other].Position;
				const float DistSq = Delta.SizeSquared();
				if (DistSq > NeighborRadiusSq)
				{
					continue;
				}

				++NeighborCount;
				VelocitySum += Agents[Other].Velocity;
				PositionSum += Agents[Other].Position;

				if (DistSq < SeparationRadiusSq && DistSq > 1.f)
				{
					// Poussée qui croît quand on se rapproche : douce au bord du rayon, franche
					// au contact — c'est elle qui étale le troupeau, donc qui fait baisser le coût.
					const float Dist = FMath::Sqrt(DistSq);
					Separation += (Delta / Dist) * (1.f - Dist / Params.SeparationRadius);
				}
			}
		}

		// Chaque règle produit une direction d'amplitude <= 1 ; la somme pondérée est ensuite
		// bornée à 1 avant d'être mise à l'échelle de MaxSpeed. Pas de normalisation de la somme :
		// c'est elle qui permet à l'arrivée (Seek < 1 près du but) de ralentir le troupeau.
		FVector Desired = Separation * Params.SeparationWeight;

		if (NeighborCount > 0)
		{
			const FVector Alignment = (VelocitySum / NeighborCount).GetSafeNormal();
			const FVector Cohesion = ((PositionSum / NeighborCount) - P).GetSafeNormal();
			Desired += Alignment * Params.AlignmentWeight + Cohesion * Params.CohesionWeight;
		}

		const FVector* Target = Agent.bUseSeekTarget ? &Agent.SeekTarget : Destination;
		if (Target)
		{
			const FVector ToDest = *Target - P;
			const float Dist = ToDest.Size();
			if (Dist > 1.f)
			{
				const float Arrive = FMath::Clamp(Dist / FMath::Max(Params.ArriveRadius, 1.f), 0.f, 1.f);
				Desired += (ToDest / Dist) * Arrive * Params.SeekWeight;
			}
		}

		Agent.DesiredVelocity = Desired.GetClampedToMaxSize(1.f) * Params.MaxSpeed;
	}
}
