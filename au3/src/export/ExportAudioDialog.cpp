/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportAudioDialog.cpp

  Dominic Mazzoni

  Vitaly Sverchinsky split from ExportMultiple.cpp and ExportAudioDialog.cpp

**********************************************************************/

#include "ExportAudioDialog.h"

#include <numeric>

#include <wx/frame.h>

#include "Export.h"
#include "ExportUtils.h"
#include "WaveTrack.h"
#include "LabelTrack.h"
#include "Mix.h"
#include "Prefs.h"
#include "ViewInfo.h"
#include "Project.h"

#include "ExportCoordinatorTypes.h"
#include "ExportTimeRangeCalculator.h"
#include "ExportSettingsGenerator.h"
#include "ExportTaskAssembler.h"
#include "ExportFileProcessor.h"

#include <wx/log.h>
#include <wx/checkbox.h>
#include <wx/textctrl.h>
#include <wx/button.h>
#include <wx/radiobut.h>
#include <wx/stattext.h>
#include <wx/event.h>

#include "ShuttleGui.h"
#include "AudacityMessageBox.h"
#include "ProjectWindows.h"
#include "Theme.h"
#include "HelpSystem.h"
#include "TagsEditor.h"
#include "ExportFilePanel.h"
#include "ExportProgressUI.h"
#include "ImportExport.h"
#include "RealtimeEffectList.h"
#include "WindowAccessible.h"

#if wxUSE_ACCESSIBILITY
#include "WindowAccessible.h"
#endif

namespace {
const bool hookRegistered = [] {
    ExportUtils::RegisterExportHook(
        [](AudacityProject& project, const FileExtension& format,
           AudiocomTrace /*ignore*/, bool selectedOnly) {
        ExportAudioDialog dialog { &GetProjectFrame(project), project,
                                   project.GetProjectName(), format,
                                   selectedOnly
                                   ? ExportAudioDialog::ExportMode::SelectedOnly
                                   : ExportAudioDialog::ExportMode::Auto
        };

        dialog.ShowModal();
        return ExportUtils::ExportHookResult::Handled;
    });
    return true;
}();

ChoiceSetting ExportAudioExportRange { L"/ExportAudioDialog/ExportRange",
                                       {
                                           { "project", XO("Entire &Project") },
                                           { "split", XO("M&ultiple Files") },
                                           { "selection", XO("Curren&t Selection") }
                                       },
                                       0, //project
};

ChoiceSetting ExportAudioSplitMode { L"/ExportAudioDialog/SplitMode",
                                     {
                                         { "tracks", XO("Tracks") },
                                         { "labels", XO("Labels") }
                                     },
                                     0
};

ChoiceSetting ExportAudioSplitNamePolicy { L"/ExportAudioDialog/SplitNamePolicy",
                                           {
                                               { "name", XO("Using Label/Track Name") },//->"label_track"
                                               { "num_and_name", XO("Numbering before Label/Track Name") },//->"number_before"
                                               { "num_and_prefix", XO("Numbering after File name prefix") }//->"number_after"
                                           },
                                           0
};

BoolSetting ExportAudioIncludeAudioBeforeFirstLabel { L"/ExportAudioDialog/IncludeAudioBeforeFirstLabel", false };

BoolSetting ExportAudioOverwriteExisting { L"/ExportAudioDialog/OverwriteExisting", false };

BoolSetting ExportAudioSkipSilenceAtBeginning { L"/ExportAudioDialog/SkipSilenceAtBeginning", false };

StringSetting ExportAudioDefaultFormat{ L"/ExportAudioDialog/Format", L"WAV" };

StringSetting ExportAudioDefaultPath{ L"ExportAudioDialog/DefaultPath", L"" };

enum {
    ExportFilePanelID = 10000,//to avoid IDs collision with ExportFilePanel items

    ExportRangeProjectID,
    ExportRangeSelectionID,
    ExportRangeSplitID,

    TrimBlankSpaceBeforeFirstClipID,

    ExportModeTracksID,
    ExportModeLabelsID,

    IncludeAudioBeforeFirstLabelID,

    ExportSplitNamePolicyTrackNameID,
    ExportSplitNamePolicyNumberingBeforeNameID,
    ExportSplitNamePolicyNumberingAfterPrefixID,

    FileNamePrefixID,

    OverwriteExistingFilesID,

    EditMetadataID,
};
}

BEGIN_EVENT_TABLE(ExportAudioDialog, wxDialogWrapper)
EVT_COMMAND(ExportFilePanelID, AUDACITY_EXPORT_FORMAT_CHANGE_EVENT, ExportAudioDialog::OnFormatChange)

EVT_RADIOBUTTON(ExportRangeProjectID, ExportAudioDialog::OnExportRangeChange)
EVT_RADIOBUTTON(ExportRangeSelectionID, ExportAudioDialog::OnExportRangeChange)
EVT_RADIOBUTTON(ExportRangeSplitID, ExportAudioDialog::OnExportRangeChange)

EVT_RADIOBUTTON(ExportModeTracksID, ExportAudioDialog::OnSplitModeChange)
EVT_RADIOBUTTON(ExportModeLabelsID, ExportAudioDialog::OnSplitModeChange)

EVT_RADIOBUTTON(ExportSplitNamePolicyTrackNameID, ExportAudioDialog::OnSplitNamePolicyChange)
EVT_RADIOBUTTON(ExportSplitNamePolicyNumberingBeforeNameID, ExportAudioDialog::OnSplitNamePolicyChange)
EVT_RADIOBUTTON(ExportSplitNamePolicyNumberingAfterPrefixID, ExportAudioDialog::OnSplitNamePolicyChange)

EVT_CHECKBOX(TrimBlankSpaceBeforeFirstClipID, ExportAudioDialog::OnTrimBlankSpaceBeforeFirstClip)
EVT_CHECKBOX(IncludeAudioBeforeFirstLabelID, ExportAudioDialog::OnIncludeAudioBeforeFirstLabelChange)

EVT_TEXT(FileNamePrefixID, ExportAudioDialog::OnFileNamePrefixChange)

EVT_BUTTON(EditMetadataID, ExportAudioDialog::OnEditMetadata)
EVT_BUTTON(wxID_HELP, ExportAudioDialog::OnHelp)

EVT_BUTTON(wxID_OK, ExportAudioDialog::OnExport)
END_EVENT_TABLE()

ExportAudioDialog::ExportAudioDialog(wxWindow* parent,
                                     AudacityProject& project,
                                     const wxString& defaultName,
                                     const wxString& defaultFormat,
                                     ExportMode mode)
    : wxDialogWrapper(parent, wxID_ANY, XO("Export Audio"))
    , mProject(project)
{
    assert(!ExportUtils::FindExportWaveTracks(TrackList::Get(project), false).empty());

    ShuttleGui S(this, eIsCreatingFromPrefs);
    PopulateOrExchange(S);

    SetMinSize({ GetBestSize().GetWidth(), -1 });

    wxFileName filename;
    auto exportPath = ExportAudioDefaultPath.Read();
    if (exportPath.empty()) {
        exportPath = FileNames::FindDefaultPath(FileNames::Operation::Export);
    }
    filename.SetPath(exportPath);

    //extension will be set in `ChangeFormat`
    filename.SetEmptyExt();
    if (defaultName.empty()) {
        //i18n-hint: default exported file name when exporting from unsaved project
        filename.SetName(_("untitled"));
    } else {
        filename.SetName(defaultName);
    }

    auto sampleRate = ImportExport::Get(project).GetPreferredExportRate();
    if (sampleRate == ImportExport::InvalidRate) {
        auto& tracks = TrackList::Get(project);
        for (const auto track : tracks.Any<WaveTrack>()) {
            sampleRate = std::max(sampleRate, track->GetRate());
        }
    }

    wxString format = defaultFormat;
    if (format.empty()) {
        ExportAudioDefaultFormat.Read(&format);
    }

    mExportOptionsPanel->Init(filename, sampleRate, format);

    auto& tracks = TrackList::Get(mProject);
    const auto labelTracks = tracks.Any<LabelTrack>();
    const auto hasLabels = !labelTracks.empty()
                           && (*labelTracks.begin())->GetNumLabels() > 0;
    const auto hasMultipleWaveTracks = tracks.Any<WaveTrack>().size() > 1;
    const auto hasSelectedAudio = ExportUtils::HasSelectedAudio(mProject);

    mRangeSelection->Enable(hasSelectedAudio);
    mRangeSplit->Enable(hasLabels || hasMultipleWaveTracks);

    mSplitByLabels->Enable(hasLabels);
    mSplitByTracks->Enable(hasMultipleWaveTracks);

    if (mRangeSelection->IsEnabled() && mode == ExportMode::SelectedOnly) {
        mRangeSelection->SetValue(true);
    } else {
        if (!mRangeSelection->IsEnabled() && ExportAudioExportRange.Read() == "selection") {
            mRangeProject->SetValue(true);
        }

        if (!mRangeSplit->IsEnabled() && ExportAudioExportRange.Read() == "split") {
            mRangeProject->SetValue(true);
        }

        if (!hasLabels && hasMultipleWaveTracks) {
            mSplitByTracks->SetValue(true);
        }
        if (!hasMultipleWaveTracks && hasLabels) {
            mSplitByLabels->SetValue(true);
        }
    }

    if (mRangeSelection->IsEnabled() && !hasLabels && !hasMultipleWaveTracks) {
        mRangeSelection->MoveAfterInTabOrder(mRangeProject);
    }

    if (ExportAudioExportRange.Read() != "split" || (!hasLabels && !hasMultipleWaveTracks)) {
        mSplitsPanel->Hide();
    }

    mExportOptionsPanel->SetCustomMappingEnabled(
        !mRangeSplit->GetValue()
        &&//Custom channel export isn't available when master channel has effects assigned
        RealtimeEffectList::Get(project).GetStatesCount() == 0
        );

    mIncludeAudioBeforeFirstLabel->Enable(mSplitByLabels->GetValue());

    if (ExportAudioSplitNamePolicy.Read() != "num_and_prefix") {
        mSplitFileNamePrefix->Disable();
    }

    Layout();
    Fit();
    Center();
}

ExportAudioDialog::~ExportAudioDialog() = default;

// Fix for issue #4960, which only affects Windows
bool ExportAudioDialog::Show(bool show)
{
    bool ret = wxDialogWrapper::Show(show);

#if defined(__WXMSW__)
    if (show) {
        mExportOptionsPanel->SetInitialFocus();
    }
#endif

    return ret;
}

void ExportAudioDialog::PopulateOrExchange(ShuttleGui& S)
{
    S.SetBorder(5);
    S.StartVerticalLay();
    {
        if (S.GetMode() == eIsCreating) {
            mExportOptionsPanel = safenew ExportFilePanel(mProject, false, this, ExportFilePanelID);
            S.Id(ExportFilePanelID).AddWindow(mExportOptionsPanel, wxEXPAND);
        }

        S.StartPanel();
        {
            S.SetBorder(5);
            S.StartTwoColumn();
            {
                S.StartHorizontalLay(wxSHRINK | wxALIGN_TOP);
                {
                    if (auto prompt = S.AddPrompt(XO("Export Range:"))) {
                        prompt->SetMinSize({ 145, -1 });
                    }
                }
                S.EndHorizontalLay();

                S.StartVerticalLay();
                {
                    S.StartRadioButtonGroup(ExportAudioExportRange);
                    {
                        mRangeProject = S.Id(ExportRangeProjectID)
                                        .Name(XO("Export entire project"))
                                        .TieRadioButton();
                        mRangeSplit = S.Id(ExportRangeSplitID)
                                      .Name(XO("Export multiple files"))
                                      .TieRadioButton();
                        mRangeSelection = S.Id(ExportRangeSelectionID)
                                          .Name(XO("Export current selection"))
                                          .TieRadioButton();
#if wxUSE_ACCESSIBILITY
                        safenew WindowAccessible(mRangeProject);
                        safenew WindowAccessible(mRangeSelection);
                        safenew WindowAccessible(mRangeSplit);
#endif
                    }
                    S.EndRadioButtonGroup();
                }
                S.EndVerticalLay();
            }
            S.EndTwoColumn();

            S.AddSpace(10);

            S.StartTwoColumn();
            {
                S.AddSpace(155, 1);
                mSkipSilenceAtBeginning = S
                                          .Id(TrimBlankSpaceBeforeFirstClipID)
                                          .TieCheckBox(XO("Trim blank space before first clip"), ExportAudioSkipSilenceAtBeginning);
            }
            S.EndTwoColumn();
        }
        S.EndPanel();

        S.SetBorder(5);
        mSplitsPanel = S.StartPanel();
        {
            S.StartMultiColumn(2);
            {
                S.StartStatic(XO("Split files based on:"));
                {
                    S.StartVerticalLay();
                    {
                        S.StartRadioButtonGroup(ExportAudioSplitMode);
                        {
                            mSplitByTracks = S.Id(ExportModeTracksID).TieRadioButton();
                            mSplitByLabels = S.Id(ExportModeLabelsID).TieRadioButton();
                        }
                        S.EndRadioButtonGroup();

                        S.StartHorizontalLay(wxALIGN_TOP);
                        {
                            S.AddSpace(10, 1);
                            mIncludeAudioBeforeFirstLabel = S
                                                            .Id(IncludeAudioBeforeFirstLabelID)
                                                            .TieCheckBox(XO(
                                                                             "Include audio before first label"),
                                                                         ExportAudioIncludeAudioBeforeFirstLabel);
                        }
                        S.EndHorizontalLay();
                    }
                    S.EndVerticalLay();
                }
                S.EndStatic();

                S.StartStatic(XO("Name files:"));
                {
                    S.StartVerticalLay();
                    {
                        S.StartRadioButtonGroup(ExportAudioSplitNamePolicy);
                        {
                            mSplitUseName = S.Id(ExportSplitNamePolicyTrackNameID).TieRadioButton();
                            mSplitUseNumAndName = S.Id(ExportSplitNamePolicyNumberingBeforeNameID).TieRadioButton();
                            mSplitUseNumAndPrefix = S.Id(ExportSplitNamePolicyNumberingAfterPrefixID).TieRadioButton();
                        }
                        S.EndRadioButtonGroup();
                        S.StartHorizontalLay(wxALIGN_TOP);
                        {
                            S.AddSpace(10, 1);
                            mSplitFileNamePrefix = S
                                                   .Id(FileNamePrefixID)
                                                   .AddTextBox(XO("File name prefix:"), {}, 0);
                        }
                        S.EndHorizontalLay();
                    }
                    S.EndVerticalLay();
                }
                S.EndStatic();
            }
            S.EndMultiColumn();

            mOverwriteExisting = S
                                 .Id(OverwriteExistingFilesID)
                                 .TieCheckBox(XO("Overwrite existing files"), ExportAudioOverwriteExisting);
        }
        S.EndPanel();

        S.AddSpace(1, 10);

        S.SetBorder(5);

        S.SetBorder(5);
        S.StartHorizontalLay(wxEXPAND);
        {
            mEditMetadata = S.Id(EditMetadataID).AddButton(XO("Edit &Metadata..."), wxLEFT | wxBOTTOM);
            S.AddSpace(1, 1, wxEXPAND);
            S.Id(wxID_CANCEL).AddButton(XO("&Cancel"), wxBOTTOM);
            S.Id(wxID_OK).AddButton(XO("&Export"), wxRIGHT | wxBOTTOM, true);
        }
        S.EndHorizontalLay();
    }
    S.EndVerticalLay();
}

void ExportAudioDialog::OnExportRangeChange(wxCommandEvent& event)
{
    const auto enableSplits = event.GetId() == ExportRangeSplitID;
    mExportOptionsPanel->SetCustomMappingEnabled(!enableSplits);
    if (mSplitsPanel->IsShown() != enableSplits) {
        mExportSettingsDirty = true;
        mSplitsPanel->Show(enableSplits);

        Layout();
        Fit();
    }
}

void ExportAudioDialog::OnSplitModeChange(wxCommandEvent& event)
{
    mIncludeAudioBeforeFirstLabel->Enable(event.GetId() == ExportModeLabelsID);
    mExportSettingsDirty = true;
}

void ExportAudioDialog::OnSplitNamePolicyChange(wxCommandEvent& event)
{
    mSplitFileNamePrefix->Enable(event.GetId() == ExportSplitNamePolicyNumberingAfterPrefixID);
    mExportSettingsDirty = true;
}

void ExportAudioDialog::OnTrimBlankSpaceBeforeFirstClip(wxCommandEvent&)
{
    mExportSettingsDirty = true;
}

void ExportAudioDialog::OnIncludeAudioBeforeFirstLabelChange(wxCommandEvent& event)
{
    mExportSettingsDirty = true;
}

void ExportAudioDialog::OnFileNamePrefixChange(wxCommandEvent&)
{
    mExportSettingsDirty = true;
}

void ExportAudioDialog::OnEditMetadata(wxCommandEvent& event)
{
    using namespace ExportCoordinator;

    if (mRangeSplit->GetValue()) {
        UpdateExportSettings();

        std::vector<Tags*> tags;
        std::vector<wxString> names;
        tags.reserve(mExportSettings.size());
        names.reserve(mExportSettings.size());
        for (auto& spec : mExportSettings) {
            if (spec.tags) {
                tags.push_back(&*spec.tags);
            }
            names.push_back(spec.filename.GetFullName());
        }
        TagsEditorDialog dialog(this, XO("Edit Metadata Tags"), tags, names, true, true);
        dialog.ShowModal();
    } else {
        TagsEditorDialog::EditProjectMetadata(mProject,
                                              XO("Edit Metadata Tags"), XO("Exported Tags"));
    }
}

void ExportAudioDialog::OnHelp(wxCommandEvent& event)
{
    HelpSystem::ShowHelp(wxGetTopLevelParent(this), L"File_Export_Dialog", true);
}

void ExportAudioDialog::OnExport(wxCommandEvent& event)
{
    auto selectedPlugin = mExportOptionsPanel->GetPlugin();
    if (selectedPlugin == nullptr) {
        return;
    }
    auto selectedFormat = mExportOptionsPanel->GetFormat();
    auto parameters = mExportOptionsPanel->GetParameters();
    if (!parameters.has_value()) {
        return;
    }

    const auto path = mExportOptionsPanel->GetPath();

    if (!wxDirExists(path)) {
        wxFileName::Mkdir(path, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
    }

    if (!wxDirExists(path)) {
        AudacityMessageBox(XO("Unable to create destination folder"),
                           XO("Export Audio"),
                           wxOK | wxCENTER,
                           this);
        return;
    }

    auto result = ExportResult::Error;

    if (mRangeSplit->GetValue()) {
        FilePaths exportedFiles;

        UpdateExportSettings();

        if (mSplitByLabels->GetValue()) {
            result = DoExportSplitByLabels(*selectedPlugin, selectedFormat, *parameters, exportedFiles);
        } else if (mSplitByTracks->GetValue()) {
            result = DoExportSplitByTracks(*selectedPlugin, selectedFormat, *parameters, exportedFiles);
        }

        auto msg = (result == ExportResult::Success
                    ? XO("Successfully exported the following %lld file(s).")
                    : result == ExportResult::Error
                    ? XO("Something went wrong after exporting the following %lld file(s).")
                    : result == ExportResult::Cancelled
                    ? XO("Export canceled after exporting the following %lld file(s).")
                    : result == ExportResult::Stopped
                    ? XO("Export stopped after exporting the following %lld file(s).")
                    : XO("Something went really wrong after exporting the following %lld file(s).")
                    ).Format((long long)exportedFiles.size());

        wxString fileList;
        for (auto& path : exportedFiles) {
            fileList += path + '\n';
        }

        // TODO: give some warning dialog first, when only some files exported
        // successfully.

        HelpSystem::ShowInfoDialog(this,
                                   XO("Export Audio"),
                                   msg,
                                   fileList,
                                   450, 400);
    } else {
        wxFileName filename(path, mExportOptionsPanel->GetFullName());

        if (filename.FileExists()) {
            auto result = AudacityMessageBox(
                XO("A file named \"%s\" already exists. Replace?")
                .Format(filename.GetFullPath()),
                XO("Export Audio"),
                wxYES_NO | wxICON_EXCLAMATION);
            if (result != wxYES) {
                return;
            }
        }

        using namespace ExportCoordinator;

        const auto rangeMode = mRangeSelection->GetValue()
            ? ExportRangeMode::Selection
            : ExportRangeMode::EntireProject;

        const auto timeRange = ExportTimeRangeCalculator::CalculateSingleFileRange(
            mProject, rangeMode, mSkipSilenceAtBeginning->GetValue());

        auto exportedTracks = ExportUtils::FindExportWaveTracks(
            TrackList::Get(mProject), timeRange.selectedOnly);
        if (exportedTracks.empty()) {
            ShowExportErrorDialog(
                timeRange.selectedOnly ? XO("All selected audio is muted.") : XO("All audio is muted."),
                XO("Warning"),
                false);
            return;
        }

        ExportFormatConfig formatConfig;
        formatConfig.plugin = selectedPlugin;
        formatConfig.formatIndex = selectedFormat;
        formatConfig.parameters = *parameters;
        formatConfig.sampleRate = mExportOptionsPanel->GetSampleRate();
        formatConfig.channels = mExportOptionsPanel->GetChannels();
        formatConfig.mixerSpec = mExportOptionsPanel->GetMixerSpec();
        formatConfig.outputPath = path;
        formatConfig.baseName = mExportOptionsPanel->GetFullName();

        auto task = ExportTaskAssembler::BuildSingleFileTask(
            mProject, formatConfig, timeRange);

        ExportProgressUI::ExceptionWrappedCall([&]
        {
            result = ExportProgressUI::Show(std::move(task));
        });
    }

    if (result == ExportResult::Success || result == ExportResult::Stopped) {
        ImportExport::Get(mProject).SetPreferredExportRate(mExportOptionsPanel->GetSampleRate());

        ExportAudioDefaultFormat.Write(selectedPlugin->GetFormatInfo(selectedFormat).format);
        ExportAudioDefaultPath.Write(mExportOptionsPanel->GetPath());

        ShuttleGui S(this, eIsSavingToPrefs);
        PopulateOrExchange(S);
        event.Skip();
    }
}

void ExportAudioDialog::OnFormatChange(wxCommandEvent& event)
{
    Layout();
    Fit();

    auto enableMeta = false;
    if (auto plugin = mExportOptionsPanel->GetPlugin()) {
        enableMeta = plugin->GetFormatInfo(mExportOptionsPanel->GetFormat()).canMetaData;
    }
    mEditMetadata->Enable(enableMeta);
    mExportSettingsDirty = true;
}

void ExportAudioDialog::UpdateExportSettings()
{
    using namespace ExportCoordinator;

    if (!mExportSettingsDirty) {
        return;
    }

    const auto selectedPlugin = mExportOptionsPanel->GetPlugin();
    if (selectedPlugin == nullptr) {
        return;
    }

    const auto selectedFormat = mExportOptionsPanel->GetFormat();

    if (mRangeSplit->GetValue()) {
        ExportFormatConfig formatConfig;
        formatConfig.plugin = selectedPlugin;
        formatConfig.formatIndex = selectedFormat;
        formatConfig.sampleRate = mExportOptionsPanel->GetSampleRate();
        formatConfig.channels = mExportOptionsPanel->GetChannels();
        formatConfig.outputPath = mExportOptionsPanel->GetPath();
        formatConfig.baseName = mExportOptionsPanel->GetFullName();

        MultipleFilesExportConfig multiConfig;

        if (mSplitByLabels->GetValue()) {
            multiConfig.splitMode = SplitMode::ByLabels;
            multiConfig.includeAudioBeforeFirstLabel = mIncludeAudioBeforeFirstLabel->GetValue();
        } else if (mSplitByTracks->GetValue()) {
            multiConfig.splitMode = SplitMode::ByTracks;
            multiConfig.skipSilenceAtBeginning = mSkipSilenceAtBeginning->GetValue();
        }

        if (mSplitUseNumAndPrefix->GetValue()) {
            multiConfig.namingPolicy = NamingPolicy::NumberAfterPrefix;
            multiConfig.fileNamePrefix = mSplitFileNamePrefix->GetValue();
        } else if (mSplitUseNumAndName->GetValue()) {
            multiConfig.namingPolicy = NamingPolicy::NumberBeforeName;
        } else {
            multiConfig.namingPolicy = NamingPolicy::UseName;
        }

        multiConfig.overwriteExisting = mOverwriteExisting->GetValue();

        std::vector<ExportFileSettings> newSettings;

        if (mSplitByLabels->GetValue()) {
            auto& tracks = TrackList::Get(mProject);
            auto labelTracks = tracks.Any<const LabelTrack>();
            if (!labelTracks.empty()) {
                const LabelTrack* labelTrack = *labelTracks.begin();
                newSettings = ExportSettingsGenerator::GenerateLabelExportSettings(
                    mProject, *labelTrack, formatConfig, multiConfig);
            }
        } else if (mSplitByTracks->GetValue()) {
            newSettings = ExportSettingsGenerator::GenerateTrackExportSettings(
                mProject, formatConfig, multiConfig);
        }

        mExportSettings = std::move(newSettings);
        mExportSettingsDirty = false;
    }
}

ExportResult ExportAudioDialog::DoExportSplitByLabels(const ExportPlugin& plugin,
                                                      int formatIndex,
                                                      const ExportProcessor::Parameters& parameters,
                                                      FilePaths& exporterFiles)
{
    using namespace ExportCoordinator;

    auto ok = ExportResult::Success;
    for (auto& activeSetting : mExportSettings) {
        if (activeSetting.filename.GetName().empty()) {
            continue;
        }

        const Tags* tagsPtr = activeSetting.tags ? &*activeSetting.tags : nullptr;
        if (tagsPtr == nullptr) {
            continue;
        }

        ok = DoExport(plugin, formatIndex, parameters, activeSetting.filename, activeSetting.channels,
                      activeSetting.timeRange.t0, activeSetting.timeRange.t1,
                      activeSetting.timeRange.selectedOnly, *tagsPtr, exporterFiles);

        if (ok == ExportResult::Stopped) {
            AudacityMessageDialog dlgMessage(
                nullptr,
                XO("Continue to export remaining files?"),
                XO("Export"),
                wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
            if (dlgMessage.ShowModal() != wxID_YES) {
                break;
            }
        } else if (ok != ExportResult::Success) {
            break;
        }
    }

    return ok;
}

ExportResult ExportAudioDialog::DoExportSplitByTracks(const ExportPlugin& plugin,
                                                      int formatIndex,
                                                      const ExportProcessor::Parameters& parameters,
                                                      FilePaths& exporterFiles)
{
    using namespace ExportCoordinator;

    auto& tracks = TrackList::Get(mProject);
    auto waveTracks = ExportSettingsGenerator::GetTracksForSplitByTracksExport(tracks);

    ExportTaskAssembler::TrackSelectionScope scope(tracks);

    auto ok = ExportResult::Success;

    int count = 0;
    for (auto tr : waveTracks) {
        wxLogDebug("Get setting %i", count);
        if (count >= static_cast<int>(mExportSettings.size())) {
            break;
        }

        auto& activeSetting = mExportSettings[count];
        if (activeSetting.filename.GetName().empty()) {
            count++;
            continue;
        }

        const Tags* tagsPtr = activeSetting.tags ? &*activeSetting.tags : nullptr;
        if (tagsPtr == nullptr) {
            count++;
            continue;
        }

        scope.Restore();
        scope.SelectTrack(tr);

        ok = DoExport(plugin, formatIndex, parameters, activeSetting.filename, activeSetting.channels,
                      activeSetting.timeRange.t0, activeSetting.timeRange.t1,
                      activeSetting.timeRange.selectedOnly, *tagsPtr, exporterFiles);

        if (ok == ExportResult::Stopped) {
            AudacityMessageDialog dlgMessage(
                nullptr,
                XO("Continue to export remaining files?"),
                XO("Export"),
                wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
            if (dlgMessage.ShowModal() != wxID_YES) {
                break;
            }
        } else if (ok != ExportResult::Success) {
            break;
        }
        count++;
    }

    return ok;
}

ExportResult ExportAudioDialog::DoExport(const ExportPlugin& plugin,
                                         int formatIndex,
                                         const ExportProcessor::Parameters& parameters,
                                         const wxFileName& filename,
                                         int channels,
                                         double t0, double t1, bool selectedOnly,
                                         const Tags& tags,
                                         FilePaths& exportedFiles)
{
    using namespace ExportCoordinator;

    wxLogDebug(wxT("Doing multiple Export: File name \"%s\""), (filename.GetFullPath()));
    wxLogDebug(wxT("Channels: %i, Start: %lf, End: %lf "), channels, t0, t1);
    if (selectedOnly) {
        wxLogDebug(wxT("Selected Region Only"));
    } else {
        wxLogDebug(wxT("Whole Project"));
    }

    auto prepResult = ExportFileProcessor::PrepareFileForExport(
        filename, mOverwriteExisting->GetValue());

    if (!prepResult.prepared) {
        return ExportResult::Error;
    }

    ExportFormatConfig formatConfig;
    formatConfig.plugin = &plugin;
    formatConfig.formatIndex = formatIndex;
    formatConfig.parameters = parameters;
    formatConfig.sampleRate = mExportOptionsPanel->GetSampleRate();
    formatConfig.channels = channels;
    formatConfig.mixerSpec = nullptr;
    formatConfig.outputPath = prepResult.targetFile.GetPath();
    formatConfig.baseName = prepResult.targetFile.GetFullName();

    ExportTimeRange timeRange;
    timeRange.t0 = t0;
    timeRange.t1 = t1;
    timeRange.selectedOnly = selectedOnly;

    auto exportTask = [&]() -> ExportResult {
        auto result = ExportResult::Error;
        ExportProgressUI::ExceptionWrappedCall([&]
        {
            auto task = ExportTaskAssembler::BuildSingleFileTask(
                mProject, formatConfig, timeRange, &tags);
            result = ExportProgressUI::Show(std::move(task));
        });
        return result;
    };

    return ExportFileProcessor::ExecuteExportWithFileGuard(
        prepResult, exportTask, exportedFiles);
}
