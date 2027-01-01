#pragma once

#include "lc_buildsequence.h"

namespace Ui
{
	class lcBuildPlayerDialog;
}

class lcBuildPlayerDialog : public QDialog
{
	Q_OBJECT

public:
	lcBuildPlayerDialog(QWidget* Parent, const lcModel& Model);
	~lcBuildPlayerDialog();

	lcStep GetStepCount() const
	{
		return static_cast<lcStep>(mSteps.size());
	}

	const lcModel* GetModel() const;

protected slots:
	void PlayClicked();
	void PreviousClicked();
	void NextClicked();
	void StepChanged(int Step);
	void SpeedChanged(int Index);
	void HighlightToggled(bool Checked);
	void Advance();

protected:
	struct lcStepInfo
	{
		QString Title;
		QStringList Parts;
	};

	void showEvent(QShowEvent* Event) override;
	void hideEvent(QHideEvent* Event) override;

	void CreateSteps(const lcModel& Model);
	void SetPlaying(bool Playing);

	Ui::lcBuildPlayerDialog* ui;
	std::unique_ptr<Project> mProject;
	lcView* mView = nullptr;
	lcViewWidget* mViewWidget = nullptr;
	std::vector<lcStepInfo> mSteps;
	QTimer mTimer;
	bool mZoomPending = true;
};
