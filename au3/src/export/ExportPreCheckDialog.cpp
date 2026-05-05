/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportPreCheckDialog.cpp

  Dialog showing audio analysis results before export, with options
  to continue, adjust, or apply suggested gain.

**********************************************************************/

#include "ExportPreCheckDialog.h"

#include <cmath>

#include "au3-project/Project.h"
#include "au3-preferences/Prefs.h"
#include "ShuttleGui.h"
#include "AudacityMessageBox.h"
#include "Internat.h"
#include "Theme.h"

#include <wx/stattext.h>
#include <wx/checkbox.h>
#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/colour.h>

namespace {
constexpr int ID_CONTINUE = wxID_HIGHEST + 1;
constexpr int ID_RETURN = wxID_HIGHEST + 2;
constexpr int ID_APPLY_GAIN = wxID_HIGHEST + 3;
constexpr int ID_SKIP_CHECK = wxID_HIGHEST + 4;
}

BEGIN_EVENT_TABLE(ExportPreCheckDialog, wxDialogWrapper)
EVT_BUTTON(ID_CONTINUE, ExportPreCheckDialog::OnContinue)
EVT_BUTTON(ID_RETURN, ExportPreCheckDialog::OnReturn)
EVT_BUTTON(ID_APPLY_GAIN, ExportPreCheckDialog::OnApplyGain)
EVT_BUTTON(wxID_CANCEL, ExportPreCheckDialog::OnCancel)
EVT_CHECKBOX(ID_SKIP_CHECK, ExportPreCheckDialog::OnSkipCheckChanged)
END_EVENT_TABLE()

ExportPreCheckDialog::ExportPreCheckDialog(
    wxWindow* parent,
    AudacityProject& project,
    const ExportAudioAnalysisResult& analysisResult,
    bool selectedOnly)
    : wxDialogWrapper(
        parent,
        wxID_ANY,
        XO("Export Audio - Pre-Check Analysis"),
        wxDefaultPosition,
        wxDefaultSize,
        wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
    , mProject(project)
    , mAnalysisResult(analysisResult)
    , mSelectedOnly(selectedOnly)
{
    ShuttleGui S(this, eIsCreating);
    PopulateOrExchange(S);

    SetMinSize({ 500, -1 });
    Layout();
    Fit();
    Center();
}

void ExportPreCheckDialog::PopulateOrExchange(ShuttleGui& S)
{
    S.SetBorder(10);
    S.StartVerticalLay();
    {
        S.AddVariableText(
            XO("Audio analysis results before export:"),
            false,
            wxALIGN_LEFT | wxALL);

        S.AddSpace(0, 10);

        S.StartStatic(XO("Analysis Results"));
        {
            S.StartTwoColumn();
            {
                S.AddPrompt(XO("Integrated Loudness:"));
                mLoudnessText = S.AddVariableText(
                    FormatLoudness(mAnalysisResult.integratedLoudnessLUFS),
                    false,
                    wxALIGN_LEFT);

                S.AddPrompt(XO("True Peak:"));
                mPeakText = S.AddVariableText(
                    FormatPeak(mAnalysisResult.truePeakdB),
                    false,
                    wxALIGN_LEFT);

                S.AddPrompt(XO("Silence Ratio:"));
                mSilenceRatioText = S.AddVariableText(
                    FormatSilenceRatio(mAnalysisResult.silenceRatio),
                    false,
                    wxALIGN_LEFT);

                S.AddPrompt(XO("Suggested Gain:"));
                mSuggestedGainText = S.AddVariableText(
                    FormatSuggestedGain(mAnalysisResult.suggestedGaindB),
                    false,
                    wxALIGN_LEFT);
            }
            S.EndTwoColumn();

            if (mAnalysisResult.hasClippingRisk) {
                S.AddSpace(0, 5);
                mClippingWarning = S.AddVariableText(
                    XO("⚠ Warning: Audio may clip during export. Consider reducing gain."),
                    false,
                    wxALIGN_LEFT | wxALL);
                mClippingWarning->SetForegroundColour(*wxRED);
            }
        }
        S.EndStatic();

        S.AddSpace(0, 10);

        S.StartStatic(XO("Target Levels (Reference)"));
        {
            S.StartTwoColumn();
            {
                S.AddPrompt(XO("Target Loudness:"));
                S.AddVariableText(
                    wxString::Format(wxT("%.1f LUFS"), mAnalysisResult.targetLoudnessLUFS),
                    false,
                    wxALIGN_LEFT);

                S.AddPrompt(XO("Max Allowed Peak:"));
                S.AddVariableText(
                    wxString::Format(wxT("%.1f dB"), mAnalysisResult.targetPeakdB),
                    false,
                    wxALIGN_LEFT);
            }
            S.EndTwoColumn();
        }
        S.EndStatic();

        S.AddSpace(0, 10);

        mSkipPreCheckCheckBox = S
            .Id(ID_SKIP_CHECK)
            .TieCheckBox(
                XO("Don't show this check again for this session"),
                false);

        S.AddSpace(0, 15);

        S.StartHorizontalLay(wxEXPAND);
        {
            mReturnButton = S
                .Id(ID_RETURN)
                .AddButton(XO("&Return to Adjust"), wxLEFT | wxBOTTOM);

            S.AddSpace(1, 1, wxEXPAND);

            mApplyGainButton = S
                .Id(ID_APPLY_GAIN)
                .AddButton(XO("&Apply Suggested Gain"), wxBOTTOM);

            S.AddSpace(1, 1, wxEXPAND);

            mContinueButton = S
                .Id(ID_CONTINUE)
                .AddButton(XO("&Continue Export"), wxRIGHT | wxBOTTOM, true);
        }
        S.EndHorizontalLay();
    }
    S.EndVerticalLay();

    UpdateUI();
}

void ExportPreCheckDialog::UpdateUI()
{
    if (mAnalysisResult.isEmpty()) {
        mApplyGainButton->Disable();
    } else {
        mApplyGainButton->Enable(std::abs(mAnalysisResult.suggestedGaindB) > 0.1);
    }
}

wxString ExportPreCheckDialog::FormatLoudness(double loudnessLUFS) const
{
    if (std::isinf(loudnessLUFS) && loudnessLUFS < 0) {
        return wxString::Format(wxT("-∞ LUFS (Silent)"));
    }
    return wxString::Format(wxT("%.1f LUFS"), loudnessLUFS);
}

wxString ExportPreCheckDialog::FormatPeak(double peakdB) const
{
    if (std::isinf(peakdB) && peakdB < 0) {
        return wxString::Format(wxT("-∞ dB"));
    }

    wxString result = wxString::Format(wxT("%.2f dB"), peakdB);

    if (mAnalysisResult.hasClippingRisk) {
        result += wxT(" (High!)");
    }

    return result;
}

wxString ExportPreCheckDialog::FormatSilenceRatio(double ratio) const
{
    return wxString::Format(wxT("%.1f%%"), ratio * 100.0);
}

wxString ExportPreCheckDialog::FormatSuggestedGain(double gaindB) const
{
    if (std::abs(gaindB) < 0.1) {
        return wxT("None needed");
    }

    wxString direction = (gaindB > 0) ? wxT("+") : wxT("");
    return wxString::Format(wxT("%s%.1f dB"), direction, gaindB);
}

void ExportPreCheckDialog::OnContinue(wxCommandEvent& WXUNUSED(event))
{
    mResult = ExportPreCheckResult::ContinueExport;
    mSkipPreCheck = mSkipPreCheckCheckBox->IsChecked();
    EndModal(wxID_OK);
}

void ExportPreCheckDialog::OnReturn(wxCommandEvent& WXUNUSED(event))
{
    mResult = ExportPreCheckResult::ReturnToAdjust;
    mSkipPreCheck = mSkipPreCheckCheckBox->IsChecked();
    EndModal(wxID_CANCEL);
}

void ExportPreCheckDialog::OnApplyGain(wxCommandEvent& WXUNUSED(event))
{
    if (std::abs(mAnalysisResult.suggestedGaindB) < 0.1) {
        AudacityMessageBox(
            XO("No gain adjustment is needed for this audio."),
            XO("Export Pre-Check"),
            wxOK | wxCENTER,
            this);
        return;
    }

    mResult = ExportPreCheckResult::ApplySuggestedGain;
    mSkipPreCheck = mSkipPreCheckCheckBox->IsChecked();
    EndModal(wxID_OK);
}

void ExportPreCheckDialog::OnCancel(wxCommandEvent& WXUNUSED(event))
{
    mResult = ExportPreCheckResult::Cancel;
    mSkipPreCheck = mSkipPreCheckCheckBox->IsChecked();
    EndModal(wxID_CANCEL);
}

void ExportPreCheckDialog::OnSkipCheckChanged(wxCommandEvent& WXUNUSED(event))
{
}
