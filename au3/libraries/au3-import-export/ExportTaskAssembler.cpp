/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportTaskAssembler.cpp

  Assembles ExportTask from ExportConfig and ExportFileSettings.

**********************************************************************/

#include "ExportTaskAssembler.h"

#include <memory>
#include <wx/filename.h>

#include "Export.h"
#include "ExportUtils.h"
#include "ExportSettingsGenerator.h"
#include "ExportTimeRangeCalculator.h"
#include "au3-project/Project.h"
#include "au3-track/Track.h"
#include "au3-wave-track/WaveTrack.h"
#include "au3-mixer/MixerOptions.h"

namespace ExportCoordinator {

std::unique_ptr<MixerOptions::Downmix> ExportTaskAssembler::CreateFilteredMixerSpec(
    const MixerOptions::Downmix* originalSpec,
    const std::vector<bool>& channelMask)
{
    if (!originalSpec)
        return nullptr;

    return std::make_unique<MixerOptions::Downmix>(*originalSpec, channelMask);
}

ExportTaskAssembler::TrackSelectionScope::TrackSelectionScope(
    TrackList& tracks)
    : mTracks(tracks)
{
    for (auto* track : mTracks.Selected<WaveTrack>())
    {
        mOriginallySelected.push_back(track);
        track->SetSelected(false);
    }
}

ExportTaskAssembler::TrackSelectionScope::~TrackSelectionScope()
{
    Restore();
}

void ExportTaskAssembler::TrackSelectionScope::SelectTrack(WaveTrack* track)
{
    if (track)
    {
        track->SetSelected(true);
    }
}

void ExportTaskAssembler::TrackSelectionScope::Restore()
{
    for (auto* track : mTracks.Selected<WaveTrack>())
    {
        track->SetSelected(false);
    }

    for (auto* track : mOriginallySelected)
    {
        if (track)
        {
            track->SetSelected(true);
        }
    }
}

ExportTask ExportTaskAssembler::BuildSingleFileTask(
    AudacityProject& project,
    const ExportFormatConfig& formatConfig,
    const ExportTimeRange& timeRange,
    const Tags* tags)
{
    ExportTaskBuilder builder;

    wxFileName filename(formatConfig.outputPath, formatConfig.baseName);

    builder.SetFileName(filename)
        .SetPlugin(formatConfig.plugin, formatConfig.formatIndex)
        .SetParameters(formatConfig.parameters)
        .SetSampleRate(formatConfig.sampleRate)
        .SetRange(timeRange.t0, timeRange.t1, timeRange.selectedOnly);

    if (tags != nullptr)
    {
        builder.SetTags(tags);
    }

    const auto& tracks = TrackList::Get(project);
    auto exportedTracks = ExportUtils::FindExportWaveTracks(tracks, timeRange.selectedOnly);

    if (exportedTracks.empty())
    {
        return ExportTask([](ExportProcessorDelegate&) { return ExportResult::Cancelled; });
    }

    std::unique_ptr<MixerOptions::Downmix> tempMixerSpec;

    if (formatConfig.channels == 0 && formatConfig.mixerSpec)
    {
        auto channelMask = ExportTimeRangeCalculator::CalculateChannelMask(
            tracks, timeRange.selectedOnly);

        tempMixerSpec = CreateFilteredMixerSpec(formatConfig.mixerSpec, channelMask);
        builder.SetMixerSpec(tempMixerSpec.get());
    }
    else
    {
        builder.SetNumChannels(formatConfig.channels);
    }

    return builder.Build(project);
}

std::vector<ExportTask> ExportTaskAssembler::BuildLabelExportTasks(
    AudacityProject& project,
    const ExportFormatConfig& formatConfig,
    const std::vector<ExportFileSettings>& settings)
{
    std::vector<ExportTask> tasks;

    for (const auto& setting : settings)
    {
        if (setting.filename.GetName().empty())
        {
            continue;
        }

        ExportTaskBuilder builder;

        builder.SetPlugin(formatConfig.plugin, formatConfig.formatIndex)
            .SetParameters(formatConfig.parameters)
            .SetRange(setting.timeRange.t0, setting.timeRange.t1, setting.timeRange.selectedOnly)
            .SetNumChannels(setting.channels)
            .SetFileName(setting.filename)
            .SetSampleRate(formatConfig.sampleRate);

        if (setting.tags)
        {
            builder.SetTags(&*setting.tags);
        }

        tasks.push_back(builder.Build(project));
    }

    return tasks;
}

std::vector<ExportTask> ExportTaskAssembler::BuildTrackExportTasks(
    AudacityProject& project,
    const ExportFormatConfig& formatConfig,
    const std::vector<ExportFileSettings>& settings)
{
    std::vector<ExportTask> tasks;

    auto& tracks = TrackList::Get(project);
    auto tracksToExport = ExportSettingsGenerator::GetTracksForSplitByTracksExport(tracks);

    TrackSelectionScope scope(tracks);

    int count = 0;
    for (auto* track : tracksToExport)
    {
        if (count >= static_cast<int>(settings.size()))
            break;

        const auto& setting = settings[count];

        if (setting.filename.GetName().empty())
        {
            ++count;
            continue;
        }

        scope.Restore();
        scope.SelectTrack(track);

        ExportTaskBuilder builder;

        builder.SetPlugin(formatConfig.plugin, formatConfig.formatIndex)
            .SetParameters(formatConfig.parameters)
            .SetRange(setting.timeRange.t0, setting.timeRange.t1, setting.timeRange.selectedOnly)
            .SetNumChannels(setting.channels)
            .SetFileName(setting.filename)
            .SetSampleRate(formatConfig.sampleRate);

        if (setting.tags)
        {
            builder.SetTags(&*setting.tags);
        }

        tasks.push_back(builder.Build(project));

        ++count;
    }

    return tasks;
}

}
