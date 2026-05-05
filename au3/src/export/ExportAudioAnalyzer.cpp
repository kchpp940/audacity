/**********************************************************************

  Audacity: A Digital Audio Editor

  ExportAudioAnalyzer.cpp

  Analyzes audio for loudness, peak, clipping risk, and silence ratio
  before export.

**********************************************************************/

#include "ExportAudioAnalyzer.h"

#include <cmath>
#include <algorithm>

#include "au3-wave-track/WaveTrack.h"
#include "au3-wave-track/WaveChannelUtilities.h"
#include "au3-track/TrackList.h"
#include "au3-project/Project.h"
#include "au3-utility/MemoryX.h"

namespace {
constexpr double SILENCE_THRESHOLD_LINEAR = 0.001;
constexpr double ANALYSIS_BLOCK_SIZE = 0.01;
}

ExportAudioAnalyzer::ExportAudioAnalyzer(AudacityProject& project)
    : mProject(project)
{
}

ExportAudioAnalysisResult ExportAudioAnalyzer::Analyze(
    double t0, double t1,
    bool selectedOnly,
    const ProgressReporter& progressReporter,
    const CancelChecker& cancelChecker)
{
    ExportAudioAnalysisResult result;
    result.targetLoudnessLUFS = DEFAULT_TARGET_LOUDNESS_LUFS;
    result.targetPeakdB = DEFAULT_MAX_PEAK_DB;

    auto& tracks = TrackList::Get(mProject);
    auto exportTracks = tracks.Any<const WaveTrack>()
        + (selectedOnly ? &Track::IsSelected : &Track::Any)
        - &WaveTrack::GetMute;

    std::vector<TrackAnalysis> trackAnalyses;
    double totalDuration = 0.0;
    double totalProgress = 0.0;
    size_t trackCount = 0;

    for (const auto track : exportTracks) {
        if (cancelChecker && cancelChecker()) {
            return result;
        }

        auto trackT0 = std::max(t0, track->GetStartTime());
        auto trackT1 = std::min(t1, track->GetEndTime());

        if (trackT0 >= trackT1) {
            continue;
        }

        auto trackAnalysis = AnalyzeTrack(
            *track, trackT0, trackT1,
            [&](double progress) {
                if (progressReporter) {
                    double overallProgress = totalProgress + progress / exportTracks.size();
                    progressReporter(overallProgress);
                }
            },
            cancelChecker);

        if (cancelChecker && cancelChecker()) {
            return result;
        }

        trackAnalyses.push_back(trackAnalysis);
        totalDuration = std::max(totalDuration, trackT1 - trackT0);
        totalProgress = static_cast<double>(++trackCount) / exportTracks.size();

        if (progressReporter) {
            progressReporter(totalProgress);
        }
    }

    if (trackAnalyses.empty()) {
        return result;
    }

    result.totalDuration = totalDuration;
    result.integratedLoudnessLUFS = CalculateIntegratedLoudness(trackAnalyses, totalDuration);
    result.silenceRatio = CalculateSilenceRatio(trackAnalyses, totalDuration);
    result.silenceDuration = result.silenceRatio * totalDuration;

    double globalMaxAbs = 0.0;
    for (const auto& ta : trackAnalyses) {
        double trackMaxAbs = std::max(std::abs(ta.minSample), std::abs(ta.maxSample));
        globalMaxAbs = std::max(globalMaxAbs, trackMaxAbs);
    }

    result.maxSampleValue = globalMaxAbs;
    result.truePeakdB = (globalMaxAbs > 0.0) ? LINEAR_TO_DB(globalMaxAbs) : -INFINITY;
    result.hasClippingRisk = HasClippingRisk(result.truePeakdB);

    result.suggestedGaindB = CalculateSuggestedGain(
        result.integratedLoudnessLUFS,
        result.truePeakdB,
        result.targetLoudnessLUFS,
        result.targetPeakdB);

    return result;
}

double ExportAudioAnalyzer::CalculateSuggestedGain(
    double currentLoudnessLUFS,
    double currentPeakdB,
    double targetLoudnessLUFS,
    double maxAllowedPeakdB)
{
    double gainForLoudness = targetLoudnessLUFS - currentLoudnessLUFS;
    double maxAllowedGain = maxAllowedPeakdB - currentPeakdB;

    return std::min(gainForLoudness, maxAllowedGain);
}

bool ExportAudioAnalyzer::HasClippingRisk(double peakdB, double thresholddB)
{
    return peakdB >= thresholddB;
}

ExportAudioAnalyzer::TrackAnalysis ExportAudioAnalyzer::AnalyzeTrack(
    const WaveTrack& track,
    double t0, double t1,
    const ProgressReporter& progressReporter,
    const CancelChecker& cancelChecker)
{
    TrackAnalysis result;
    result.duration = t1 - t0;

    auto channels = track.Channels();
    size_t channelCount = channels.size();

    if (channelCount == 0) {
        return result;
    }

    double totalRMS = 0.0;
    double globalMin = std::numeric_limits<double>::max();
    double globalMax = std::numeric_limits<double>::lowest();
    double totalSilence = 0.0;

    for (size_t i = 0; i < channelCount; ++i) {
        if (cancelChecker && cancelChecker()) {
            return result;
        }

        const auto& channel = *channels[i];
        auto channelAnalysis = AnalyzeChannel(
            channel, t0, t1,
            [&](double progress) {
                if (progressReporter) {
                    double channelProgress = static_cast<double>(i) / channelCount;
                    double overallProgress = channelProgress + progress / channelCount;
                    progressReporter(overallProgress);
                }
            },
            cancelChecker);

        totalRMS += channelAnalysis.rms * channelAnalysis.rms;
        globalMin = std::min(globalMin, channelAnalysis.minSample);
        globalMax = std::max(globalMax, channelAnalysis.maxSample);
        totalSilence = std::max(totalSilence, channelAnalysis.silenceDuration);
    }

    result.rms = sqrt(totalRMS / channelCount);
    result.minSample = globalMin;
    result.maxSample = globalMax;
    result.silenceDuration = totalSilence;

    return result;
}

ExportAudioAnalyzer::TrackAnalysis ExportAudioAnalyzer::AnalyzeChannel(
    const WaveChannel& channel,
    double t0, double t1,
    const ProgressReporter& progressReporter,
    const CancelChecker& cancelChecker)
{
    TrackAnalysis result;
    result.duration = t1 - t0;

    if (t0 >= t1) {
        return result;
    }

    auto minMax = WaveChannelUtilities::GetMinMax(channel, t0, t1, false);
    result.minSample = minMax.first;
    result.maxSample = minMax.second;

    double rmsValue = WaveChannelUtilities::GetRMS(channel, t0, t1, false);
    result.rms = rmsValue;

    double silenceThresholdLinear = DB_TO_LINEAR(SILENCE_THRESHOLD_DB);
    result.silenceDuration = CalculateSilenceDuration(
        channel, t0, t1, silenceThresholdLinear,
        progressReporter, cancelChecker);

    return result;
}

double ExportAudioAnalyzer::CalculateIntegratedLoudness(
    const std::vector<TrackAnalysis>& trackAnalyses,
    double totalDuration) const
{
    if (trackAnalyses.empty() || totalDuration <= 0.0) {
        return -INFINITY;
    }

    double totalPower = 0.0;
    for (const auto& ta : trackAnalyses) {
        totalPower += ta.rms * ta.rms * ta.duration;
    }

    double avgPower = totalPower / totalDuration;
    double avgRMS = sqrt(avgPower);

    if (avgRMS <= 0.0) {
        return -INFINITY;
    }

    return LINEAR_TO_DB(avgRMS) - 0.691;
}

double ExportAudioAnalyzer::CalculateSilenceRatio(
    const std::vector<TrackAnalysis>& trackAnalyses,
    double totalDuration) const
{
    if (trackAnalyses.empty() || totalDuration <= 0.0) {
        return 0.0;
    }

    double maxSilenceDuration = 0.0;
    for (const auto& ta : trackAnalyses) {
        maxSilenceDuration = std::max(maxSilenceDuration, ta.silenceDuration);
    }

    return maxSilenceDuration / totalDuration;
}

double ExportAudioAnalyzer::CalculateSilenceDuration(
    const WaveChannel& channel,
    double t0, double t1,
    double silenceThreshold,
    const ProgressReporter& progressReporter,
    const CancelChecker& cancelChecker)
{
    if (t0 >= t1) {
        return 0.0;
    }

    double rate = channel.GetTrack().GetRate();
    sampleCount startSample = channel.TimeToLongSamples(t0);
    sampleCount endSample = channel.TimeToLongSamples(t1);
    size_t totalSamples = (endSample - startSample).as_size_t();

    if (totalSamples == 0) {
        return 0.0;
    }

    constexpr size_t blockSize = 4096;
    size_t silenceSamples = 0;
    size_t samplesProcessed = 0;

    std::vector<float> buffer(blockSize);

    while (samplesProcessed < totalSamples) {
        if (cancelChecker && cancelChecker()) {
            return 0.0;
        }

        size_t samplesToRead = std::min(blockSize, totalSamples - samplesProcessed);
        sampleCount currentSample = startSample + samplesProcessed;

        bool success = channel.GetFloats(
            buffer.data(),
            currentSample,
            samplesToRead,
            FillFormat::fillZero,
            false);

        if (!success) {
            samplesProcessed += samplesToRead;
            continue;
        }

        for (size_t i = 0; i < samplesToRead; ++i) {
            if (std::abs(buffer[i]) < silenceThreshold) {
                ++silenceSamples;
            }
        }

        samplesProcessed += samplesToRead;

        if (progressReporter) {
            progressReporter(static_cast<double>(samplesProcessed) / totalSamples);
        }
    }

    return static_cast<double>(silenceSamples) / rate;
}
