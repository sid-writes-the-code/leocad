#pragma once

#include "lc_math.h"

class lcPiece;

// One part of a flattened build, placed in the coordinates of the model being built.
struct lcBuildSequencePart
{
	const lcPiece* Piece;
	lcMatrix44 Transform;
	int ColorIndex;
};

struct lcBuildSequenceStep
{
	// Submodel being assembled, or null while adding parts to the main model.
	const lcModel* SubModel = nullptr;
	// The model has no step information, so its order was worked out from part positions.
	bool Estimated = false;
	std::vector<lcBuildSequencePart> Parts;
};

// Flattens a model and its submodels into the order a person would build them, without changing the model.
// Borrows pieces from the source model, which must not change while the sequence is in use.
class lcBuildSequence
{
public:
	explicit lcBuildSequence(const lcModel& Model);

	const std::vector<lcBuildSequenceStep>& GetSteps() const
	{
		return mSteps;
	}

	bool HasEstimatedSteps() const;

	// Groups part indices into steps from the bottom up. Parts in a step start at a similar height.
	static std::vector<std::vector<size_t>> EstimateSteps(const std::vector<lcBoundingBox>& Bounds);

	static constexpr size_t mMaxUnorderedParts = 10;
	static constexpr size_t mMaxEstimatedStepParts = 6;

protected:
	void AddModel(const lcModel& Model, const lcModel* SubModel, const lcMatrix44& Transform, int DefaultColorIndex);
	static void AddParts(const lcPiece& Piece, const lcMatrix44& Transform, int DefaultColorIndex, std::vector<lcBuildSequencePart>& Parts);
	static const lcModel* GetSubModel(const lcPiece& Piece);
	static int GetPieceColorIndex(const lcPiece& Piece, int DefaultColorIndex);

	std::vector<lcBuildSequenceStep> mSteps;
	std::set<std::pair<const lcModel*, int>> mBuiltSubModels;
};
