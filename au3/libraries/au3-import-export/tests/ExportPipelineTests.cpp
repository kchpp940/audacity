/*  SPDX-License-Identifier: GPL-2.0-or-later */
/*!********************************************************************

  Audacity: A Digital Audio Editor

  ExportPipelineTests.cpp

  Minimal unit tests for export pipeline regression testing.
  Focuses on pure logic that doesn't require full project context.

  COVERAGE:
  - ExportSettingsGenerator::GenerateFileName
  - ExportSettingsGenerator::SanitizeFileName
  - ExportFileProcessor: file preparation, backup, cleanup, RAII guard
  - ExportFileSettings: timeRange (t0/t1/selectedOnly), channels

**********************************************************************/
#include "ExportCoordinatorTypes.h"
#include "ExportSettingsGenerator.h"
#include "ExportFileProcessor.h"

#include <catch2/catch.hpp>
#include <wx/filename.h>
#include <wx/filefn.h>
#include <wx/file.h>
#include <ctime>
#include <fstream>
#include <memory>

namespace {

wxString CreateTempDir()
{
    wxString dir = wxFileName::CreateTempFileName(wxEmptyString);
    if (!dir.empty())
    {
        wxRemoveFile(dir);
        wxMkdir(dir);
    }
    return dir;
}

void RemoveTempDir(const wxString& dir)
{
    if (!dir.empty())
    {
        wxFileName::Rmdir(dir, wxPATH_RMDIR_FULL | wxPATH_RMDIR_RECURSIVE);
    }
}

}

TEST_CASE("ExportSettingsGenerator::GenerateFileName - UseName policy")
{
    wxString name = ExportSettingsGenerator::GenerateFileName(
        "MyTrack", NamingPolicy::UseName, 0);
    REQUIRE(name == "MyTrack");
}

TEST_CASE("ExportSettingsGenerator::GenerateFileName - NumberBeforeName policy")
{
    REQUIRE(ExportSettingsGenerator::GenerateFileName(
        "Track", NamingPolicy::NumberBeforeName, 0) == "01-Track");
    REQUIRE(ExportSettingsGenerator::GenerateFileName(
        "Track", NamingPolicy::NumberBeforeName, 1) == "02-Track");
    REQUIRE(ExportSettingsGenerator::GenerateFileName(
        "Track", NamingPolicy::NumberBeforeName, 9) == "10-Track");
}

TEST_CASE("ExportSettingsGenerator::GenerateFileName - NumberAfterPrefix policy")
{
    REQUIRE(ExportSettingsGenerator::GenerateFileName(
        "ignored", NamingPolicy::NumberAfterPrefix, 0, "Audio") == "Audio-01");
    REQUIRE(ExportSettingsGenerator::GenerateFileName(
        "ignored", NamingPolicy::NumberAfterPrefix, 1, "Audio") == "Audio-02");
}

TEST_CASE("ExportSettingsGenerator::GenerateFileName - Empty name handling")
{
    wxString name = ExportSettingsGenerator::GenerateFileName(
        "", NamingPolicy::UseName, 0);
    REQUIRE(!name.empty());
}

TEST_CASE("ExportSettingsGenerator::SanitizeFileName - Removes special characters")
{
    wxString name = "Test/File:Name\\With*Special?Chars";
    ExportSettingsGenerator::SanitizeFileName(name);

    REQUIRE(name.Find('/') == wxNOT_FOUND);
    REQUIRE(name.Find('\\') == wxNOT_FOUND);
    REQUIRE(name.Find(':') == wxNOT_FOUND);
    REQUIRE(name.Find('*') == wxNOT_FOUND);
    REQUIRE(name.Find('?') == wxNOT_FOUND);
}

TEST_CASE("ExportFileProcessor::PrepareFileForExport - New file")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "newfile.wav");

    auto result = ExportFileProcessor::PrepareFileForExport(target, false);

    REQUIRE(result.prepared == true);
    REQUIRE(result.targetFile.GetFullPath() == target.GetFullPath());
    REQUIRE(result.backupFile.GetFullPath().empty());

    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::PrepareFileForExport - Existing file, no overwrite")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "existing.wav");

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("original content");
    }

    REQUIRE(target.FileExists());

    auto result = ExportFileProcessor::PrepareFileForExport(target, false);

    REQUIRE(result.prepared == true);
    REQUIRE(result.targetFile.GetFullPath() != target.GetFullPath());
    REQUIRE(result.targetFile.GetName().StartsWith("existing"));

    if (target.FileExists()) wxRemoveFile(target.GetFullPath());
    if (result.targetFile.FileExists()) wxRemoveFile(result.targetFile.GetFullPath());
    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::PrepareFileForExport - Existing file, overwrite mode creates backup")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "overwrite_me.wav");

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("original content to backup");
    }

    REQUIRE(target.FileExists());

    auto result = ExportFileProcessor::PrepareFileForExport(target, true);

    REQUIRE(result.prepared == true);
    REQUIRE(result.targetFile.GetFullPath() == target.GetFullPath());
    REQUIRE(!result.backupFile.GetFullPath().empty());
    REQUIRE(result.backupFile.FileExists());
    REQUIRE(!target.FileExists());

    if (result.backupFile.FileExists()) wxRemoveFile(result.backupFile.GetFullPath());
    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::PrepareFileForExport - Backup numbering increments")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxString baseName = wxString::Format(wxT("backup_test_%d"), (int)time(nullptr));
    wxFileName original(tempDir.GetPath(), baseName, wxT("wav"));
    wxFileName backup0(tempDir.GetPath(), baseName + wxT("0"), wxT("wav"));

    {
        wxFile f(original.GetFullPath(), wxFile::write);
        f.Write("original");
    }
    {
        wxFile f(backup0.GetFullPath(), wxFile::write);
        f.Write("backup0");
    }

    REQUIRE(original.FileExists());
    REQUIRE(backup0.FileExists());

    auto result = ExportFileProcessor::PrepareFileForExport(original, true);

    REQUIRE(result.prepared == true);
    REQUIRE(result.backupFile.GetName().Contains(wxT("1")));
    REQUIRE(!original.FileExists());

    if (backup0.FileExists()) wxRemoveFile(backup0.GetFullPath());
    if (result.backupFile.FileExists()) wxRemoveFile(result.backupFile.GetFullPath());
    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::CleanupAfterExport - Success removes backup")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "target.wav");
    wxFileName backup(tempDir, "backup.wav0");

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("new content");
    }
    {
        wxFile f(backup.GetFullPath(), wxFile::write);
        f.Write("old content");
    }

    REQUIRE(target.FileExists());
    REQUIRE(backup.FileExists());

    ExportFileProcessor::CleanupAfterExport(target, backup, true);

    REQUIRE(target.FileExists());
    REQUIRE(!backup.FileExists());

    if (target.FileExists()) wxRemoveFile(target.GetFullPath());
    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::CleanupAfterExport - Failure restores backup")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "failed.wav");
    wxFileName backup(tempDir, "backup.wav0");
    wxString originalContent = "original backup content";

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("failed partial content");
    }
    {
        wxFile f(backup.GetFullPath(), wxFile::write);
        f.Write(originalContent);
    }

    REQUIRE(target.FileExists());
    REQUIRE(backup.FileExists());

    ExportFileProcessor::CleanupAfterExport(target, backup, false);

    REQUIRE(target.FileExists());
    REQUIRE(!backup.FileExists());

    {
        wxFile f(target.GetFullPath(), wxFile::read);
        wxString content;
        f.ReadAll(&content);
        REQUIRE(content == originalContent);
    }

    if (target.FileExists()) wxRemoveFile(target.GetFullPath());
    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::CleanupAfterExport - No backup, failure removes target")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "partial.wav");
    wxFileName emptyBackup;

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("partial content");
    }

    REQUIRE(target.FileExists());

    ExportFileProcessor::CleanupAfterExport(target, emptyBackup, false);

    REQUIRE(!target.FileExists());

    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::ExportFileGuard - Destructor cleans up without MarkSuccess")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "guard_test.wav");
    wxFileName backup;

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("export in progress");
    }

    REQUIRE(target.FileExists());

    {
        ExportFileProcessor::ExportFileGuard guard(target, backup);
    }

    REQUIRE(!target.FileExists());

    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::ExportFileGuard - MarkSuccess preserves target")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "guard_success.wav");
    wxFileName backup;

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("successful export");
    }

    REQUIRE(target.FileExists());

    {
        ExportFileProcessor::ExportFileGuard guard(target, backup);
        guard.MarkSuccess();
    }

    REQUIRE(target.FileExists());

    if (target.FileExists()) wxRemoveFile(target.GetFullPath());
    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::ExportFileGuard - MarkFailure removes target")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "guard_failure.wav");
    wxFileName backup;

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("failed export");
    }

    REQUIRE(target.FileExists());

    {
        ExportFileProcessor::ExportFileGuard guard(target, backup);
        guard.MarkFailure();
    }

    REQUIRE(!target.FileExists());

    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::ExportFileGuard - GetTargetFile/GetBackupFile")
{
    wxFileName target("/test/path", "test.wav");
    wxFileName backup("/test/path", "test.wav0");

    ExportFileProcessor::ExportFileGuard guard(target, backup);

    REQUIRE(guard.GetTargetFile().GetFullPath() == target.GetFullPath());
    REQUIRE(guard.GetBackupFile().GetFullPath() == backup.GetFullPath());
}

TEST_CASE("ExportFileProcessor::ExecuteExportWithFileGuard - Success flow")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "execute_test.wav");

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("original content");
    }

    REQUIRE(target.FileExists());

    FilePreparationResult prepResult;
    prepResult.targetFile = target;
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
    REQUIRE(exportedFiles[0] == target.GetFullPath());

    if (target.FileExists()) wxRemoveFile(target.GetFullPath());
    RemoveTempDir(tempDir);
}

TEST_CASE("ExportFileProcessor::ExecuteExportWithFileGuard - Not prepared returns Error")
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
    REQUIRE(exportedFiles.empty());
}

TEST_CASE("ExportFileProcessor::ExecuteExportWithFileGuard - Error flow")
{
    wxString tempDir = CreateTempDir();
    REQUIRE(!tempDir.empty());

    wxFileName target(tempDir, "error_test.wav");

    {
        wxFile f(target.GetFullPath(), wxFile::write);
        f.Write("original content");
    }

    FilePreparationResult prepResult;
    prepResult.targetFile = target;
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
    REQUIRE(exportedFiles.empty());

    RemoveTempDir(tempDir);
}

TEST_CASE("ExportTimeRange - Default constructor")
{
    ExportTimeRange range;
    REQUIRE(range.t0 == 0.0);
    REQUIRE(range.t1 == 0.0);
    REQUIRE(range.selectedOnly == false);
}

TEST_CASE("ExportTimeRange - Parameterized constructor")
{
    ExportTimeRange range(1.5, 3.5, true);
    REQUIRE(range.t0 == 1.5);
    REQUIRE(range.t1 == 3.5);
    REQUIRE(range.selectedOnly == true);
}

TEST_CASE("ExportFileSettings - Default constructor")
{
    ExportFileSettings settings;
    REQUIRE(settings.channels == 1);
    REQUIRE(settings.timeRange.t0 == 0.0);
    REQUIRE(settings.timeRange.t1 == 0.0);
    REQUIRE(settings.timeRange.selectedOnly == false);
}

TEST_CASE("ExportFileSettings - Parameterized constructor")
{
    wxFileName fn("/output/path", "song", "wav");
    ExportTimeRange timeRange(0.0, 10.0, false);

    ExportFileSettings settings(fn, timeRange, 2);

    REQUIRE(settings.filename.GetFullPath() == fn.GetFullPath());
    REQUIRE(settings.channels == 2);
    REQUIRE(settings.timeRange.t0 == 0.0);
    REQUIRE(settings.timeRange.t1 == 10.0);
    REQUIRE(settings.timeRange.selectedOnly == false);
}

TEST_CASE("ExportFileSettings - Selection export (selectedOnly=true)")
{
    wxFileName fn("/output", "selection", "wav");
    ExportTimeRange timeRange(2.5, 7.5, true);

    ExportFileSettings settings(fn, timeRange, 1);

    REQUIRE(settings.timeRange.selectedOnly == true);
    REQUIRE(settings.timeRange.t0 == 2.5);
    REQUIRE(settings.timeRange.t1 == 7.5);
}

TEST_CASE("ExportFileSettings - Channel configurations")
{
    ExportFileSettings mono;
    mono.channels = 1;
    REQUIRE(mono.channels == 1);

    ExportFileSettings stereo;
    stereo.channels = 2;
    REQUIRE(stereo.channels == 2);
}

TEST_CASE("ExportFileSettings - Time range boundaries")
{
    ExportFileSettings settings;
    settings.timeRange.t0 = 1.5;
    settings.timeRange.t1 = 8.5;

    REQUIRE(settings.timeRange.t0 == 1.5);
    REQUIRE(settings.timeRange.t1 == 8.5);
    REQUIRE(settings.timeRange.t0 < settings.timeRange.t1);
}

TEST_CASE("ExportFormatConfig - Default values")
{
    ExportFormatConfig config;
    REQUIRE(config.plugin == nullptr);
    REQUIRE(config.formatIndex == 0);
    REQUIRE(config.sampleRate == 44100.0);
    REQUIRE(config.channels == 1);
    REQUIRE(config.mixerSpec == nullptr);
}

TEST_CASE("MultipleFilesExportConfig - Default values")
{
    MultipleFilesExportConfig config;
    REQUIRE(config.splitMode == SplitMode::ByTracks);
    REQUIRE(config.namingPolicy == NamingPolicy::UseName);
    REQUIRE(config.overwriteExisting == false);
    REQUIRE(config.skipSilenceAtBeginning == false);
    REQUIRE(config.includeAudioBeforeFirstLabel == false);
}

TEST_CASE("MultipleFilesExportConfig - Label split mode")
{
    MultipleFilesExportConfig config;
    config.splitMode = SplitMode::ByLabels;
    config.namingPolicy = NamingPolicy::NumberBeforeName;
    config.overwriteExisting = true;

    REQUIRE(config.splitMode == SplitMode::ByLabels);
    REQUIRE(config.namingPolicy == NamingPolicy::NumberBeforeName);
    REQUIRE(config.overwriteExisting == true);
}

TEST_CASE("ExportConfig - Mode switching")
{
    ExportConfig config;

    REQUIRE(config.IsSingleFile() == true);
    REQUIRE(config.IsMultipleFiles() == false);

    config.mode = MultipleFilesExportConfig{};

    REQUIRE(config.IsSingleFile() == false);
    REQUIRE(config.IsMultipleFiles() == true);
}

TEST_CASE("FilePreparationResult - Default values")
{
    FilePreparationResult result;
    REQUIRE(result.prepared == false);
    REQUIRE(result.errorMessage.empty());
}

TEST_CASE("ExportResultInfo - Default values")
{
    ExportResultInfo info;
    REQUIRE(info.result == ExportResult::Error);
    REQUIRE(info.exportedFiles.empty());
}

TEST_CASE("ExportResultInfo - Parameterized values")
{
    ExportResultInfo info;
    info.result = ExportResult::Success;
    info.exportedFiles = { "/path/to/file1.wav", "/path/to/file2.wav" };

    REQUIRE(info.result == ExportResult::Success);
    REQUIRE(info.exportedFiles.size() == 2);
    REQUIRE(info.exportedFiles[0] == "/path/to/file1.wav");
    REQUIRE(info.exportedFiles[1] == "/path/to/file2.wav");
}

TEST_CASE("SplitMode - Enum values")
{
    REQUIRE(static_cast<int>(SplitMode::ByLabels) == 0);
    REQUIRE(static_cast<int>(SplitMode::ByTracks) == 1);
}

TEST_CASE("NamingPolicy - Enum values")
{
    REQUIRE(static_cast<int>(NamingPolicy::UseName) == 0);
    REQUIRE(static_cast<int>(NamingPolicy::NumberBeforeName) == 1);
    REQUIRE(static_cast<int>(NamingPolicy::NumberAfterPrefix) == 2);
}
