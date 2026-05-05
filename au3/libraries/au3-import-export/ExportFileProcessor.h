/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportFileProcessor.h

  Handles file preparation, overwrite/backup logic, and cleanup
  for export operations.

  Does not depend on UI.

**********************************************************************/

#pragma once

#include "ExportCoordinatorTypes.h"
#include <wx/filename.h>
#include <functional>
#include <memory>

namespace ExportCoordinator {

struct FilePreparationResult
{
    wxFileName targetFile;
    wxFileName backupFile;
    bool prepared{ false };
    wxString errorMessage;
};

class IMPORT_EXPORT_API ExportFileProcessor final
{
public:
    static FilePreparationResult PrepareFileForExport(
        const wxFileName& originalFile,
        bool overwriteExisting);

    static void CleanupAfterExport(
        const wxFileName& targetFile,
        const wxFileName& backupFile,
        bool success);

    class ExportFileGuard final
    {
    public:
        ExportFileGuard(
            const wxFileName& targetFile,
            const wxFileName& backupFile);

        ~ExportFileGuard();

        void MarkSuccess();
        void MarkFailure();

        const wxFileName& GetTargetFile() const { return m_targetFile; }
        const wxFileName& GetBackupFile() const { return m_backupFile; }

    private:
        wxFileName m_targetFile;
        wxFileName m_backupFile;
        bool m_success{ false };
        bool m_finalized{ false };
    };

    using ExportTask = std::function<ExportResult()>;

    static ExportResult ExecuteExportWithFileGuard(
        const FilePreparationResult& prepResult,
        ExportTask exportTask,
        FilePaths& exportedFiles);
};

}
