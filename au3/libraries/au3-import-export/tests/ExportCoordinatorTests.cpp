/*  SPDX-License-Identifier: GPL-2.0-or-later */
/*!********************************************************************

  Audacity: A Digital Audio Editor

  ExportCoordinatorTests.cpp

  Unit tests for the export coordinator layer.

**********************************************************************/
#include "ExportCoordinatorTypes.h"
#include "ExportTimeRangeCalculator.h"
#include "ExportSettingsGenerator.h"
#include "ExportTaskAssembler.h"
#include "ExportFileProcessor.h"

#include <catch2/catch.hpp>
#include <wx/filename.h>
#include <wx/filefn.h>
#include <fstream>

namespace ExportCoordinator {

TEST_CASE("ExportCoordinatorTypes - Enums")
{
    SECTION("ExportRangeMode values")
    {
        REQUIRE(static_cast<int>(ExportRangeMode::EntireProject) == 0);
        REQUIRE(static_cast<int>(ExportRangeMode::Selection) == 1);
        REQUIRE(static_cast<int>(ExportRangeMode::MultipleFiles) == 2);
    }

    SECTION("SplitMode values")
    {
        REQUIRE(static_cast<int>(SplitMode::ByLabels) == 0);
        REQUIRE(static_cast<int>(SplitMode::ByTracks) == 1);
    }

    SECTION("NamingPolicy values")
    {
        REQUIRE(static_cast<int>(NamingPolicy::UseName) == 0);
        REQUIRE(static_cast<int>(NamingPolicy::NumberBeforeName) == 1);
        REQUIRE(static_cast<int>(NamingPolicy::NumberAfterPrefix) == 2);
    }
}

TEST_CASE("ExportCoordinatorTypes - Data Structures")
{
    SECTION("ExportTimeRange default constructor")
    {
        ExportTimeRange range;
        REQUIRE(range.t0 == 0.0);
        REQUIRE(range.t1 == 0.0);
        REQUIRE(range.selectedOnly == false);
    }

    SECTION("ExportTimeRange parameterized constructor")
    {
        ExportTimeRange range(1.5, 3.5, true);
        REQUIRE(range.t0 == 1.5);
        REQUIRE(range.t1 == 3.5);
        REQUIRE(range.selectedOnly == true);
    }

    SECTION("ExportTimeRange equality")
    {
        ExportTimeRange range1(0.0, 10.0, false);
        ExportTimeRange range2(0.0, 10.0, false);
        ExportTimeRange range3(0.0, 10.0, true);

        REQUIRE(range1.t0 == range2.t0);
        REQUIRE(range1.t1 == range2.t1);
        REQUIRE(range1.selectedOnly == range2.selectedOnly);
        REQUIRE(range1.selectedOnly != range3.selectedOnly);
    }

    SECTION("ExportFileSettings default constructor")
    {
        ExportFileSettings settings;
        REQUIRE(settings.channels == 1);
        REQUIRE(settings.timeRange.t0 == 0.0);
        REQUIRE(settings.timeRange.t1 == 0.0);
        REQUIRE(settings.timeRange.selectedOnly == false);
        REQUIRE(!settings.tags.has_value());
    }

    SECTION("ExportFileSettings parameterized")
    {
        wxFileName filename("/test/path", "audio.wav");
        ExportTimeRange timeRange(1.0, 5.0, true);

        ExportFileSettings settings(filename, timeRange, 2);

        REQUIRE(settings.filename.GetFullPath() == filename.GetFullPath());
        REQUIRE(settings.channels == 2);
        REQUIRE(settings.timeRange.t0 == 1.0);
        REQUIRE(settings.timeRange.t1 == 5.0);
        REQUIRE(settings.timeRange.selectedOnly == true);
    }

    SECTION("ExportFormatConfig default constructor")
    {
        ExportFormatConfig config;
        REQUIRE(config.plugin == nullptr);
        REQUIRE(config.formatIndex == 0);
        REQUIRE(config.sampleRate == 44100.0);
        REQUIRE(config.channels == 1);
        REQUIRE(config.mixerSpec == nullptr);
        REQUIRE(config.outputPath.empty());
        REQUIRE(config.baseName.empty());
    }

    SECTION("SingleFileExportConfig default constructor")
    {
        SingleFileExportConfig config;
        REQUIRE(config.rangeMode == ExportRangeMode::EntireProject);
        REQUIRE(config.skipSilenceAtBeginning == false);
    }

    SECTION("SingleFileExportConfig with selection mode")
    {
        SingleFileExportConfig config;
        config.rangeMode = ExportRangeMode::Selection;
        config.skipSilenceAtBeginning = true;

        REQUIRE(config.rangeMode == ExportRangeMode::Selection);
        REQUIRE(config.skipSilenceAtBeginning == true);
    }

    SECTION("MultipleFilesExportConfig default constructor")
    {
        MultipleFilesExportConfig config;
        REQUIRE(config.splitMode == SplitMode::ByTracks);
        REQUIRE(config.namingPolicy == NamingPolicy::UseName);
        REQUIRE(config.fileNamePrefix.empty());
        REQUIRE(config.includeAudioBeforeFirstLabel == false);
        REQUIRE(config.skipSilenceAtBeginning == false);
        REQUIRE(config.overwriteExisting == false);
    }

    SECTION("MultipleFilesExportConfig with label mode")
    {
        MultipleFilesExportConfig config;
        config.splitMode = SplitMode::ByLabels;
        config.namingPolicy = NamingPolicy::NumberBeforeName;
        config.fileNamePrefix = "track";
        config.includeAudioBeforeFirstLabel = true;
        config.skipSilenceAtBeginning = true;
        config.overwriteExisting = true;

        REQUIRE(config.splitMode == SplitMode::ByLabels);
        REQUIRE(config.namingPolicy == NamingPolicy::NumberBeforeName);
        REQUIRE(config.fileNamePrefix == "track");
        REQUIRE(config.includeAudioBeforeFirstLabel == true);
        REQUIRE(config.skipSilenceAtBeginning == true);
        REQUIRE(config.overwriteExisting == true);
    }

    SECTION("ExportConfig default constructor")
    {
        ExportConfig config;
        REQUIRE(config.IsSingleFile() == true);
        REQUIRE(config.IsMultipleFiles() == false);
    }

    SECTION("ExportConfig with multiple files mode")
    {
        ExportConfig config;
        config.mode = MultipleFilesExportConfig{};
        REQUIRE(config.IsSingleFile() == false);
        REQUIRE(config.IsMultipleFiles() == true);
    }

    SECTION("ExportConfig mode switching")
    {
        ExportConfig config;

        config.mode = SingleFileExportConfig{};
        REQUIRE(config.IsSingleFile() == true);

        config.mode = MultipleFilesExportConfig{};
        REQUIRE(config.IsMultipleFiles() == true);
    }
}

TEST_CASE("ExportSettingsGenerator - File Naming Policy")
{
    SECTION("GenerateFileName with UseName policy")
    {
        wxString name = ExportSettingsGenerator::GenerateFileName(
            "MyTrack", NamingPolicy::UseName, 0);

        REQUIRE(name == "MyTrack");
    }

    SECTION("GenerateFileName with NumberBeforeName policy")
    {
        wxString name1 = ExportSettingsGenerator::GenerateFileName(
            "Track", NamingPolicy::NumberBeforeName, 0);
        wxString name2 = ExportSettingsGenerator::GenerateFileName(
            "Track", NamingPolicy::NumberBeforeName, 1);
        wxString name10 = ExportSettingsGenerator::GenerateFileName(
            "Track", NamingPolicy::NumberBeforeName, 9);

        REQUIRE(name1 == "01-Track");
        REQUIRE(name2 == "02-Track");
        REQUIRE(name10 == "10-Track");
    }

    SECTION("GenerateFileName with NumberAfterPrefix policy")
    {
        wxString name1 = ExportSettingsGenerator::GenerateFileName(
            "ignored", NamingPolicy::NumberAfterPrefix, 0, "Audio");
        wxString name2 = ExportSettingsGenerator::GenerateFileName(
            "ignored", NamingPolicy::NumberAfterPrefix, 1, "Audio");

        REQUIRE(name1 == "Audio-01");
        REQUIRE(name2 == "Audio-02");
    }

    SECTION("GenerateFileName with empty name")
    {
        wxString name = ExportSettingsGenerator::GenerateFileName(
            "", NamingPolicy::UseName, 0);

        REQUIRE(!name.empty());
        REQUIRE(name == _("untitled"));
    }

    SECTION("GenerateFileName sanitizes special characters")
    {
        wxString name = ExportSettingsGenerator::GenerateFileName(
            "Track/Name\\With:Special?Chars*", NamingPolicy::UseName, 0);

        REQUIRE(name.Find('/') == wxNOT_FOUND);
        REQUIRE(name.Find('\\') == wxNOT_FOUND);
        REQUIRE(name.Find(':') == wxNOT_FOUND);
        REQUIRE(name.Find('?') == wxNOT_FOUND);
        REQUIRE(name.Find('*') == wxNOT_FOUND);
    }

    SECTION("SanitizeFileName basic")
    {
        wxString name = "Test/File:Name";
        ExportSettingsGenerator::SanitizeFileName(name);

        REQUIRE(name != "Test/File:Name");
        REQUIRE(name.Find('/') == wxNOT_FOUND);
        REQUIRE(name.Find(':') == wxNOT_FOUND);
    }

    SECTION("GenerateFileName index boundaries")
    {
        wxString name0 = ExportSettingsGenerator::GenerateFileName(
            "Track", NamingPolicy::NumberBeforeName, 0);
        wxString name99 = ExportSettingsGenerator::GenerateFileName(
            "Track", NamingPolicy::NumberBeforeName, 99);

        REQUIRE(name0 == "01-Track");
        REQUIRE(name99 == "100-Track");
    }

    SECTION("GenerateFileName with empty prefix")
    {
        wxString name = ExportSettingsGenerator::GenerateFileName(
            "ignored", NamingPolicy::NumberAfterPrefix, 0, "");

        REQUIRE(!name.empty());
        REQUIRE(name == _("untitled"));
    }
}

TEST_CASE("ExportSettingsGenerator - Naming Policy Combinations")
{
    SECTION("NumberBeforeName with multiple tracks")
    {
        std::vector<wxString> expected = { "01-Vocals", "02-Guitar", "03-Bass" };
        std::vector<wxString> trackNames = { "Vocals", "Guitar", "Bass" };

        for (size_t i = 0; i < trackNames.size(); i++) {
            wxString name = ExportSettingsGenerator::GenerateFileName(
                trackNames[i], NamingPolicy::NumberBeforeName, static_cast<int>(i));
            REQUIRE(name == expected[i]);
        }
    }

    SECTION("NumberAfterPrefix with custom prefix")
    {
        std::vector<wxString> expected = { "Song-01", "Song-02", "Song-03" };

        for (size_t i = 0; i < expected.size(); i++) {
            wxString name = ExportSettingsGenerator::GenerateFileName(
                "ignored", NamingPolicy::NumberAfterPrefix, static_cast<int>(i), "Song");
            REQUIRE(name == expected[i]);
        }
    }

    SECTION("UseName preserves original names")
    {
        std::vector<wxString> trackNames = { "My Vocal Track", "Drums", "Piano" };

        for (const auto& trackName : trackNames) {
            wxString name = ExportSettingsGenerator::GenerateFileName(
                trackName, NamingPolicy::UseName, 0);
            REQUIRE(name == trackName);
        }
    }
}

TEST_CASE("ExportFileProcessor - File Preparation")
{
    SECTION("FilePreparationResult default constructor")
    {
        FilePreparationResult result;
        REQUIRE(result.prepared == false);
        REQUIRE(result.errorMessage.empty());
    }

    SECTION("ExportFileGuard basic lifecycle")
    {
        wxFileName target("/tmp/test", "export.wav");
        wxFileName backup("/tmp/test", "export.wav0");

        {
            ExportFileProcessor::ExportFileGuard guard(target, backup);
            REQUIRE(guard.GetTargetFile().GetFullPath() == target.GetFullPath());
            REQUIRE(guard.GetBackupFile().GetFullPath() == backup.GetFullPath());
        }
    }

    SECTION("ExportFileGuard mark success and failure")
    {
        wxFileName target("/tmp/test", "export.wav");
        wxFileName backup;

        {
            ExportFileProcessor::ExportFileGuard guard(target, backup);
            guard.MarkSuccess();
        }

        {
            ExportFileProcessor::ExportFileGuard guard(target, backup);
            guard.MarkFailure();
        }
    }
}

TEST_CASE("ExportTimeRangeCalculator - Static Methods")
{
    SECTION("CalculateChannelMask signature exists")
    {
        using CalculateChannelMaskFunc = std::vector<bool>(*)(
            const TrackList&, bool);

        CalculateChannelMaskFunc func = &ExportTimeRangeCalculator::CalculateChannelMask;
        REQUIRE(func != nullptr);
    }

    SECTION("CalculateSingleFileRange signature exists")
    {
        using CalculateSingleFileRangeFunc = ExportTimeRange(*)(
            const AudacityProject&, ExportRangeMode, bool);

        CalculateSingleFileRangeFunc func = &ExportTimeRangeCalculator::CalculateSingleFileRange;
        REQUIRE(func != nullptr);
    }
}

TEST_CASE("ExportTaskAssembler - Static Methods")
{
    SECTION("BuildSingleFileTask signature exists")
    {
        using BuildSingleFileTaskFunc = ExportTask(*)(
            AudacityProject&, const ExportFormatConfig&,
            const ExportTimeRange&, const Tags*);

        BuildSingleFileTaskFunc func = &ExportTaskAssembler::BuildSingleFileTask;
        REQUIRE(func != nullptr);
    }

    SECTION("BuildLabelExportTasks signature exists")
    {
        using BuildLabelExportTasksFunc = std::vector<ExportTask>(*)(
            AudacityProject&, const ExportFormatConfig&,
            const std::vector<ExportFileSettings>&);

        BuildLabelExportTasksFunc func = &ExportTaskAssembler::BuildLabelExportTasks;
        REQUIRE(func != nullptr);
    }

    SECTION("BuildTrackExportTasks signature exists")
    {
        using BuildTrackExportTasksFunc = std::vector<ExportTask>(*)(
            AudacityProject&, const ExportFormatConfig&,
            const std::vector<ExportFileSettings>&);

        BuildTrackExportTasksFunc func = &ExportTaskAssembler::BuildTrackExportTasks;
        REQUIRE(func != nullptr);
    }

    SECTION("CreateFilteredMixerSpec signature exists")
    {
        using CreateFilteredMixerSpecFunc = std::unique_ptr<MixerOptions::Downmix>(*)(
            const MixerOptions::Downmix*, const std::vector<bool>&);

        CreateFilteredMixerSpecFunc func = &ExportTaskAssembler::CreateFilteredMixerSpec;
        REQUIRE(func != nullptr);
    }
}

TEST_CASE("ExportSettingsGenerator - Static Methods")
{
    SECTION("GenerateLabelExportSettings signature exists")
    {
        using GenerateLabelExportSettingsFunc = std::vector<ExportFileSettings>(*)(
            AudacityProject&, const LabelTrack&,
            const ExportFormatConfig&, const MultipleFilesExportConfig&);

        GenerateLabelExportSettingsFunc func = &ExportSettingsGenerator::GenerateLabelExportSettings;
        REQUIRE(func != nullptr);
    }

    SECTION("GenerateTrackExportSettings signature exists")
    {
        using GenerateTrackExportSettingsFunc = std::vector<ExportFileSettings>(*)(
            AudacityProject&, const ExportFormatConfig&,
            const MultipleFilesExportConfig&);

        GenerateTrackExportSettingsFunc func = &ExportSettingsGenerator::GenerateTrackExportSettings;
        REQUIRE(func != nullptr);
    }

    SECTION("GetExportWaveTracks signature exists")
    {
        using GetExportWaveTracksFunc = std::vector<WaveTrack*>(*)(
            const TrackList&, bool);

        GetExportWaveTracksFunc func = &ExportSettingsGenerator::GetExportWaveTracks;
        REQUIRE(func != nullptr);
    }

    SECTION("GetTracksForSplitByTracksExport signature exists")
    {
        using GetTracksForSplitByTracksExportFunc = std::vector<WaveTrack*>(*)(
            const TrackList&);

        GetTracksForSplitByTracksExportFunc func = &ExportSettingsGenerator::GetTracksForSplitByTracksExport;
        REQUIRE(func != nullptr);
    }

    SECTION("CalculateLabelEndTime signature exists")
    {
        using CalculateLabelEndTimeFunc = double(*)(
            const LabelTrack&, int, double);

        CalculateLabelEndTimeFunc func = &ExportSettingsGenerator::CalculateLabelEndTime;
        REQUIRE(func != nullptr);
    }
}

TEST_CASE("ExportResultInfo")
{
    SECTION("Default constructor")
    {
        ExportResultInfo info;
        REQUIRE(info.result == ExportResult::Error);
        REQUIRE(info.exportedFiles.empty());
    }

    SECTION("Parameterized values")
    {
        ExportResultInfo info;
        info.result = ExportResult::Success;
        info.exportedFiles = { "/path/to/file1.wav", "/path/to/file2.wav" };

        REQUIRE(info.result == ExportResult::Success);
        REQUIRE(info.exportedFiles.size() == 2);
        REQUIRE(info.exportedFiles[0] == "/path/to/file1.wav");
        REQUIRE(info.exportedFiles[1] == "/path/to/file2.wav");
    }
}

TEST_CASE("ExportCoordinator - Integration Interfaces")
{
    SECTION("All coordinator classes are defined")
    {
        REQUIRE(std::is_class_v<ExportTimeRangeCalculator>);
        REQUIRE(std::is_class_v<ExportSettingsGenerator>);
        REQUIRE(std::is_class_v<ExportTaskAssembler>);
        REQUIRE(std::is_class_v<ExportFileProcessor>);
    }

    SECTION("All data structures are defined")
    {
        REQUIRE(std::is_class_v<ExportTimeRange>);
        REQUIRE(std::is_class_v<ExportFileSettings>);
        REQUIRE(std::is_class_v<ExportFormatConfig>);
        REQUIRE(std::is_class_v<SingleFileExportConfig>);
        REQUIRE(std::is_class_v<MultipleFilesExportConfig>);
        REQUIRE(std::is_class_v<ExportConfig>);
        REQUIRE(std::is_class_v<ExportResultInfo>);
        REQUIRE(std::is_class_v<FilePreparationResult>);
    }

    SECTION("ExportTaskAssembler::TrackSelectionScope is defined")
    {
        REQUIRE(std::is_class_v<ExportTaskAssembler::TrackSelectionScope>);
    }

    SECTION("ExportFileProcessor::ExportFileGuard is defined")
    {
        REQUIRE(std::is_class_v<ExportFileProcessor::ExportFileGuard>);
    }
}

} // namespace ExportCoordinator
