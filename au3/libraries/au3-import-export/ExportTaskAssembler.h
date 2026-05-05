/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportTaskAssembler.h

  Assembles ExportTask from ExportConfig and ExportFileSettings.
  Does not depend on UI.

**********************************************************************/

#pragma once

#include "ExportCoordinatorTypes.h"
#include <vector>
#include <memory>

class AudacityProject;
class ExportTask;
class TrackList;
class WaveTrack;

namespace MixerOptions {
class Downmix;
}

namespace ExportCoordinator {

class IMPORT_EXPORT_API ExportTaskAssembler final
{
public:
    static ExportTask BuildSingleFileTask(
        AudacityProject& project,
        const ExportFormatConfig& formatConfig,
        const ExportTimeRange& timeRange,
        const Tags* tags = nullptr);

    static std::vector<ExportTask> BuildLabelExportTasks(
        AudacityProject& project,
        const ExportFormatConfig& formatConfig,
        const std::vector<ExportFileSettings>& settings);

    static std::vector<ExportTask> BuildTrackExportTasks(
        AudacityProject& project,
        const ExportFormatConfig& formatConfig,
        const std::vector<ExportFileSettings>& settings);

    static std::unique_ptr<MixerOptions::Downmix> CreateFilteredMixerSpec(
        const MixerOptions::Downmix* originalSpec,
        const std::vector<bool>& channelMask);

    class TrackSelectionScope final
    {
    public:
        explicit TrackSelectionScope(TrackList& tracks);
        ~TrackSelectionScope();

        void SelectTrack(WaveTrack* track);
        void Restore();

    private:
        TrackList& mTracks;
        std::vector<WaveTrack*> mOriginallySelected;
    };
};

}
