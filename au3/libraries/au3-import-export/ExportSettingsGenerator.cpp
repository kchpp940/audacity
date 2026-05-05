/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportSettingsGenerator.cpp

  Generates export file settings for multi-file export modes.

**********************************************************************/

#include "ExportSettingsGenerator.h"

#include <algorithm>
#include <wx/filename.h>

#include "ExportUtils.h"
#include "au3-project/Project.h"
#include "au3-track/Track.h"
#include "au3-wave-track/WaveTrack.h"
#include "au3-label-track/LabelTrack.h"
#include "au3-tags/Tags.h"
#include "au3-strings/Internat.h"
#include "au3-files/FileNames.h"

namespace ExportCoordinator {

void ExportSettingsGenerator::SanitizeFileName(wxString& name)
{
    Internat::SanitiseFilename(name, wxT("_"));
}

wxString ExportSettingsGenerator::GenerateFileName(
    const wxString& baseName,
    NamingPolicy policy,
    int fileIndex,
    const wxString& prefix)
{
    wxString name = baseName;

    if (name.empty())
    {
        name = _("untitled");
    }

    switch (policy)
    {
    case NamingPolicy::NumberBeforeName:
        name.Prepend(wxString::Format(wxT("%02d-"), fileIndex + 1));
        break;

    case NamingPolicy::NumberAfterPrefix:
        name.Printf(wxT("%s-%02d"), prefix, fileIndex + 1);
        break;

    case NamingPolicy::UseName:
    default:
        break;
    }

    SanitizeFileName(name);
    return name;
}

double ExportSettingsGenerator::CalculateLabelEndTime(
    const LabelTrack& labelTrack,
    int labelIndex,
    double projectEndTime)
{
    const auto numLabels = labelTrack.GetNumLabels();
    const auto* info = labelTrack.GetLabel(labelIndex);

    if (info && !info->getSelectedRegion().isPoint())
    {
        return info->getT1();
    }

    if (labelIndex < numLabels - 1)
    {
        const LabelStruct* nextLabel = labelTrack.GetLabel(labelIndex + 1);
        if (nextLabel)
        {
            return nextLabel->getT0();
        }
    }

    return projectEndTime;
}

std::vector<WaveTrack*> ExportSettingsGenerator::GetExportWaveTracks(
    const TrackList& tracks,
    bool selectedOnly)
{
    auto range = ExportUtils::FindExportWaveTracks(tracks, selectedOnly);
    std::vector<WaveTrack*> result;
    for (auto* track : range)
    {
        result.push_back(const_cast<WaveTrack*>(track));
    }
    return result;
}

std::vector<WaveTrack*> ExportSettingsGenerator::GetTracksForSplitByTracksExport(
    const TrackList& tracks)
{
    bool anySolo = !((tracks.Any<const WaveTrack>() + &WaveTrack::GetSolo).empty());
    auto waveTracks = tracks.Any<WaveTrack>()
                      - (anySolo ? &WaveTrack::GetNotSolo : &WaveTrack::GetMute);

    std::vector<WaveTrack*> result;
    for (auto* track : waveTracks)
    {
        result.push_back(track);
    }
    return result;
}

std::vector<ExportFileSettings> ExportSettingsGenerator::GenerateLabelExportSettings(
    AudacityProject& project,
    const LabelTrack& labelTrack,
    const ExportFormatConfig& formatConfig,
    const MultipleFilesExportConfig& multiConfig)
{
    std::vector<ExportFileSettings> result;

    const auto& tracks = TrackList::Get(project);
    const double projectEndTime = tracks.GetEndTime();
    const int numLabels = labelTrack.GetNumLabels();

    if (numLabels == 0)
        return result;

    const bool byName = (multiConfig.namingPolicy == NamingPolicy::UseName) ||
                        (multiConfig.namingPolicy == NamingPolicy::NumberBeforeName);

    FilePaths otherNames;
    Tags baseTags = Tags::Get(project);
    baseTags.LoadDefaults();

    int fileIndex = 0;
    int startIndex = 0;

    if (multiConfig.includeAudioBeforeFirstLabel)
    {
        startIndex = -1;
    }

    for (int i = startIndex; i < numLabels; ++i, ++fileIndex)
    {
        ExportFileSettings setting;
        setting.channels = formatConfig.channels;

        setting.filename.SetPath(formatConfig.outputPath);
        setting.filename.SetExt(wxFileName(formatConfig.baseName).GetExt());

        wxString name;
        wxString title;

        if (i < 0)
        {
            name = wxFileName(formatConfig.baseName).GetName();
            setting.timeRange.t0 = 0.0;
        }
        else
        {
            const LabelStruct* label = labelTrack.GetLabel(i);
            if (!label)
                continue;

            name = label->title;
            title = label->title;
            setting.timeRange.t0 = label->getT0();
        }

        if (name.empty())
        {
            name = _("untitled");
            title = name;
        }

        name = GenerateFileName(name, multiConfig.namingPolicy, fileIndex, multiConfig.fileNamePrefix);
        setting.filename.SetName(name);

        if (i < 0)
        {
            const LabelStruct* firstLabel = labelTrack.GetLabel(0);
            if (firstLabel)
            {
                setting.timeRange.t1 = firstLabel->getT0();
            }
            else
            {
                setting.timeRange.t1 = projectEndTime;
            }
        }
        else
        {
            setting.timeRange.t1 = CalculateLabelEndTime(labelTrack, i, projectEndTime);
        }

        FileNames::MakeNameUnique(otherNames, setting.filename);

        if (result.empty())
        {
            setting.tags = baseTags;
        }
        else
        {
            setting.tags = result.back().tags;
        }

        if (setting.tags)
        {
            setting.tags->SetTag(TAG_TITLE, title);
            setting.tags->SetTag(TAG_TRACK, fileIndex + 1);
        }

        setting.timeRange.selectedOnly = false;
        result.push_back(setting);
    }

    return result;
}

std::vector<ExportFileSettings> ExportSettingsGenerator::GenerateTrackExportSettings(
    AudacityProject& project,
    const ExportFormatConfig& formatConfig,
    const MultipleFilesExportConfig& multiConfig)
{
    std::vector<ExportFileSettings> result;

    auto& tracks = TrackList::Get(project);
    auto waveTracks = GetTracksForSplitByTracksExport(tracks);

    if (waveTracks.empty())
        return result;

    FilePaths otherNames;
    Tags baseTags = Tags::Get(project);
    baseTags.LoadDefaults();

    int fileIndex = 0;

    for (auto* track : waveTracks)
    {
        if (!track)
            continue;

        ExportFileSettings setting;
        setting.channels = formatConfig.channels;

        setting.filename.SetPath(formatConfig.outputPath);
        setting.filename.SetExt(wxFileName(formatConfig.baseName).GetExt());

        setting.timeRange.t0 = multiConfig.skipSilenceAtBeginning
            ? track->GetStartTime()
            : 0.0;
        setting.timeRange.t1 = track->GetEndTime();

        wxString name = track->GetName();
        wxString title = name;

        if (name.empty())
        {
            name = _("untitled");
            title = name;
        }

        name = GenerateFileName(name, multiConfig.namingPolicy, fileIndex, multiConfig.fileNamePrefix);
        setting.filename.SetName(name);

        FileNames::MakeNameUnique(otherNames, setting.filename);

        if (result.empty())
        {
            setting.tags = baseTags;
        }
        else
        {
            setting.tags = result.back().tags;
        }

        if (setting.tags)
        {
            setting.tags->SetTag(TAG_TITLE, title);
            setting.tags->SetTag(TAG_TRACK, fileIndex + 1);
        }

        setting.timeRange.selectedOnly = true;
        result.push_back(setting);

        ++fileIndex;
    }

    return result;
}

}
