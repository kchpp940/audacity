/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportTimeRangeCalculator.cpp

  Calculates export time range (t0, t1) based on export mode and settings.
  Does not depend on UI.

**********************************************************************/

#include "ExportTimeRangeCalculator.h"

#include <algorithm>
#include <limits>

#include "ExportUtils.h"
#include "au3-project/Project.h"
#include "au3-track/Track.h"
#include "au3-wave-track/WaveTrack.h"
#include "au3-time-frequency-selection/ViewInfo.h"
#include "au3-time-frequency-selection/SelectedRegion.h"

namespace ExportCoordinator {

ExportTimeRange ExportTimeRangeCalculator::CalculateFromSelection(
    const SelectedRegion& selectedRegion,
    double projectEndTime)
{
    const double t0 = std::max(0.0, selectedRegion.t0());
    const double t1 = std::min(projectEndTime, selectedRegion.t1());
    return ExportTimeRange(t0, t1, true);
}

ExportTimeRange ExportTimeRangeCalculator::CalculateEntireProjectRange(
    double projectEndTime)
{
    return ExportTimeRange(0.0, projectEndTime, false);
}

double ExportTimeRangeCalculator::GetProjectEndTime(
    const AudacityProject& project)
{
    return TrackList::Get(project).GetEndTime();
}

double ExportTimeRangeCalculator::GetTracksStartTime(
    const TrackIterRange<const WaveTrack>& tracks)
{
    if (tracks.empty())
        return 0.0;
    return tracks.min(&Track::GetStartTime);
}

ExportTimeRange ExportTimeRangeCalculator::AdjustForSkipSilence(
    const ExportTimeRange& range,
    const TrackIterRange<const WaveTrack>& tracks)
{
    if (tracks.empty())
        return range;

    const double tracksStartTime = tracks.min(&Track::GetStartTime);
    return ExportTimeRange(
        std::max(range.t0, tracksStartTime),
        range.t1,
        range.selectedOnly
    );
}

ExportTimeRange ExportTimeRangeCalculator::CalculateSingleFileRange(
    const AudacityProject& project,
    ExportRangeMode rangeMode,
    bool skipSilenceAtBeginning)
{
    const auto& viewInfo = ViewInfo::Get(project);
    const auto& tracks = TrackList::Get(project);
    const double projectEndTime = tracks.GetEndTime();

    ExportTimeRange range;

    if (rangeMode == ExportRangeMode::Selection)
    {
        range = CalculateFromSelection(viewInfo.selectedRegion, projectEndTime);
    }
    else
    {
        range = CalculateEntireProjectRange(projectEndTime);
    }

    auto exportedTracks = ExportUtils::FindExportWaveTracks(tracks, range.selectedOnly);

    if (skipSilenceAtBeginning && !exportedTracks.empty())
    {
        range = AdjustForSkipSilence(range, exportedTracks);
    }

    return range;
}

std::vector<bool> ExportTimeRangeCalculator::CalculateChannelMask(
    const TrackList& tracks,
    bool selectedOnly)
{
    auto waveTracks = tracks.Any<WaveTrack>();
    const size_t totalChannels = waveTracks.sum(
        [](const auto track) { return track->NChannels(); });

    std::vector<bool> channelMask(totalChannels, false);
    unsigned trackIndex = 0;

    bool anySolo = !((tracks.Any<const WaveTrack>() + &WaveTrack::GetSolo).empty());

    for (const auto track : waveTracks)
    {
        if (track->GetSolo())
        {
            channelMask.assign(channelMask.size(), false);
            for (unsigned i = 0; i < track->NChannels(); ++i)
            {
                channelMask[trackIndex++] = true;
            }
            break;
        }

        if (!track->GetMute() && (!selectedOnly || track->GetSelected()))
        {
            for (unsigned i = 0; i < track->NChannels(); ++i)
            {
                channelMask[trackIndex++] = true;
            }
        }
        else
        {
            trackIndex += track->NChannels();
        }
    }

    return channelMask;
}

}
