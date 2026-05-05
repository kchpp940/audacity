/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportPreCheckDialog.h

  Dialog showing audio analysis results before export, with options
  to continue, adjust, or apply suggested gain.

**********************************************************************/

#ifndef __AUDACITY_EXPORT_PRE_CHECK_DIALOG__
#define __AUDACITY_EXPORT_PRE_CHECK_DIALOG__

#include "wxPanelWrapper.h"
#include "ExportAudioAnalyzer.h"

class AudacityProject;
class ShuttleGui;

class wxStaticText;
class wxCheckBox;
class wxButton;

enum class ExportPreCheckResult
{
    ContinueExport,
    ReturnToAdjust,
    ApplySuggestedGain,
    Cancel
};

class ExportPreCheckDialog final : public wxDialogWrapper
{
public:
    ExportPreCheckDialog(
        wxWindow* parent,
        AudacityProject& project,
        const ExportAudioAnalysisResult& analysisResult,
        bool selectedOnly);

    ~ExportPreCheckDialog() override = default;

    ExportPreCheckResult GetResult() const { return mResult; }
    bool ShouldSkipPreCheck() const { return mSkipPreCheck; }
    double GetSuggestedGain() const { return mAnalysisResult.suggestedGaindB; }

private:
    void PopulateOrExchange(ShuttleGui& S);

    void OnContinue(wxCommandEvent& event);
    void OnReturn(wxCommandEvent& event);
    void OnApplyGain(wxCommandEvent& event);
    void OnCancel(wxCommandEvent& event);
    void OnSkipCheckChanged(wxCommandEvent& event);

    void UpdateUI();

    wxString FormatLoudness(double loudnessLUFS) const;
    wxString FormatPeak(double peakdB) const;
    wxString FormatSilenceRatio(double ratio) const;
    wxString FormatSuggestedGain(double gaindB) const;

    AudacityProject& mProject;
    ExportAudioAnalysisResult mAnalysisResult;
    bool mSelectedOnly;

    ExportPreCheckResult mResult{ ExportPreCheckResult::Cancel };
    bool mSkipPreCheck{ false };

    wxStaticText* mLoudnessText{};
    wxStaticText* mPeakText{};
    wxStaticText* mClippingWarning{};
    wxStaticText* mSilenceRatioText{};
    wxStaticText* mSuggestedGainText{};

    wxCheckBox* mSkipPreCheckCheckBox{};

    wxButton* mContinueButton{};
    wxButton* mReturnButton{};
    wxButton* mApplyGainButton{};

    DECLARE_EVENT_TABLE()
};

#endif
