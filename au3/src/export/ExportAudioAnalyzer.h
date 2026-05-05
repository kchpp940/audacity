/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportAudioAnalyzer.h

  Analyzes audio for loudness, peak, clipping risk, and silence ratio
  before export.

**********************************************************************/

#ifndef __AUDACITY_EXPORT_AUDIO_ANALYZER__
#define __AUDACITY_EXPORT_AUDIO_ANALYZER__

#include <functional>
#include <vector>
#include <optional>

class AudacityProject;
class WaveTrack;
class WaveChannel;

struct ExportAudioAnalysisResult
{
    double integratedLoudnessLUFS = 0.0;
    double truePeakdB = 0.0;
    double maxSampleValue = 0.0;
    bool hasClippingRisk = false;
    double silenceRatio = 0.0;
    double totalDuration = 0.0;
    double silenceDuration = 0.0;
    double suggestedGaindB = 0.0;
    double targetLoudnessLUFS = -23.0;
    double targetPeakdB = -1.0;

    bool isEmpty() const { return totalDuration <= 0.0; }
};

class ExportAudioAnalyzer final
{
public:
    using ProgressReporter = std::function<void(double)>;
    using CancelChecker = std::function<bool()>;

    explicit ExportAudioAnalyzer(AudacityProject& project);
    ~ExportAudioAnalyzer() = default;

    ExportAudioAnalysisResult Analyze(
        double t0, double t1,
        bool selectedOnly,
        const ProgressReporter& progressReporter = nullptr,
        const CancelChecker& cancelChecker = nullptr);

    static double CalculateSuggestedGain(
        double currentLoudnessLUFS,
        double currentPeakdB,
        double targetLoudnessLUFS = -23.0,
        double maxAllowedPeakdB = -1.0);

    static bool HasClippingRisk(double peakdB, double thresholddB = -0.3);

private:
    AudacityProject& mProject;

    struct TrackAnalysis
    {
        double rms = 0.0;
        double peak = 0.0;
        double minSample = 0.0;
        double maxSample = 0.0;
        double duration = 0.0;
        double silenceDuration = 0.0;
    };

    TrackAnalysis AnalyzeTrack(
        const WaveTrack& track,
        double t0, double t1,
        const ProgressReporter& progressReporter,
        const CancelChecker& cancelChecker);

    TrackAnalysis AnalyzeChannel(
        const WaveChannel& channel,
        double t0, double t1,
        const ProgressReporter& progressReporter,
        const CancelChecker& cancelChecker);

    double CalculateIntegratedLoudness(
        const std::vector<TrackAnalysis>& trackAnalyses,
        double totalDuration) const;

    double CalculateSilenceRatio(
        const std::vector<TrackAnalysis>& trackAnalyses,
        double totalDuration) const;

    static constexpr double SILENCE_THRESHOLD_DB = -60.0;
    static constexpr double CLIPPING_THRESHOLD_DB = -0.3;
    static constexpr double DEFAULT_TARGET_LOUDNESS_LUFS = -23.0;
    static constexpr double DEFAULT_MAX_PEAK_DB = -1.0;
};

#endif
