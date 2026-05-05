/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportTimeRangeCalculator.h

  Calculates export time range (t0, t1) based on export mode and settings.
  Does not depend on UI.

**********************************************************************/

#pragma once

#include "ExportCoordinatorTypes.h"

class AudacityProject;
class TrackList;
class SelectedRegion;
template<typename TrackType> struct TrackIterRange;

namespace ExportCoordinator {

class IMPORT_EXPORT_API ExportTimeRangeCalculator final
{
public:
    static ExportTimeRange CalculateSingleFileRange(
        const AudacityProject& project,
        ExportRangeMode rangeMode,
        bool skipSilenceAtBeginning);

    static ExportTimeRange CalculateFromSelection(
        const SelectedRegion& selectedRegion,
        double projectEndTime);

    static ExportTimeRange CalculateEntireProjectRange(
        double projectEndTime);

    static double GetTracksStartTime(
        const TrackIterRange<const class WaveTrack>& tracks);

    static double GetProjectEndTime(
        const AudacityProject& project);

    static ExportTimeRange AdjustForSkipSilence(
        const ExportTimeRange& range,
        const TrackIterRange<const class WaveTrack>& tracks);

    static std::vector<bool> CalculateChannelMask(
        const TrackList& tracks,
        bool selectedOnly);
};

}
