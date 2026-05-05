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
#include "ExportUtils.h"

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

TEST_CASE("ExportFileProcessor - Real File Operations")
{
    SECTION("PrepareFileForExport: non-overwrite mode with existing file")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_export_%d"), time(nullptr));
        
        wxFileName originalFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        {
            wxFile f(originalFile.GetFullPath(), wxFile::write);
            f.Write("original content");
        }
        
        REQUIRE(originalFile.FileExists() == true);
        
        FilePreparationResult result = ExportFileProcessor::PrepareFileForExport(
            originalFile,
            false
        );
        
        REQUIRE(result.prepared == true);
        REQUIRE(result.targetFile.GetFullPath() != originalFile.GetFullPath());
        REQUIRE(result.backupFile.GetFullPath().empty() == true);
        
        REQUIRE(originalFile.FileExists() == true);
        
        if (result.targetFile.FileExists()) {
            wxRemoveFile(result.targetFile.GetFullPath());
        }
        wxRemoveFile(originalFile.GetFullPath());
    }

    SECTION("PrepareFileForExport: overwrite mode with existing file")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_export_overwrite_%d"), time(nullptr));
        
        wxFileName originalFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        {
            wxFile f(originalFile.GetFullPath(), wxFile::write);
            f.Write("original content");
        }
        
        REQUIRE(originalFile.FileExists() == true);
        
        FilePreparationResult result = ExportFileProcessor::PrepareFileForExport(
            originalFile,
            true
        );
        
        REQUIRE(result.prepared == true);
        REQUIRE(result.targetFile.GetFullPath() == originalFile.GetFullPath());
        REQUIRE(result.backupFile.GetFullPath().empty() == false);
        
        REQUIRE(originalFile.FileExists() == false);
        REQUIRE(result.backupFile.FileExists() == true);
        
        if (result.backupFile.FileExists()) {
            wxRemoveFile(result.backupFile.GetFullPath());
        }
    }

    SECTION("PrepareFileForExport: non-overwrite mode with no existing file")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_export_nonexist_%d"), time(nullptr));
        
        wxFileName originalFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        REQUIRE(originalFile.FileExists() == false);
        
        FilePreparationResult result = ExportFileProcessor::PrepareFileForExport(
            originalFile,
            false
        );
        
        REQUIRE(result.prepared == true);
        REQUIRE(result.targetFile.GetFullPath() == originalFile.GetFullPath());
        REQUIRE(result.backupFile.GetFullPath().empty() == true);
    }

    SECTION("PrepareFileForExport: overwrite mode with no existing file")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_overwrite_nonexist_%d"), time(nullptr));
        
        wxFileName originalFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        REQUIRE(originalFile.FileExists() == false);
        
        FilePreparationResult result = ExportFileProcessor::PrepareFileForExport(
            originalFile,
            true
        );
        
        REQUIRE(result.prepared == true);
        REQUIRE(result.targetFile.GetFullPath() == originalFile.GetFullPath());
        REQUIRE(result.backupFile.GetFullPath().empty() == true);
    }

    SECTION("CleanupAfterExport: success with backup")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_cleanup_success_%d"), time(nullptr));
        
        wxFileName targetFile(tempDir.GetPath(), baseName, wxT("wav"));
        wxFileName backupFile(tempDir.GetPath(), baseName + wxT("0"), wxT("wav"));
        
        {
            wxFile f(targetFile.GetFullPath(), wxFile::write);
            f.Write("new content");
        }
        {
            wxFile f(backupFile.GetFullPath(), wxFile::write);
            f.Write("backup content");
        }
        
        REQUIRE(targetFile.FileExists() == true);
        REQUIRE(backupFile.FileExists() == true);
        
        ExportFileProcessor::CleanupAfterExport(
            targetFile,
            backupFile,
            true
        );
        
        REQUIRE(targetFile.FileExists() == true);
        REQUIRE(backupFile.FileExists() == false);
        
        if (targetFile.FileExists()) {
            wxRemoveFile(targetFile.GetFullPath());
        }
    }

    SECTION("CleanupAfterExport: failure with backup (restore)")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_cleanup_fail_%d"), time(nullptr));
        
        wxFileName targetFile(tempDir.GetPath(), baseName, wxT("wav"));
        wxFileName backupFile(tempDir.GetPath(), baseName + wxT("0"), wxT("wav"));
        
        {
            wxFile f(targetFile.GetFullPath(), wxFile::write);
            f.Write("new partial content");
        }
        {
            wxFile f(backupFile.GetFullPath(), wxFile::write);
            f.Write("original backup content");
        }
        
        REQUIRE(targetFile.FileExists() == true);
        REQUIRE(backupFile.FileExists() == true);
        
        ExportFileProcessor::CleanupAfterExport(
            targetFile,
            backupFile,
            false
        );
        
        REQUIRE(targetFile.FileExists() == true);
        REQUIRE(backupFile.FileExists() == false);
        
        {
            wxFile f(targetFile.GetFullPath(), wxFile::read);
            wxString content;
            f.ReadAll(&content);
            REQUIRE(content == "original backup content");
        }
        
        if (targetFile.FileExists()) {
            wxRemoveFile(targetFile.GetFullPath());
        }
    }

    SECTION("CleanupAfterExport: failure without backup (remove target)")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_cleanup_nobackup_%d"), time(nullptr));
        
        wxFileName targetFile(tempDir.GetPath(), baseName, wxT("wav"));
        wxFileName emptyBackup;
        
        {
            wxFile f(targetFile.GetFullPath(), wxFile::write);
            f.Write("partial content");
        }
        
        REQUIRE(targetFile.FileExists() == true);
        
        ExportFileProcessor::CleanupAfterExport(
            targetFile,
            emptyBackup,
            false
        );
        
        REQUIRE(targetFile.FileExists() == false);
    }

    SECTION("ExecuteExportWithFileGuard: success flow")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_guard_success_%d"), time(nullptr));
        
        wxFileName targetFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        {
            wxFile f(targetFile.GetFullPath(), wxFile::write);
            f.Write("original content");
        }
        
        REQUIRE(targetFile.FileExists() == true);
        
        FilePreparationResult prepResult;
        prepResult.targetFile = targetFile;
        prepResult.backupFile = wxFileName();
        prepResult.prepared = true;
        
        FilePaths exportedFiles;
        
        ExportResult result = ExportFileProcessor::ExecuteExportWithFileGuard(
            prepResult,
            []() {
                return ExportResult::Success;
            },
            exportedFiles
        );
        
        REQUIRE(result == ExportResult::Success);
        REQUIRE(exportedFiles.size() == 1);
        REQUIRE(exportedFiles[0] == targetFile.GetFullPath());
        
        if (targetFile.FileExists()) {
            wxRemoveFile(targetFile.GetFullPath());
        }
    }

    SECTION("ExecuteExportWithFileGuard: stopped flow")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_guard_stopped_%d"), time(nullptr));
        
        wxFileName targetFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        FilePreparationResult prepResult;
        prepResult.targetFile = targetFile;
        prepResult.backupFile = wxFileName();
        prepResult.prepared = true;
        
        FilePaths exportedFiles;
        
        ExportResult result = ExportFileProcessor::ExecuteExportWithFileGuard(
            prepResult,
            []() {
                return ExportResult::Stopped;
            },
            exportedFiles
        );
        
        REQUIRE(result == ExportResult::Stopped);
        REQUIRE(exportedFiles.size() == 1);
    }

    SECTION("ExecuteExportWithFileGuard: error flow")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_guard_error_%d"), time(nullptr));
        
        wxFileName targetFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        {
            wxFile f(targetFile.GetFullPath(), wxFile::write);
            f.Write("original content");
        }
        
        FilePreparationResult prepResult;
        prepResult.targetFile = targetFile;
        prepResult.backupFile = wxFileName();
        prepResult.prepared = true;
        
        FilePaths exportedFiles;
        
        ExportResult result = ExportFileProcessor::ExecuteExportWithFileGuard(
            prepResult,
            []() {
                return ExportResult::Error;
            },
            exportedFiles
        );
        
        REQUIRE(result == ExportResult::Error);
        REQUIRE(exportedFiles.empty() == true);
    }

    SECTION("ExecuteExportWithFileGuard: cancelled flow")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_guard_cancelled_%d"), time(nullptr));
        
        wxFileName targetFile(tempDir.GetPath(), baseName, wxT("wav"));
        
        {
            wxFile f(targetFile.GetFullPath(), wxFile::write);
            f.Write("original content");
        }
        
        FilePreparationResult prepResult;
        prepResult.targetFile = targetFile;
        prepResult.backupFile = wxFileName();
        prepResult.prepared = true;
        
        FilePaths exportedFiles;
        
        ExportResult result = ExportFileProcessor::ExecuteExportWithFileGuard(
            prepResult,
            []() {
                return ExportResult::Cancelled;
            },
            exportedFiles
        );
        
        REQUIRE(result == ExportResult::Cancelled);
        REQUIRE(exportedFiles.empty() == true);
    }

    SECTION("ExecuteExportWithFileGuard: not prepared")
    {
        FilePreparationResult prepResult;
        prepResult.prepared = false;
        
        FilePaths exportedFiles;
        
        ExportResult result = ExportFileProcessor::ExecuteExportWithFileGuard(
            prepResult,
            []() {
                return ExportResult::Success;
            },
            exportedFiles
        );
        
        REQUIRE(result == ExportResult::Error);
        REQUIRE(exportedFiles.empty() == true);
    }
}

TEST_CASE("ExportPipeline - All Key Scenarios")
{
    SECTION("Normal export: naming policy UseName")
    {
        wxString name = ExportSettingsGenerator::GenerateFileName(
            "MySong", NamingPolicy::UseName, 0);
        
        REQUIRE(name == "MySong");
    }

    SECTION("Selection export: naming policy NumberBeforeName")
    {
        wxString name1 = ExportSettingsGenerator::GenerateFileName(
            "Selection", NamingPolicy::NumberBeforeName, 0);
        wxString name2 = ExportSettingsGenerator::GenerateFileName(
            "Selection", NamingPolicy::NumberBeforeName, 1);
        wxString name3 = ExportSettingsGenerator::GenerateFileName(
            "Selection", NamingPolicy::NumberBeforeName, 9);
        
        REQUIRE(name1 == "01-Selection");
        REQUIRE(name2 == "02-Selection");
        REQUIRE(name3 == "10-Selection");
    }

    SECTION("Label export: naming policy NumberAfterPrefix")
    {
        wxString name1 = ExportSettingsGenerator::GenerateFileName(
            "ignored", NamingPolicy::NumberAfterPrefix, 0, "Track");
        wxString name2 = ExportSettingsGenerator::GenerateFileName(
            "ignored", NamingPolicy::NumberAfterPrefix, 1, "Track");
        
        REQUIRE(name1 == "Track-01");
        REQUIRE(name2 == "Track-02");
    }

    SECTION("Track export: empty name handling")
    {
        wxString name = ExportSettingsGenerator::GenerateFileName(
            "", NamingPolicy::UseName, 0);
        
        REQUIRE(!name.empty());
    }

    SECTION("Batch export: filename sanitization")
    {
        wxString name = ExportSettingsGenerator::GenerateFileName(
            "Track/Name\\With:Special?Chars*", NamingPolicy::UseName, 0);
        
        REQUIRE(name.Find('/') == wxNOT_FOUND);
        REQUIRE(name.Find('\\') == wxNOT_FOUND);
        REQUIRE(name.Find(':') == wxNOT_FOUND);
        REQUIRE(name.Find('?') == wxNOT_FOUND);
        REQUIRE(name.Find('*') == wxNOT_FOUND);
    }

    SECTION("File overwrite: PrepareFileForExport creates numbered suffix when not overwriting")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_numbered_%d"), time(nullptr));
        
        wxFileName originalFile(tempDir.GetPath(), baseName, wxT("wav"));
        wxFileName firstSuffix(tempDir.GetPath(), baseName + wxT("-2"), wxT("wav"));
        
        {
            wxFile f(originalFile.GetFullPath(), wxFile::write);
            f.Write("original");
        }
        
        FilePreparationResult result1 = ExportFileProcessor::PrepareFileForExport(
            originalFile, false
        );
        
        REQUIRE(result1.targetFile.GetName() == baseName + wxT("-2"));
        
        {
            wxFile f(result1.targetFile.GetFullPath(), wxFile::write);
            f.Write("first suffix");
        }
        
        FilePreparationResult result2 = ExportFileProcessor::PrepareFileForExport(
            originalFile, false
        );
        
        REQUIRE(result2.targetFile.GetName() == baseName + wxT("-3"));
        
        if (originalFile.FileExists()) wxRemoveFile(originalFile.GetFullPath());
        if (firstSuffix.FileExists()) wxRemoveFile(firstSuffix.GetFullPath());
        if (result2.targetFile.FileExists()) wxRemoveFile(result2.targetFile.GetFullPath());
    }

    SECTION("File overwrite: PrepareFileForExport with backup numbering")
    {
        wxFileName tempDir(wxFileName::GetTempDir(), wxEmptyString);
        wxString baseName = wxString::Format(wxT("test_backup_num_%d"), time(nullptr));
        
        wxFileName originalFile(tempDir.GetPath(), baseName, wxT("wav"));
        wxFileName backup0(tempDir.GetPath(), baseName + wxT("0"), wxT("wav"));
        wxFileName backup1(tempDir.GetPath(), baseName + wxT("1"), wxT("wav"));
        
        {
            wxFile f(originalFile.GetFullPath(), wxFile::write);
            f.Write("original");
        }
        {
            wxFile f(backup0.GetFullPath(), wxFile::write);
            f.Write("backup0");
        }
        {
            wxFile f(backup1.GetFullPath(), wxFile::write);
            f.Write("backup1");
        }
        
        FilePreparationResult result = ExportFileProcessor::PrepareFileForExport(
            originalFile, true
        );
        
        REQUIRE(result.prepared == true);
        REQUIRE(result.backupFile.GetName() == baseName + wxT("2"));
        REQUIRE(originalFile.FileExists() == false);
        REQUIRE(result.backupFile.FileExists() == true);
        
        if (backup0.FileExists()) wxRemoveFile(backup0.GetFullPath());
        if (backup1.FileExists()) wxRemoveFile(backup1.GetFullPath());
        if (result.backupFile.FileExists()) wxRemoveFile(result.backupFile.GetFullPath());
    }
}

TEST_CASE("ExportUtils - FindExportWaveTracks API")
{
    SECTION("FindExportWaveTracks signature exists (mute/solo filtering)")
    {
        using FindExportWaveTracksFunc = TrackIterRange<const WaveTrack>(*)(
            const TrackList&, bool);

        FindExportWaveTracksFunc func = &ExportUtils::FindExportWaveTracks;
        REQUIRE(func != nullptr);
    }

    SECTION("HasSelectedAudio signature exists")
    {
        using HasSelectedAudioFunc = bool(*)(const AudacityProject&);

        HasSelectedAudioFunc func = &ExportUtils::HasSelectedAudio;
        REQUIRE(func != nullptr);
    }
}

TEST_CASE("ExportFileSettings - Structure Validation")
{
    SECTION("Default constructor")
    {
        ExportFileSettings settings;
        REQUIRE(settings.filename.IsOk() == false);
        REQUIRE(settings.timeRange.t0 == 0.0);
        REQUIRE(settings.timeRange.t1 == 0.0);
        REQUIRE(settings.timeRange.selectedOnly == false);
        REQUIRE(settings.channels == 1);
        REQUIRE(settings.tags.has_value() == false);
    }

    SECTION("Parameterized constructor (normal export)")
    {
        wxFileName fn("/output", "song", wxT("wav"));
        ExportTimeRange timeRange(0.0, 10.0, false);
        unsigned channels = 2;

        ExportFileSettings settings(fn, timeRange, channels);

        REQUIRE(settings.filename.GetName() == wxT("song"));
        REQUIRE(settings.filename.GetExt() == wxT("wav"));
        REQUIRE(settings.timeRange.t0 == 0.0);
        REQUIRE(settings.timeRange.t1 == 10.0);
        REQUIRE(settings.timeRange.selectedOnly == false);
        REQUIRE(settings.channels == 2);
    }

    SECTION("Parameterized constructor (selection export - selectedOnly=true)")
    {
        wxFileName fn("/output", "selection", wxT("wav"));
        ExportTimeRange timeRange(2.5, 7.5, true);
        unsigned channels = 1;

        ExportFileSettings settings(fn, timeRange, channels);

        REQUIRE(settings.timeRange.selectedOnly == true);
        REQUIRE(settings.timeRange.t0 == 2.5);
        REQUIRE(settings.timeRange.t1 == 7.5);
    }

    SECTION("timeRange.selectedOnly for different export modes")
    {
        ExportFileSettings normalExport;
        normalExport.timeRange.selectedOnly = false;
        REQUIRE(normalExport.timeRange.selectedOnly == false);

        ExportFileSettings selectionExport;
        selectionExport.timeRange.selectedOnly = true;
        REQUIRE(selectionExport.timeRange.selectedOnly == true);
    }

    SECTION("timeRange t0/t1 boundaries")
    {
        ExportFileSettings settings;
        settings.timeRange.t0 = 1.5;
        settings.timeRange.t1 = 8.5;

        REQUIRE(settings.timeRange.t0 == 1.5);
        REQUIRE(settings.timeRange.t1 == 8.5);
        REQUIRE(settings.timeRange.t0 < settings.timeRange.t1);
    }

    SECTION("channels configuration")
    {
        ExportFileSettings mono;
        mono.channels = 1;
        REQUIRE(mono.channels == 1);

        ExportFileSettings stereo;
        stereo.channels = 2;
        REQUIRE(stereo.channels == 2);
    }

    SECTION("ExportTimeRange default values")
    {
        ExportTimeRange range;
        REQUIRE(range.t0 == 0.0);
        REQUIRE(range.t1 == 0.0);
        REQUIRE(range.selectedOnly == false);
    }

    SECTION("ExportTimeRange parameterized constructor")
    {
        ExportTimeRange range(1.0, 5.0, true);
        REQUIRE(range.t0 == 1.0);
        REQUIRE(range.t1 == 5.0);
        REQUIRE(range.selectedOnly == true);
    }
}

TEST_CASE("ExportSettingsGenerator - ExportFileSettings Generation")
{
    SECTION("GetExportWaveTracks signature exists (mute/solo filtering)")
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
