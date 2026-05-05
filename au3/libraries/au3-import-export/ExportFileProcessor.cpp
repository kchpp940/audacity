/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportFileProcessor.cpp

  Handles file preparation, overwrite/backup logic, and cleanup
  for export operations.

**********************************************************************/

#include "ExportFileProcessor.h"

#include <wx/filefn.h>
#include <wx/filename.h>

namespace ExportCoordinator {

FilePreparationResult ExportFileProcessor::PrepareFileForExport(
    const wxFileName& originalFile,
    bool overwriteExisting)
{
    FilePreparationResult result;
    result.targetFile = originalFile;

    if (overwriteExisting) {
        wxFileName backup = originalFile;

        if (originalFile.FileExists()) {
            int suffix = 0;
            do {
                backup.SetName(originalFile.GetName()
                    + wxString::Format(wxT("%d"), suffix));
                ++suffix;
            } while (backup.FileExists());

            if (!::wxRenameFile(originalFile.GetFullPath(), backup.GetFullPath())) {
                result.prepared = false;
                result.errorMessage = _("Failed to create backup file");
                return result;
            }

            result.backupFile = backup;
        }
    } else {
        wxFileName name = originalFile;
        int i = 2;
        wxString base(originalFile.GetName());

        while (name.FileExists()) {
            name.SetName(wxString::Format(wxT("%s-%d"), base, i++));
        }

        result.targetFile = name;
    }

    result.prepared = true;
    return result;
}

void ExportFileProcessor::CleanupAfterExport(
    const wxFileName& targetFile,
    const wxFileName& backupFile,
    bool success)
{
    if (backupFile.IsOk() && backupFile.FileExists()) {
        if (success) {
            ::wxRemoveFile(backupFile.GetFullPath());
        } else {
            ::wxRemoveFile(targetFile.GetFullPath());
            ::wxRenameFile(backupFile.GetFullPath(), targetFile.GetFullPath());
        }
    } else {
        if (!success && targetFile.FileExists()) {
            ::wxRemoveFile(targetFile.GetFullPath());
        }
    }
}

ExportFileProcessor::ExportFileGuard::ExportFileGuard(
    const wxFileName& targetFile,
    const wxFileName& backupFile)
    : m_targetFile(targetFile)
    , m_backupFile(backupFile)
{
}

ExportFileProcessor::ExportFileGuard::~ExportFileGuard()
{
    if (!m_finalized) {
        CleanupAfterExport(m_targetFile, m_backupFile, m_success);
    }
}

void ExportFileProcessor::ExportFileGuard::MarkSuccess()
{
    m_success = true;
}

void ExportFileProcessor::ExportFileGuard::MarkFailure()
{
    m_success = false;
}

ExportResult ExportFileProcessor::ExecuteExportWithFileGuard(
    const FilePreparationResult& prepResult,
    ExportTask exportTask,
    FilePaths& exportedFiles)
{
    if (!prepResult.prepared) {
        return ExportResult::Error;
    }

    ExportFileGuard guard(prepResult.targetFile, prepResult.backupFile);

    auto result = exportTask();

    const bool success = (result == ExportResult::Success || result == ExportResult::Stopped);
    if (success) {
        guard.MarkSuccess();
        exportedFiles.push_back(prepResult.targetFile.GetFullPath());
    } else {
        guard.MarkFailure();
    }

    return result;
}

}
