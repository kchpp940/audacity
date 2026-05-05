/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportSettingsGenerator.h

  Generates export file settings for multi-file export modes:
  - Export by labels
  - Export by tracks

  Does not depend on UI.

**********************************************************************/

#pragma once

#include "ExportCoordinatorTypes.h"
#include <vector>
#include <wx/string.h>

class AudacityProject;
class LabelTrack;
class TrackList;
class WaveTrack;
class Tags;

namespace ExportCoordinator {

class IMPORT_EXPORT_API ExportSettingsGenerator final
{
public:
    static wxString GenerateFileName(
        const wxString& baseName,
        NamingPolicy policy,
        int fileIndex,
        const wxString& prefix = wxEmptyString);

    static void SanitizeFileName(wxString& name);

    static std::vector<ExportFileSettings> GenerateLabelExportSettings(
        AudacityProject& project,
        const LabelTrack& labelTrack,
        const ExportFormatConfig& formatConfig,
        const MultipleFilesExportConfig& multiConfig);

    static std::vector<ExportFileSettings> GenerateTrackExportSettings(
        AudacityProject& project,
        const ExportFormatConfig& formatConfig,
        const MultipleFilesExportConfig& multiConfig);

    static double CalculateLabelEndTime(
        const LabelTrack& labelTrack,
        int labelIndex,
        double projectEndTime);

    static std::vector<WaveTrack*> GetExportWaveTracks(
        const TrackList& tracks,
        bool selectedOnly = false);

    static std::vector<WaveTrack*> GetTracksForSplitByTracksExport(
        const TrackList& tracks);
};

}
