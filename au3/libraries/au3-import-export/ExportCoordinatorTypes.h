/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportCoordinatorTypes.h

  Vitaly Sverchinsky split from ExportAudioDialog.cpp

  Data types for export coordination layer.
  These types encapsulate export configuration without UI dependencies.

**********************************************************************/

#pragma once

#include <variant>
#include <vector>
#include <optional>
#include <wx/filename.h>
#include <wx/string.h>

#include "ExportTypes.h"

class Tags;
class ExportPlugin;

namespace MixerOptions {
class Downmix;
}

namespace ExportCoordinator {

enum class ExportRangeMode
{
    EntireProject,
    Selection,
    MultipleFiles
};

enum class SplitMode
{
    ByLabels,
    ByTracks
};

enum class NamingPolicy
{
    UseName,
    NumberBeforeName,
    NumberAfterPrefix
};

struct ExportTimeRange
{
    double t0{ 0.0 };
    double t1{ 0.0 };
    bool selectedOnly{ false };

    ExportTimeRange() = default;
    ExportTimeRange(double t0_, double t1_, bool selectedOnly_ = false)
        : t0(t0_), t1(t1_), selectedOnly(selectedOnly_)
    {}
};

struct ExportFileSettings
{
    wxFileName filename;
    ExportTimeRange timeRange;
    unsigned channels{ 1 };
    std::optional<Tags> tags;

    ExportFileSettings() = default;
    ExportFileSettings(const wxFileName& fn, const ExportTimeRange& tr,
                       unsigned ch, std::optional<Tags> t = {})
        : filename(fn), timeRange(tr), channels(ch), tags(std::move(t))
    {}
};

struct ExportFormatConfig
{
    const ExportPlugin* plugin{ nullptr };
    int formatIndex{ 0 };
    ExportProcessor::Parameters parameters;
    double sampleRate{ 44100.0 };
    int channels{ 1 };
    MixerOptions::Downmix* mixerSpec{ nullptr };
    wxString outputPath;
    wxString baseName;
};

struct SingleFileExportConfig
{
    ExportRangeMode rangeMode{ ExportRangeMode::EntireProject };
    bool skipSilenceAtBeginning{ false };
};

struct MultipleFilesExportConfig
{
    SplitMode splitMode{ SplitMode::ByTracks };
    NamingPolicy namingPolicy{ NamingPolicy::UseName };
    wxString fileNamePrefix;
    bool includeAudioBeforeFirstLabel{ false };
    bool skipSilenceAtBeginning{ false };
    bool overwriteExisting{ false };
};

struct ExportConfig
{
    ExportFormatConfig format;

    std::variant<SingleFileExportConfig, MultipleFilesExportConfig> mode;

    bool IsSingleFile() const
    {
        return std::holds_alternative<SingleFileExportConfig>(mode);
    }

    bool IsMultipleFiles() const
    {
        return std::holds_alternative<MultipleFilesExportConfig>(mode);
    }

    const SingleFileExportConfig& GetSingleFileConfig() const
    {
        return std::get<SingleFileExportConfig>(mode);
    }

    const MultipleFilesExportConfig& GetMultipleFilesConfig() const
    {
        return std::get<MultipleFilesExportConfig>(mode);
    }

    SingleFileExportConfig& GetSingleFileConfig()
    {
        return std::get<SingleFileExportConfig>(mode);
    }

    MultipleFilesExportConfig& GetMultipleFilesConfig()
    {
        return std::get<MultipleFilesExportConfig>(mode);
    }
};

struct ExportResultInfo
{
    ExportResult result{ ExportResult::Error };
    FilePaths exportedFiles;
};

}
