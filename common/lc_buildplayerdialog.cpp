#include "lc_global.h"
#include "lc_buildplayerdialog.h"
#include "ui_lc_buildplayerdialog.h"
#include "lc_colors.h"
#include "lc_model.h"
#include "lc_piecedata.h"
#include "lc_qutils.h"
#include "lc_view.h"
#include "lc_viewwidget.h"
#include "piece.h"
#include "project.h"

lcBuildPlayerDialog::lcBuildPlayerDialog(QWidget* Parent, const lcModel& Model)
	: QDialog(Parent), ui(new Ui::lcBuildPlayerDialog), mProject(new Project(true))
{
	ui->setupUi(this);
	lcSetupDialogHelp(this, ui->buttonBox);
	setWindowFlag(Qt::WindowMaximizeButtonHint);

	mProject->SetActiveModel(0, false);
	CreateSteps(Model);

	mView = new lcView(lcViewType::Preview, mProject->GetActiveModel());
	mView->SetHighlightNewParts(true);
	mViewWidget = new lcViewWidget(this, mView);
	mViewWidget->setAccessibleName(tr("Build view"));
	mViewWidget->setToolTip(tr("Drag to look around the model while it is being built."));
	mViewWidget->setMinimumSize(320, 240);
	ui->ViewLayout->addWidget(mViewWidget);

	ui->PreviousButton->setIcon(QIcon(":/resources/time_previous.png"));
	ui->NextButton->setIcon(QIcon(":/resources/time_next.png"));

	ui->SpeedCombo->addItem(tr("Slow"), 2500);
	ui->SpeedCombo->addItem(tr("Normal"), 1200);
	ui->SpeedCombo->addItem(tr("Fast"), 500);
	ui->SpeedCombo->addItem(tr("Very fast"), 150);
	ui->SpeedCombo->setCurrentIndex(1);
	SpeedChanged(1);

	ui->StepSlider->setRange(1, std::max(1, static_cast<int>(mSteps.size())));

	connect(ui->PlayButton, &QPushButton::clicked, this, &lcBuildPlayerDialog::PlayClicked);
	connect(ui->PreviousButton, &QToolButton::clicked, this, &lcBuildPlayerDialog::PreviousClicked);
	connect(ui->NextButton, &QToolButton::clicked, this, &lcBuildPlayerDialog::NextClicked);
	connect(ui->StepSlider, &QSlider::valueChanged, this, &lcBuildPlayerDialog::StepChanged);
	connect(ui->SpeedCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &lcBuildPlayerDialog::SpeedChanged);
	connect(ui->HighlightCheck, &QCheckBox::toggled, this, &lcBuildPlayerDialog::HighlightToggled);
	connect(&mTimer, &QTimer::timeout, this, &lcBuildPlayerDialog::Advance);

	SetPlaying(false);
	StepChanged(1);
}

lcBuildPlayerDialog::~lcBuildPlayerDialog()
{
	// The view uses the model owned by mProject.
	delete mViewWidget;
	delete ui;
}

const lcModel* lcBuildPlayerDialog::GetModel() const
{
	return mProject->GetActiveModel();
}

void lcBuildPlayerDialog::CreateSteps(const lcModel& Model)
{
	// Part sizes are needed to work out the order of models without steps.
	Model.WaitForAssets();

	const lcBuildSequence Sequence(Model);
	lcModel* BuildModel = mProject->GetActiveModel();
	lcStep StepNumber = 0;

	for (const lcBuildSequenceStep& Step : Sequence.GetSteps())
	{
		StepNumber++;

		std::map<QString, int> PartCounts;

		for (const lcBuildSequencePart& Part : Step.Parts)
		{
			std::unique_ptr<lcPiece> Piece = std::make_unique<lcPiece>(*Part.Piece);

			Piece->SetSelected(false);
			Piece->SetGroup(nullptr);
			Piece->RemoveKeyFrames();
			Piece->Initialize(Part.Transform, StepNumber);
			Piece->SetColorIndex(Part.ColorIndex);

			if (Piece->mPieceData)
				PartCounts[tr("%1, %2").arg(QString::fromLatin1(Piece->mPieceData->m_strDescription).simplified(), QString::fromLatin1(gColorList[Part.ColorIndex].Name))]++;

			BuildModel->AddPiece(std::move(Piece));
		}

		lcStepInfo& Info = mSteps.emplace_back();

		if (Step.SubModel)
			Info.Title = tr("Building %1").arg(QFileInfo(Step.SubModel->GetProperties().mModelName).completeBaseName());

		for (const std::pair<const QString, int>& PartCount : PartCounts)
			Info.Parts.append(tr("%1 x %2").arg(QString::number(PartCount.second), PartCount.first));
	}

	BuildModel->WaitForAssets();
	BuildModel->SetCurrentStep(std::max<lcStep>(StepNumber, 1), false);

	ui->EstimatedLabel->setVisible(Sequence.HasEstimatedSteps());
}

void lcBuildPlayerDialog::showEvent(QShowEvent* Event)
{
	QDialog::showEvent(Event);

	if (!mZoomPending)
		return;

	mZoomPending = false;

	// Frame the finished model once the view has its final size, so the camera does not move between steps.
	QTimer::singleShot(0, this, [this]()
	{
		lcModel* BuildModel = mProject->GetActiveModel();
		const lcStep Step = BuildModel->GetCurrentStep();

		BuildModel->SetCurrentStep(std::max<lcStep>(GetStepCount(), 1), false);
		mView->ZoomExtents(lcGeometryBoundsMode::IncludeFallback, true);
		BuildModel->SetCurrentStep(Step, false);
		mView->Redraw();

		if (GetStepCount() > 1)
			SetPlaying(true);
	});
}

void lcBuildPlayerDialog::hideEvent(QHideEvent* Event)
{
	SetPlaying(false);

	QDialog::hideEvent(Event);
}

void lcBuildPlayerDialog::SetPlaying(bool Playing)
{
	if (Playing)
		mTimer.start();
	else
		mTimer.stop();

	ui->PlayButton->setText(Playing ? tr("Pause") : tr("Play"));
	ui->PlayButton->setIcon(QIcon(Playing ? ":/resources/time_pause.png" : ":/resources/time_play.png"));
}

void lcBuildPlayerDialog::PlayClicked()
{
	if (mTimer.isActive())
	{
		SetPlaying(false);
		return;
	}

	if (ui->StepSlider->value() == ui->StepSlider->maximum())
		ui->StepSlider->setValue(1);

	SetPlaying(true);
}

void lcBuildPlayerDialog::PreviousClicked()
{
	SetPlaying(false);
	ui->StepSlider->setValue(ui->StepSlider->value() - 1);
}

void lcBuildPlayerDialog::NextClicked()
{
	SetPlaying(false);
	ui->StepSlider->setValue(ui->StepSlider->value() + 1);
}

void lcBuildPlayerDialog::Advance()
{
	ui->StepSlider->setValue(ui->StepSlider->value() + 1);

	if (ui->StepSlider->value() == ui->StepSlider->maximum())
		SetPlaying(false);
}

void lcBuildPlayerDialog::SpeedChanged(int Index)
{
	mTimer.setInterval(ui->SpeedCombo->itemData(Index).toInt());
}

void lcBuildPlayerDialog::HighlightToggled(bool Checked)
{
	mView->SetHighlightNewParts(Checked);
	mView->Redraw();
}

void lcBuildPlayerDialog::StepChanged(int Step)
{
	const int StepCount = static_cast<int>(mSteps.size());

	ui->PreviousButton->setEnabled(Step > 1);
	ui->NextButton->setEnabled(Step < StepCount);
	ui->PartsList->clear();

	if (Step > StepCount)
	{
		ui->PlayButton->setEnabled(false);
		ui->StepLabel->setText(tr("This model has no parts to build."));
		return;
	}

	const lcStepInfo& Info = mSteps[Step - 1];

	ui->StepLabel->setText(tr("Step %1 of %2").arg(QString::number(Step), QString::number(StepCount)));
	ui->SubModelLabel->setText(Info.Title);
	ui->PartsList->addItems(Info.Parts);

	mProject->GetActiveModel()->SetCurrentStep(static_cast<lcStep>(Step), false);
	mView->Redraw();
}
