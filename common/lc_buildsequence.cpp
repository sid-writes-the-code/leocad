#include "lc_global.h"
#include "lc_buildsequence.h"
#include "lc_colors.h"
#include "lc_model.h"
#include "lc_piecedata.h"
#include "piece.h"
#include "project.h"

lcBuildSequence::lcBuildSequence(const lcModel& Model)
{
	AddModel(Model, nullptr, lcMatrix44Identity(), gDefaultColor);
}

bool lcBuildSequence::HasEstimatedSteps() const
{
	return std::any_of(mSteps.begin(), mSteps.end(), [](const lcBuildSequenceStep& Step)
	{
		return Step.Estimated;
	});
}

std::vector<std::vector<size_t>> lcBuildSequence::EstimateSteps(const std::vector<lcBoundingBox>& Bounds)
{
	// Half a plate, so small modeling offsets do not split a layer.
	constexpr float LayerTolerance = 4.0f;

	std::vector<size_t> Order(Bounds.size());

	for (size_t Index = 0; Index < Order.size(); Index++)
		Order[Index] = Index;

	std::stable_sort(Order.begin(), Order.end(), [&Bounds](size_t a, size_t b)
	{
		return Bounds[a].Min.z < Bounds[b].Min.z;
	});

	std::vector<std::vector<size_t>> Steps;

	for (size_t LayerStart = 0; LayerStart < Order.size();)
	{
		const float LayerHeight = Bounds[Order[LayerStart]].Min.z;
		size_t LayerEnd = LayerStart + 1;

		while (LayerEnd < Order.size() && Bounds[Order[LayerEnd]].Min.z - LayerHeight <= LayerTolerance)
			LayerEnd++;

		// Sweep across the layer so parts added together are close to each other.
		std::stable_sort(Order.begin() + LayerStart, Order.begin() + LayerEnd, [&Bounds](size_t a, size_t b)
		{
			const lcVector3 CenterA = Bounds[a].Min + Bounds[a].Max;
			const lcVector3 CenterB = Bounds[b].Min + Bounds[b].Max;

			if (CenterA.x != CenterB.x)
				return CenterA.x < CenterB.x;

			return CenterA.y < CenterB.y;
		});

		for (size_t Start = LayerStart; Start < LayerEnd; Start += mMaxEstimatedStepParts)
			Steps.emplace_back(Order.begin() + Start, Order.begin() + std::min(Start + mMaxEstimatedStepParts, LayerEnd));

		LayerStart = LayerEnd;
	}

	return Steps;
}

const lcModel* lcBuildSequence::GetSubModel(const lcPiece& Piece)
{
	const lcPieceData* PieceData = Piece.mPieceData.Get();

	if (!PieceData)
		return nullptr;

	const lcModel* Model = nullptr;

	if (PieceData->IsModel())
		Model = PieceData->GetModel();
	else if (PieceData->IsProject() && PieceData->GetProject())
		Model = PieceData->GetProject()->GetMainModel();

	// Unofficial parts embedded in a file are models with their own geometry, not assemblies.
	if (!Model || Model->HasDirectGeometry())
		return nullptr;

	return Model;
}

int lcBuildSequence::GetPieceColorIndex(const lcPiece& Piece, int DefaultColorIndex)
{
	return Piece.GetColorIndex() == gDefaultColor ? DefaultColorIndex : Piece.GetColorIndex();
}

void lcBuildSequence::AddParts(const lcPiece& Piece, const lcMatrix44& Transform, int DefaultColorIndex, std::vector<lcBuildSequencePart>& Parts)
{
	const lcMatrix44 PieceTransform = lcMul(Piece.GetWorldMatrixAtStep(LC_STEP_MAX), Transform);
	const int ColorIndex = GetPieceColorIndex(Piece, DefaultColorIndex);
	const lcModel* SubModel = GetSubModel(Piece);

	if (!SubModel)
	{
		Parts.push_back({ &Piece, PieceTransform, ColorIndex });
		return;
	}

	for (const std::unique_ptr<lcPiece>& Child : SubModel->GetPieces())
		if (Child->IsVisibleInSubModel())
			AddParts(*Child, PieceTransform, ColorIndex, Parts);
}

void lcBuildSequence::AddModel(const lcModel& Model, const lcModel* SubModel, const lcMatrix44& Transform, int DefaultColorIndex)
{
	// Pieces that are hidden in the finished model, such as temporary supports, are left out.
	std::map<lcStep, std::vector<const lcPiece*>> AuthoredSteps;
	std::vector<const lcPiece*> Pieces;

	for (const std::unique_ptr<lcPiece>& Piece : Model.GetPieces())
	{
		if (!Piece->IsVisibleInSubModel())
			continue;

		AuthoredSteps[Piece->GetStepShow()].push_back(Piece.get());
		Pieces.push_back(Piece.get());
	}

	std::vector<std::vector<const lcPiece*>> Steps;
	const bool Estimated = AuthoredSteps.size() == 1 && Pieces.size() > mMaxUnorderedParts;

	if (Estimated)
	{
		std::vector<lcBoundingBox> Bounds;
		Bounds.reserve(Pieces.size());

		for (const lcPiece* Piece : Pieces)
		{
			lcBoundingBox Box{ lcVector3(FLT_MAX, FLT_MAX, FLT_MAX), lcVector3(-FLT_MAX, -FLT_MAX, -FLT_MAX) };
			Piece->CompareBoundingBox(Piece->GetWorldMatrixAtStep(LC_STEP_MAX), Box.Min, Box.Max);
			Bounds.push_back(Box);
		}

		for (const std::vector<size_t>& Indices : EstimateSteps(Bounds))
		{
			std::vector<const lcPiece*>& Step = Steps.emplace_back();

			for (size_t Index : Indices)
				Step.push_back(Pieces[Index]);
		}
	}
	else
	{
		for (std::pair<const lcStep, std::vector<const lcPiece*>>& Step : AuthoredSteps)
			Steps.push_back(std::move(Step.second));
	}

	for (const std::vector<const lcPiece*>& StepPieces : Steps)
	{
		lcBuildSequenceStep Step;
		Step.SubModel = SubModel;
		Step.Estimated = Estimated;

		for (const lcPiece* Piece : StepPieces)
		{
			const lcModel* Child = GetSubModel(*Piece);
			const int ColorIndex = GetPieceColorIndex(*Piece, DefaultColorIndex);

			// Show how a submodel is assembled once, then add identical copies already assembled.
			if (Child && mBuiltSubModels.emplace(Child, ColorIndex).second)
				AddModel(*Child, Child, lcMul(Piece->GetWorldMatrixAtStep(LC_STEP_MAX), Transform), ColorIndex);
			else
				AddParts(*Piece, Transform, DefaultColorIndex, Step.Parts);
		}

		if (!Step.Parts.empty())
			mSteps.push_back(std::move(Step));
	}
}
