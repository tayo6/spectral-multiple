#ifndef NOMINMAX
 #define NOMINMAX 1
#endif

#include "LayeredSampleEngine.h"

#include <cmath>
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>
#include <opusfile.h>

#ifndef WAVELENS_ENABLE_MEDIA_FOUNDATION
 #define WAVELENS_ENABLE_MEDIA_FOUNDATION 0
#endif

#if WAVELENS_ENABLE_MEDIA_FOUNDATION
 #include <windows.h>
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mfreadwrite.h>
#endif

namespace
{
#if WAVELENS_ENABLE_MEDIA_FOUNDATION
template <typename Interface>
class MfComPtr final
{
public:
    MfComPtr() = default;
    ~MfComPtr() { reset(); }

    MfComPtr (const MfComPtr&) = delete;
    MfComPtr& operator= (const MfComPtr&) = delete;

    Interface** put()
    {
        reset();
        return &pointer;
    }

    Interface* get() const noexcept { return pointer; }
    Interface* operator->() const noexcept { return pointer; }
    explicit operator bool() const noexcept { return pointer != nullptr; }

    void reset() noexcept
    {
        if (pointer != nullptr)
        {
            pointer->Release();
            pointer = nullptr;
        }
    }

private:
    Interface* pointer = nullptr;
};

bool decodeMediaFoundationAacFile (const juce::File& file,
                                   juce::AudioBuffer<float>& destination,
                                   double& decodedSampleRate,
                                   juce::String& error)
{
    const HRESULT comResult = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    const bool uninitialiseCom = SUCCEEDED (comResult);
    if (FAILED (comResult) && comResult != RPC_E_CHANGED_MODE)
    {
        error = "Windows COM could not be initialised for AAC decoding (HRESULT 0x"
              + juce::String::toHexString ((int) comResult) + ").";
        return false;
    }

    struct ComUninitializer
    {
        explicit ComUninitializer (bool shouldUninitialise) : active (shouldUninitialise) {}
        ~ComUninitializer() { if (active) CoUninitialize(); }
        bool active;
    } comUninitializer (uninitialiseCom);

    const HRESULT startupResult = MFStartup (MF_VERSION, MFSTARTUP_FULL);
    if (FAILED (startupResult))
    {
        error = "Windows Media Foundation could not start (HRESULT 0x"
              + juce::String::toHexString ((int) startupResult) + ").";
        return false;
    }

    struct MfUninitializer
    {
        ~MfUninitializer() { MFShutdown(); }
    } mfUninitializer;

    MfComPtr<IMFSourceReader> sourceReader;
    const auto path = file.getFullPathName();
    HRESULT hr = MFCreateSourceReaderFromURL (path.toWideCharPointer(), nullptr, sourceReader.put());
    if (FAILED (hr) || ! sourceReader)
    {
        error = "Windows Media Foundation could not open this AAC/MP4 file (HRESULT 0x"
              + juce::String::toHexString ((int) hr) + ").";
        return false;
    }

    hr = sourceReader->SetStreamSelection (MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (SUCCEEDED (hr))
        hr = sourceReader->SetStreamSelection (MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
    if (FAILED (hr))
    {
        error = "The file does not expose a readable audio stream (HRESULT 0x"
              + juce::String::toHexString ((int) hr) + ").";
        return false;
    }

    MfComPtr<IMFMediaType> nativeType;
    hr = sourceReader->GetNativeMediaType (MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nativeType.put());
    if (FAILED (hr) || ! nativeType)
    {
        error = "Windows Media Foundation could not identify the AAC stream format (HRESULT 0x"
              + juce::String::toHexString ((int) hr) + ").";
        return false;
    }

    UINT32 sampleRate = 0;
    UINT32 nativeChannels = 0;
    hr = nativeType->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &sampleRate);
    if (SUCCEEDED (hr))
        hr = nativeType->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &nativeChannels);
    if (FAILED (hr) || sampleRate < 8000 || sampleRate > 192000 || nativeChannels == 0)
    {
        error = "The AAC file reports unsupported audio properties.";
        return false;
    }

    // Keep mono input mono and duplicate it into the sampler's stereo buffer.
    // Stereo and wider input are decoded to interleaved stereo PCM16.
    const UINT32 outputChannels = nativeChannels == 1 ? 1u : 2u;
    const UINT32 blockAlignment = outputChannels * (UINT32) sizeof (int16_t);

    MfComPtr<IMFMediaType> outputType;
    hr = MFCreateMediaType (outputType.put());
    if (SUCCEEDED (hr)) hr = outputType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    if (SUCCEEDED (hr)) hr = outputType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
    if (SUCCEEDED (hr)) hr = outputType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, outputChannels);
    if (SUCCEEDED (hr)) hr = outputType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate);
    if (SUCCEEDED (hr)) hr = outputType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    if (SUCCEEDED (hr)) hr = outputType->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, blockAlignment);
    if (SUCCEEDED (hr)) hr = outputType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, sampleRate * blockAlignment);
    if (FAILED (hr))
    {
        error = "The AAC decoder output format could not be configured (HRESULT 0x"
              + juce::String::toHexString ((int) hr) + ").";
        return false;
    }

    hr = sourceReader->SetCurrentMediaType (MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, outputType.get());
    if (FAILED (hr))
    {
        error = "Windows could not configure PCM output for this AAC file (HRESULT 0x"
              + juce::String::toHexString ((int) hr) + ").";
        return false;
    }

    std::vector<float> left;
    std::vector<float> right;
    const size_t bytesPerFrame = (size_t) blockAlignment;
    const size_t maximumFrames = (size_t) sampleRate * 180u;

    bool reachedEnd = false;
    while (! reachedEnd)
    {
        DWORD actualStream = 0;
        DWORD streamFlags = 0;
        LONGLONG timestamp = 0;
        MfComPtr<IMFSample> sample;

        hr = sourceReader->ReadSample (MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0,
                                       &actualStream, &streamFlags, &timestamp, sample.put());
        if (FAILED (hr) || (streamFlags & MF_SOURCE_READERF_ERROR) != 0)
        {
            error = "Windows Media Foundation encountered an AAC decoding error (HRESULT 0x"
                  + juce::String::toHexString ((int) hr) + ").";
            return false;
        }

        if (sample)
        {
            MfComPtr<IMFMediaBuffer> mediaBuffer;
            hr = sample->ConvertToContiguousBuffer (mediaBuffer.put());
            if (FAILED (hr) || ! mediaBuffer)
            {
                error = "The AAC decoder returned an unreadable audio buffer.";
                return false;
            }

            BYTE* bytes = nullptr;
            DWORD maximumLength = 0;
            DWORD currentLength = 0;
            hr = mediaBuffer->Lock (&bytes, &maximumLength, &currentLength);
            if (FAILED (hr))
            {
                error = "The AAC audio buffer could not be accessed.";
                return false;
            }

            const bool aligned = (currentLength % bytesPerFrame) == 0;
            const size_t frames = aligned ? (size_t) currentLength / bytesPerFrame : 0;
            const bool withinLimit = frames <= maximumFrames - juce::jmin (maximumFrames, left.size());
            if (! aligned || ! withinLimit)
            {
                mediaBuffer->Unlock();
                error = aligned ? "Samples longer than three minutes are not supported yet."
                                : "The AAC decoder returned incomplete PCM frames.";
                return false;
            }

            for (size_t frame = 0; frame < frames; ++frame)
            {
                int16_t channelL = 0;
                int16_t channelR = 0;
                std::memcpy (&channelL, bytes + frame * bytesPerFrame, sizeof (channelL));
                if (outputChannels == 2)
                    std::memcpy (&channelR, bytes + frame * bytesPerFrame + sizeof (channelL), sizeof (channelR));
                else
                    channelR = channelL;

                left.push_back ((float) channelL / 32768.0f);
                right.push_back ((float) channelR / 32768.0f);
            }

            const HRESULT unlockResult = mediaBuffer->Unlock();
            if (FAILED (unlockResult))
            {
                error = "The AAC decoder buffer could not be released.";
                return false;
            }
        }

        reachedEnd = (streamFlags & MF_SOURCE_READERF_ENDOFSTREAM) != 0;
    }

    if (left.empty())
    {
        error = "The AAC file contains no decodable audio.";
        return false;
    }

    destination.setSize (2, (int) left.size(), false, true, false);
    destination.copyFrom (0, 0, left.data(), (int) left.size());
    destination.copyFrom (1, 0, right.data(), (int) right.size());
    decodedSampleRate = (double) sampleRate;
    error.clear();
    return true;
}
#endif

int opusStreamRead (void* source, unsigned char* destination, int numBytes)
{
    return static_cast<juce::FileInputStream*> (source)->read (destination, numBytes);
}

int opusStreamSeek (void* source, opus_int64 offset, int origin)
{
    auto& stream = *static_cast<juce::FileInputStream*> (source);
    juce::int64 base = 0;

    switch (origin)
    {
        case SEEK_SET: base = 0; break;
        case SEEK_CUR: base = stream.getPosition(); break;
        case SEEK_END: base = stream.getTotalLength(); break;
        default: return -1;
    }

    const auto length = stream.getTotalLength();
    if (base < 0 || (offset > 0 && base > std::numeric_limits<juce::int64>::max() - offset)
        || (offset < 0 && base < std::numeric_limits<juce::int64>::min() - offset))
        return -1;

    const auto destinationPosition = base + static_cast<juce::int64> (offset);
    if (destinationPosition < 0 || destinationPosition > length)
        return -1;

    return stream.setPosition (destinationPosition) ? 0 : -1;
}

opus_int64 opusStreamTell (void* source)
{
    return static_cast<opus_int64> (static_cast<juce::FileInputStream*> (source)->getPosition());
}

int opusStreamClose (void*)
{
    // The FileInputStream is owned by the caller and outlives op_free().
    return 0;
}

bool decodeOggOpusFile (const juce::File& file,
                        juce::AudioBuffer<float>& destination,
                        juce::String& error)
{
    juce::FileInputStream input (file);
    if (! input.openedOk())
    {
        error = "The Ogg Opus file could not be opened.";
        return false;
    }

    static const OpusFileCallbacks callbacks {
        opusStreamRead, opusStreamSeek, opusStreamTell, opusStreamClose
    };

    int openError = 0;
    auto* rawReader = op_open_callbacks (&input, &callbacks, nullptr, 0, &openError);
    if (rawReader == nullptr)
    {
        error = "The Ogg Opus file could not be opened or decoded.";
        return false;
    }

    std::unique_ptr<OggOpusFile, decltype (&op_free)> reader (rawReader, &op_free);
    const opus_int64 totalFrames = op_pcm_total (reader.get(), -1);
    constexpr opus_int64 opusSampleRate = 48000;
    constexpr opus_int64 maximumFrames = opusSampleRate * 180;

    if (totalFrames <= 0)
    {
        error = "The Ogg Opus file contains no decodable audio.";
        return false;
    }

    if (totalFrames > maximumFrames || totalFrames > std::numeric_limits<int>::max())
    {
        error = "Samples longer than three minutes are not supported yet.";
        return false;
    }

    destination.setSize (2, static_cast<int> (totalFrames), false, true, false);

    // op_read_float_stereo returns interleaved stereo floats and a frame count.
    std::array<float, 8192> interleaved {};
    const int frameCapacity = static_cast<int> (interleaved.size() / 2);
    juce::int64 framesWritten = 0;

    while (framesWritten < totalFrames)
    {
        const int framesRead = op_read_float_stereo (reader.get(), interleaved.data(),
                                                     static_cast<int> (interleaved.size()));
        if (framesRead <= 0)
        {
            destination.setSize (0, 0);
            error = "The Ogg Opus file ended unexpectedly or contains a decoding error.";
            return false;
        }

        const int framesToCopy = juce::jmin (framesRead,
            static_cast<int> (totalFrames - framesWritten));
        for (int frame = 0; frame < framesToCopy; ++frame)
        {
            const auto sourceIndex = static_cast<size_t> (frame) * 2;
            const int destinationIndex = static_cast<int> (framesWritten) + frame;
            destination.setSample (0, destinationIndex, interleaved[sourceIndex]);
            destination.setSample (1, destinationIndex, interleaved[sourceIndex + 1]);
        }

        framesWritten += framesToCopy;
        if (framesRead > frameCapacity)
        {
            destination.setSize (0, 0);
            error = "The Ogg Opus decoder returned an invalid frame count.";
            return false;
        }
    }

    error.clear();
    return true;
}
} // namespace

struct LayeredSampleEngine::AudioBlockEpochGuard
{
    explicit AudioBlockEpochGuard (LayeredSampleEngine& e) noexcept
        : engine (e),
          epoch (e.startedAudioBlocks.fetch_add (1, std::memory_order_seq_cst) + 1)
    {
    }

    ~AudioBlockEpochGuard() noexcept
    {
        engine.completedAudioBlocks.store (epoch, std::memory_order_seq_cst);
    }

    LayeredSampleEngine& engine;
    uint64_t epoch;
};

LayeredSampleEngine::LayeredSampleEngine()
{
    formatManager.registerBasicFormats();

    for (int i = 0; i < kNumLayers; ++i)
    {
        currentSamples[(size_t) i].store (nullptr, std::memory_order_relaxed);
        clearRequests[(size_t) i].store (false, std::memory_order_relaxed);
        previewRequests[(size_t) i].store (false, std::memory_order_relaxed);
        lastHighPassHz[(size_t) i] = 20.0f;
        lastLowPassHz[(size_t) i] = 20000.0f;
        layerHighPassActive[(size_t) i] = false;
        layerLowPassActive[(size_t) i] = false;
        layerWasAudible[(size_t) i] = true;
    }
}

LayeredSampleEngine::~LayeredSampleEngine()
{
    for (auto& layerVoices : voices)
        for (auto& voice : layerVoices)
            resetVoice (voice);

    const juce::ScopedLock lock (sampleStateLock);
    for (int i = 0; i < kNumLayers; ++i)
        currentSamples[(size_t) i].store (nullptr, std::memory_order_seq_cst);
    for (auto& layerRetired : retiredSamples)
        layerRetired.clear();
    for (auto& active : activeSamples)
        active.reset();
}

void LayeredSampleEngine::assignVoiceSample (Voice& voice, SampleData* nextSample) noexcept
{
    auto* previousSample = voice.sample;
    if (previousSample == nextSample)
        return;

    if (nextSample != nullptr)
        nextSample->activeVoices.fetch_add (1, std::memory_order_acq_rel);

    voice.sample = nextSample;

    if (previousSample != nullptr)
        previousSample->activeVoices.fetch_sub (1, std::memory_order_acq_rel);
}

void LayeredSampleEngine::resetVoice (Voice& voice) noexcept
{
    voice.active = false;
    voice.inRelease = false;
    voice.delayRemaining = 0;
    voice.travel = 0.0;
    voice.ageSamples = 0;
    voice.releaseStartLevel = 1.0f;
    assignVoiceSample (voice, nullptr);
}

void LayeredSampleEngine::publishVoiceTailState (int layer, int voiceIndex,
                                                 bool active, bool inRelease,
                                                 double remainingSeconds,
                                                 double releaseRemainingSeconds) noexcept
{
    auto& state = voiceTailStates[(size_t) layer][(size_t) voiceIndex];
    state.inRelease.store (inRelease, std::memory_order_relaxed);
    state.remainingSeconds.store (remainingSeconds, std::memory_order_relaxed);
    state.releaseRemainingSeconds.store (releaseRemainingSeconds, std::memory_order_relaxed);
    state.active.store (active, std::memory_order_release);
}

void LayeredSampleEngine::reclaimRetiredSamplesLocked()
{
    const uint64_t completed = completedAudioBlocks.load (std::memory_order_acquire);

    for (auto& layerRetired : retiredSamples)
    {
        for (size_t i = 0; i < layerRetired.size();)
        {
            const auto& candidate = layerRetired[i];
            if (candidate != nullptr
                && candidate->activeVoices.load (std::memory_order_acquire) <= 0
                && completed >= candidate->retiredAfterStartedBlock)
            {
                layerRetired[i] = std::move (layerRetired.back());
                layerRetired.pop_back();
            }
            else
            {
                ++i;
            }
        }
    }
}

void LayeredSampleEngine::collectRetiredSamples()
{
    const juce::ScopedLock lock (sampleStateLock);
    reclaimRetiredSamplesLocked();
}

int LayeredSampleEngine::getRetiredSampleCount (int layer)
{
    const juce::ScopedLock lock (sampleStateLock);
    reclaimRetiredSamplesLocked();
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return 0;
    return (int) retiredSamples[(size_t) layer].size();
}

void LayeredSampleEngine::prepareToPlay (double sampleRate, int maximumBlockSize)
{
    const double sr = juce::jmax (1.0, sampleRate);
    currentSampleRate.store (sr, std::memory_order_release);

    const int maxDelay = juce::jmax (1, juce::roundToInt (sr * kMaximumPreRollMilliseconds * 0.001));
    maximumDelaySamples.store (maxDelay, std::memory_order_release);
    preRollSamples.store (juce::jlimit (0, maxDelay,
                                        juce::roundToInt (sr * currentPreRollMs.load (std::memory_order_acquire) * 0.001)),
                          std::memory_order_release);
    refractorySamples = juce::jmax (1, juce::roundToInt (sr * 0.025));
    refractoryRemaining = 0;
    previousInputLevel = 0.0f;

    const auto delaySize = (size_t) (maxDelay + 1);
    delayLeft.assign (delaySize, 0.0f);
    delayRight.assign (delaySize, 0.0f);
    delayWritePosition = 0;

    const int safeBlockSize = juce::jmax (1, maximumBlockSize);
    const float defaultLpCutoff = (float) juce::jmin (20000.0, sr * 0.45);

    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        juce::dsp::ProcessSpec filterSpec { sr, (juce::uint32) safeBlockSize, 2 };
        layerHighPass[(size_t) layer].prepare (filterSpec);
        layerHighPass[(size_t) layer].setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        layerHighPass[(size_t) layer].setCutoffFrequency (20.0f);
        layerHighPass[(size_t) layer].reset();

        layerLowPass[(size_t) layer].prepare (filterSpec);
        layerLowPass[(size_t) layer].setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        layerLowPass[(size_t) layer].setCutoffFrequency (defaultLpCutoff);
        layerLowPass[(size_t) layer].reset();

        lastHighPassHz[(size_t) layer] = 20.0f;
        lastLowPassHz[(size_t) layer] = defaultLpCutoff;
        layerHighPassActive[(size_t) layer] = false;
        layerLowPassActive[(size_t) layer] = false;
        layerWasAudible[(size_t) layer] = true;
    }

    for (auto& buffer : layerBuffers)
    {
        buffer.setSize (2, safeBlockSize, false, true, false);
        buffer.clear();
    }

    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        for (int v = 0; v < kMaxVoicesPerLayer; ++v)
        {
            resetVoice (voices[(size_t) layer][(size_t) v]);
            publishVoiceTailState (layer, v, false, false, 0.0, 0.0);
        }
    }
    nextVoiceToSteal.fill (0);
    for (auto& request : clearRequests)
        request.store (false, std::memory_order_relaxed);
    for (auto& request : previewRequests)
        request.store (false, std::memory_order_relaxed);
    triggerRequested.store (false, std::memory_order_relaxed);
    tailLengthSeconds.store (0.0, std::memory_order_release);
}

void LayeredSampleEngine::setTriggerMode (int mode, float newThreshold) noexcept
{
    triggerMode.store (juce::jlimit (0, 2, mode), std::memory_order_release);
    threshold.store (juce::jlimit (0.001f, 1.0f, newThreshold), std::memory_order_release);
}

void LayeredSampleEngine::setPreRollMilliseconds (float milliseconds) noexcept
{
    const double clampedMs = (double) juce::jlimit (0.0f, (float) kMaximumPreRollMilliseconds, milliseconds);
    currentPreRollMs.store (clampedMs, std::memory_order_release);
    const int maxDelay = maximumDelaySamples.load (std::memory_order_acquire);
    const double sr = currentSampleRate.load (std::memory_order_acquire);
    preRollSamples.store (juce::jlimit (0, maxDelay, juce::roundToInt (sr * clampedMs * 0.001)),
                          std::memory_order_release);
}

bool LayeredSampleEngine::loadSampleFromFile (int layer, const juce::File& file, juce::String& error)
{
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
    {
        error = "Invalid layer number.";
        return false;
    }

    if (! file.existsAsFile())
    {
        error = "The selected sample file does not exist.";
        return false;
    }

    auto data = std::make_unique<SampleData>();
    data->displayName = file.getFileNameWithoutExtension();

    if (file.getFileExtension().equalsIgnoreCase (".opus"))
    {
        if (! decodeOggOpusFile (file, data->audio, error))
            return false;

        // Opus is decoded to the format standard 48 kHz PCM output.
        data->sourceSampleRate = 48000.0;
    }
    else
    {
        const auto extension = file.getFileExtension();
        bool decodedByPlatform = false;

#if WAVELENS_ENABLE_MEDIA_FOUNDATION
        if (extension.equalsIgnoreCase (".m4a") || extension.equalsIgnoreCase (".aac")
            || extension.equalsIgnoreCase (".mp4") || extension.equalsIgnoreCase (".3gp"))
        {
            if (! decodeMediaFoundationAacFile (file, data->audio, data->sourceSampleRate, error))
                return false;
            decodedByPlatform = true;
        }
#endif

        if (! decodedByPlatform)
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
            if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
            {
                error = "No decoder could read this audio file.";
                return false;
            }

            // Keep memory use bounded while allowing real multi-second samples.
            const auto maximumSamples = (juce::int64) (reader->sampleRate * 180.0);
            if (reader->lengthInSamples > maximumSamples)
            {
                error = "Samples longer than three minutes are not supported yet.";
                return false;
            }

            const int decodedSamples = (int) reader->lengthInSamples;
            data->audio.setSize (2, decodedSamples, false, true, false);
            data->sourceSampleRate = reader->sampleRate;

            bool readOk = false;
            if (reader->numChannels == 1)
            {
                juce::AudioBuffer<float> mono (1, decodedSamples);
                readOk = reader->read (&mono, 0, decodedSamples, 0, true, false);
                if (readOk)
                {
                    data->audio.copyFrom (0, 0, mono, 0, 0, decodedSamples);
                    data->audio.copyFrom (1, 0, mono, 0, 0, decodedSamples);
                }
            }
            else
            {
                readOk = reader->read (&data->audio, 0, decodedSamples, 0, true, true);
            }

            if (! readOk)
            {
                error = "The audio file could not be decoded.";
                return false;
            }
        }
    }

    const int sampleCount = data->audio.getNumSamples();
    if (sampleCount <= 0 || data->sourceSampleRate <= 0.0)
    {
        error = "The audio file decoded to an empty sample.";
        return false;
    }

    data->preview.durationMs = (double) sampleCount * 1000.0 / data->sourceSampleRate;
    data->preview.sourceSampleRate = data->sourceSampleRate;
    data->preview.sourceSamples = sampleCount;
    data->preview.loaded = true;
    for (int point = 0; point < kPreviewPoints; ++point)
    {
        const int first = juce::jlimit (0, sampleCount - 1, (int) ((juce::int64) point * sampleCount / kPreviewPoints));
        const int last = juce::jlimit (first + 1, sampleCount,
                                       juce::jmax (first + 1, (int) ((juce::int64) (point + 1) * sampleCount / kPreviewPoints)));
        float minimum = 1.0f, maximum = -1.0f;
        float minimumL = 1.0f, maximumL = -1.0f;
        float minimumR = 1.0f, maximumR = -1.0f;
        for (int sample = first; sample < last; ++sample)
        {
            const float valueL = data->audio.getSample (0, sample);
            const float valueR = data->audio.getSample (1, sample);
            minimumL = juce::jmin (minimumL, valueL);
            maximumL = juce::jmax (maximumL, valueL);
            minimumR = juce::jmin (minimumR, valueR);
            maximumR = juce::jmax (maximumR, valueR);
            minimum = juce::jmin (minimum, juce::jmin (valueL, valueR));
            maximum = juce::jmax (maximum, juce::jmax (valueL, valueR));
        }
        data->preview.minimum[(size_t) point] = minimum;
        data->preview.maximum[(size_t) point] = maximum;
        data->preview.minimumL[(size_t) point] = minimumL;
        data->preview.maximumL[(size_t) point] = maximumL;
        data->preview.minimumR[(size_t) point] = minimumR;
        data->preview.maximumR[(size_t) point] = maximumR;
    }

    computePreviewSpectrum (*data);

    auto* raw = data.get();
    {
        const juce::ScopedLock lock (sampleStateLock);
        auto oldSample = std::move (activeSamples[(size_t) layer]);
        activeSamples[(size_t) layer] = std::move (data);
        sampleNames[(size_t) layer] = raw->displayName;
        // Publish new pointer BEFORE sampling startedAudioBlocks so any active block either sees newRaw
        // or will increment activeVoices on oldSample before completing its current epoch.
        currentSamples[(size_t) layer].store (raw, std::memory_order_seq_cst);

        if (oldSample != nullptr)
        {
            oldSample->retiredAfterStartedBlock = startedAudioBlocks.load (std::memory_order_seq_cst);
            retiredSamples[(size_t) layer].push_back (std::move (oldSample));
        }

        reclaimRetiredSamplesLocked();
    }

    error.clear();
    return true;
}
void LayeredSampleEngine::clearSample (int layer)
{
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return;

    const juce::ScopedLock lock (sampleStateLock);
    currentSamples[(size_t) layer].store (nullptr, std::memory_order_seq_cst);
    clearRequests[(size_t) layer].store (true, std::memory_order_release);
    sampleNames[(size_t) layer].clear();

    if (activeSamples[(size_t) layer] != nullptr)
    {
        activeSamples[(size_t) layer]->retiredAfterStartedBlock = startedAudioBlocks.load (std::memory_order_seq_cst);
        retiredSamples[(size_t) layer].push_back (std::move (activeSamples[(size_t) layer]));
    }
    reclaimRetiredSamplesLocked();
}

juce::String LayeredSampleEngine::getSampleName (int layer) const
{
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return {};
    const juce::ScopedLock lock (sampleStateLock);
    return sampleNames[(size_t) layer];
}

LayeredSampleEngine::WaveformPreview LayeredSampleEngine::getWaveformPreview (int layer) const noexcept
{
    WaveformPreview preview;
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return preview;

    const juce::ScopedLock lock (sampleStateLock);
    if (auto* sample = currentSamples[(size_t) layer].load (std::memory_order_acquire))
        return sample->preview;

    return preview;
}

void LayeredSampleEngine::requestPreview (int layer) noexcept
{
    if (juce::isPositiveAndBelow (layer, kNumLayers))
        previewRequests[(size_t) layer].store (true, std::memory_order_release);
}

void LayeredSampleEngine::requestTrigger() noexcept
{
    triggerRequested.store (true, std::memory_order_release);
}

int LayeredSampleEngine::getLoadedMask() const noexcept
{
    int mask = 0;
    for (int i = 0; i < kNumLayers; ++i)
        if (currentSamples[(size_t) i].load (std::memory_order_acquire) != nullptr)
            mask |= (1 << i);

    return mask;
}

void LayeredSampleEngine::setLayerParameters (int layer, const LayerParameters& p) noexcept
{
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return;

    auto& target = parameters[(size_t) layer];
    const double sr = currentSampleRate.load (std::memory_order_acquire);
    const float maxLp = (float) juce::jmax (1000.0, sr * 0.45);

    target.gain = juce::jlimit (0.0f, 2.0f, p.gain);
    target.pan = juce::jlimit (-1.0f, 1.0f, p.pan);
    target.width = juce::jlimit (0.0f, 2.0f, p.width);
    target.pitchSemitones = juce::jlimit (-24.0f, 24.0f, p.pitchSemitones);
    target.detuneCents = juce::jlimit (-100.0f, 100.0f, p.detuneCents);
    target.delayShiftMs = juce::jlimit (-100.0f, 100.0f, p.delayShiftMs);
    target.highPassHz = juce::jlimit (20.0f, 1000.0f, p.highPassHz);
    target.lowPassHz = juce::jlimit (1000.0f, maxLp, p.lowPassHz);
    target.highPassHz = juce::jmin (target.highPassHz, target.lowPassHz * 0.8f);
    target.lowPassHz = juce::jmax (target.lowPassHz, target.highPassHz * 1.25f);

    const bool hpActive = target.highPassHz > 20.5f;
    const bool lpActive = p.lowPassHz < 19990.0f;

    if (hpActive != layerHighPassActive[(size_t) layer])
    {
        layerHighPass[(size_t) layer].reset();
        layerHighPassActive[(size_t) layer] = hpActive;
    }
    if (hpActive && std::abs (target.highPassHz - lastHighPassHz[(size_t) layer]) > 1.0e-3f)
    {
        layerHighPass[(size_t) layer].setCutoffFrequency (target.highPassHz);
        lastHighPassHz[(size_t) layer] = target.highPassHz;
    }

    if (lpActive != layerLowPassActive[(size_t) layer])
    {
        layerLowPass[(size_t) layer].reset();
        layerLowPassActive[(size_t) layer] = lpActive;
    }
    if (lpActive && std::abs (target.lowPassHz - lastLowPassHz[(size_t) layer]) > 1.0e-3f)
    {
        layerLowPass[(size_t) layer].setCutoffFrequency (juce::jmin (target.lowPassHz, maxLp));
        lastLowPassHz[(size_t) layer] = target.lowPassHz;
    }

    target.attackMs = juce::jlimit (0.1f, 2000.0f, p.attackMs);
    target.holdMs = juce::jlimit (0.0f, 2000.0f, p.holdMs);
    target.decayMs = juce::jlimit (0.1f, 5000.0f, p.decayMs);
    target.sustain = juce::jlimit (0.0f, 1.0f, p.sustain);
    target.releaseMs = juce::jlimit (0.1f, 10000.0f, p.releaseMs);
    target.attackCurve = juce::jlimit (0, 7, p.attackCurve);
    target.decayCurve = juce::jlimit (0, 7, p.decayCurve);
    target.releaseCurve = juce::jlimit (0, 7, p.releaseCurve);
    target.sustainCurve = juce::jlimit (0, 3, p.sustainCurve);
    target.attackTension = juce::jlimit (-1.0f, 1.0f, p.attackTension);
    target.decayTension = juce::jlimit (-1.0f, 1.0f, p.decayTension);
    target.releaseTension = juce::jlimit (-1.0f, 1.0f, p.releaseTension);
    target.envEnabled = p.envEnabled;
    target.muted = p.muted;
    target.solo = p.solo;
    target.reverse = p.reverse;
    target.invertPolarity = p.invertPolarity;
    target.insertRouting = p.insertRouting;
    target.pogo = juce::jlimit (-1.0f, 1.0f, p.pogo);
    target.trimStart = juce::jlimit (0.0f, 0.99f, p.trimStart);
    target.trimEnd = juce::jlimit (target.trimStart + 0.005f, 1.0f, p.trimEnd);
    target.loopStart = juce::jlimit (0.0f, 0.98f, p.loopStart);
    target.loopEnd = juce::jlimit (target.loopStart + 0.001f, 1.0f, p.loopEnd);
    target.voices = juce::jlimit (1, kMaxVoicesPerLayer, p.voices);
    target.fadeInMs = juce::jlimit (0.0f, 2000.0f, p.fadeInMs);
    target.fadeOutMs = juce::jlimit (0.0f, 5000.0f, p.fadeOutMs);
}

bool LayeredSampleEngine::isLoopActive (const LayerParameters& p) noexcept
{
    // The loop region must sit strictly inside the trimmed playback range and
    // span a usable width; the default loop (whole sample) simply plays once.
    return p.loopEnd < p.trimEnd - 5.0e-4f
        && p.loopEnd - p.loopStart > 5.0e-4f;
}

int LayeredSampleEngine::activeVoiceCount (int layer) const noexcept
{
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return kVoicesPerLayer;
    return juce::jlimit (1, kMaxVoicesPerLayer, parameters[(size_t) layer].voices);
}

bool LayeredSampleEngine::isLayerAudible (int layer) const noexcept
{
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return false;

    const auto& p = parameters[(size_t) layer];
    if (p.muted)
        return false;

    bool anySolo = false;
    for (int i = 0; i < kNumLayers; ++i)
    {
        if (parameters[(size_t) i].solo)
        {
            anySolo = true;
            break;
        }
    }

    return ! anySolo || p.solo;
}

void LayeredSampleEngine::triggerAllLayers() noexcept
{
    triggerCount.fetch_add (1, std::memory_order_relaxed);
    for (int i = 0; i < kNumLayers; ++i)
        startLayer (i);
}

void LayeredSampleEngine::startLayer (int layer, bool ignoreTimingShift) noexcept
{
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return;

    auto* sample = currentSamples[(size_t) layer].load (std::memory_order_acquire);
    if (sample == nullptr)
        return;

    if (! ignoreTimingShift && ! isLayerAudible (layer))
        return;
    if (ignore_timingShift && parameters[(size_t) layer].muted)
        return;

    auto& layerVoices = voices[(size_t) layer];
    const int voiceCount = activeVoiceCount (layer);

    int selectedVoice = -1;
    for (int offset = 0; offset < voiceCount; ++offset)
    {
        const int candidate = (nextVoiceToSteal[(size_t) layer] + offset) % voiceCount;
        if (! layerVoices[(size_t) candidate].active)
        {
            selectedVoice = candidate;
            break;
        }
    }

    if (selectedVoice < 0)
    {
        // Prefer stealing the oldest voice deterministically.
        int bestAge = -1;
        selectedVoice = nextVoiceToSteal[(size_t) layer];
        for (int offset = 0; offset < voiceCount; ++offset)
        {
            const int candidate = (nextVoiceToSteal[(size_t) layer] + offset) % voiceCount;
            if (layerVoices[(size_t) candidate].ageSamples > bestAge)
            {
                bestAge = layerVoices[(size_t) candidate].ageSamples;
                selectedVoice = candidate;
            }
        }
    }

    nextVoiceToSteal[(size_t) layer] = (selectedVoice + 1) % voiceCount;

    auto& voice = layerVoices[(size_t) selectedVoice];
    assignVoiceSample (voice, sample);
    voice.travel = 0.0;

    const int maxDelay = maximumDelaySamples.load (std::memory_order_acquire);
    const int preRoll = preRollSamples.load (std::memory_order_acquire);
    const double sr = currentSampleRate.load (std::memory_order_acquire);
    const int baseDelay = (layer < kPreLayers)
        ? juce::jmax (0, maxDelay - preRoll)
        : maxDelay;
    const int shiftSamples = juce::roundToInt (parameters[(size_t) layer].delayShiftMs * (float) sr * 0.001f);

    voice.delayRemaining = ignoreTimingShift
        ? 0
        : juce::jlimit (0, maxDelay * 2, baseDelay + shiftSamples);
    voice.ageSamples = 0;
    voice.releaseStartLevel = 1.0f;
    voice.inRelease = false;
    voice.active = true;
}

float LayeredSampleEngine::applyPowerTension (float u, float tension) noexcept
{
    const float t = juce::jlimit (0.0f, 1.0f, u);
    const float ten = juce::jlimit (-1.0f, 1.0f, tension);
    if (std::abs (ten) < 1.0e-4f)
        return t;
    const float expVal = std::pow (2.0f, std::abs (ten) * 3.0f);
    return ten >= 0.0f ? (1.0f - std::pow (1.0f - t, expVal)) : std::pow (t, expVal);
}

float LayeredSampleEngine::flSegmentLevel (float progress, float y0, float y1, int mode, float tension) noexcept
{
    const float t = juce::jlimit (0.0f, 1.0f, progress);
    const float ten = juce::jlimit (-1.0f, 1.0f, tension);
    const int m = juce::jlimit (0, 7, mode);
    const float dirTen = (y1 >= y0) ? ten : -ten;

    float frac = t;
    switch (m)
    {
        case 0: // Hold
            frac = t >= 1.0f ? 1.0f : 0.0f;
            break;
        case 1: // Smooth
        {
            const float s = applyPowerTension (t, dirTen);
            frac = s * s * (3.0f - 2.0f * s);
            break;
        }
        case 2: // Single curve
            frac = applyPowerTension (t, dirTen);
            break;
        case 3: // Half sine
        {
            const float hs = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            frac = applyPowerTension (hs, dirTen);
            break;
        }
        case 4: // Stairs
        {
            const float steps = juce::jmax (2.0f, std::round (2.0f + (ten + 1.0f) * 6.0f));
            frac = t >= 1.0f ? 1.0f : std::floor (t * steps) / steps;
            break;
        }
        case 5: // Smooth stairs
        {
            const float steps = juce::jmax (2.0f, std::round (2.0f + (ten + 1.0f) * 6.0f));
            if (t >= 1.0f)
            {
                frac = 1.0f;
            }
            else
            {
                const float scaled = t * steps;
                const float idx = std::floor (scaled);
                const float f = scaled - idx;
                const float smoothF = f * f * (3.0f - 2.0f * f);
                frac = (idx + smoothF) / steps;
            }
            break;
        }
        case 6: // Pulse
        {
            const float cycles = juce::jmax (1.0f, std::round (1.0f + (ten + 1.0f) * 5.0f));
            if (t >= 1.0f)
            {
                frac = 1.0f;
            }
            else
            {
                const float phase = std::fmod (t * cycles, 1.0f);
                frac = phase < 0.5f ? 0.0f : 1.0f;
            }
            break;
        }
        case 7: // Wave
        {
            const float cycles = juce::jmax (1.0f, std::round (1.0f + (ten + 1.0f) * 5.0f));
            frac = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * (2.0f * cycles + 1.0f) * t));
            break;
        }
        default:
            frac = applyPowerTension (t, dirTen);
            break;
    }

    return y0 + (y1 - y0) * frac;
}

LayeredSampleEngine::EnvelopeSchedule LayeredSampleEngine::computeEnvelopeSchedule (const LayerParameters& p,
                                                                                      float totalDurationMs) noexcept
{
    const float dur = juce::jmax (1.0f, totalDurationMs);
    const float a = juce::jmax (0.1f, p.attackMs);
    const float h = juce::jmax (0.0f, p.holdMs);
    const float d = juce::jmax (0.1f, p.decayMs);
    const float r = juce::jmax (0.1f, p.releaseMs);
    const float sum = a + h + d + r;
    const float scale = sum > dur ? (dur / sum) : 1.0f;

    const float effA = a * scale;
    const float effH = h * scale;
    const float effD = d * scale;
    const float effR = r * scale;

    EnvelopeSchedule sched;
    sched.attackEndMs = effA;
    sched.holdEndMs = effA + effH;
    sched.decayEndMs = effA + effH + effD;
    sched.releaseStartMs = juce::jmax (sched.decayEndMs, dur - effR);
    sched.releaseMs = juce::jmax (0.1f, dur - sched.releaseStartMs);
    return sched;
}

float LayeredSampleEngine::envelopeLevelAtMs (const LayerParameters& p,
                                                const EnvelopeSchedule& sched,
                                                float ageMs) noexcept
{
    if (! p.envEnabled)
        return 1.0f;

    const float attSpan = juce::jmax (0.05f, sched.attackEndMs);
    if (ageMs < sched.attackEndMs)
        return flSegmentLevel (ageMs / attSpan, 0.0f, 1.0f, p.attackCurve, p.attackTension);

    if (ageMs < sched.holdEndMs)
        return 1.0f;

    const float decSpan = juce::jmax (0.05f, sched.decayEndMs - sched.holdEndMs);
    if (ageMs < sched.decayEndMs)
        return flSegmentLevel ((ageMs - sched.holdEndMs) / decSpan, 1.0f, p.sustain, p.decayCurve, p.decayTension);

    // Sustain segment: flat by default (Lin). The Log / Exp / S-Crv shapes
    // from the pad design add a gentle slope to half the sustain level across
    // the segment (default 0 keeps the original perfectly flat behaviour).
    if (p.sustainCurve != 0 && ageMs < sched.releaseStartMs)
    {
        const float span = juce::jmax (0.05f, sched.releaseStartMs - sched.decayEndMs);
        const float t = juce::jlimit (0.0f, 1.0f, (ageMs - sched.decayEndMs) / span);
        switch (p.sustainCurve)
        {
            case 1:  return flSegmentLevel (t, p.sustain, p.sustain * 0.5f, 2,  0.8f); // Log
            case 2:  return flSegmentLevel (t, p.sustain, p.sustain * 0.5f, 2, -0.8f); // Exp
            case 3:  return flSegmentLevel (t, p.sustain, p.sustain * 0.5f, 1,  0.0f); // S-Crv
            default: break;
        }
    }

    return p.sustain;
}

float LayeredSampleEngine::evaluateCompleteEnvelopeAtMs (const LayerParameters& p,
                                                         const EnvelopeSchedule& sched,
                                                         float ageMs) noexcept
{
    if (! p.envEnabled)
        return 1.0f;

    if (ageMs <= sched.releaseStartMs)
        return envelopeLevelAtMs (p, sched, ageMs);

    const float releaseStartLevel = envelopeLevelAtMs (p, sched, sched.releaseStartMs);
    const float releaseProgress = juce::jlimit (0.0f, 1.0f,
                                                (ageMs - sched.releaseStartMs) / juce::jmax (0.1f, sched.releaseMs));
    return flSegmentLevel (releaseProgress, releaseStartLevel, 0.0f, p.releaseCurve, p.releaseTension);
}

float LayeredSampleEngine::renderLayerSample (int layer, float& left, float& right) noexcept
{
    left = right = 0.0f;
    if (! juce::isPositiveAndBelow (layer, kNumLayers))
        return 0.0f;

    const auto& p = parameters[(size_t) layer];
    auto& layerVoices = voices[(size_t) layer];
    const bool audible = isLayerAudible (layer);

    const double sr = currentSampleRate.load (std::memory_order_acquire);

    if (! audible)
    {
        for (auto& voice : layerVoices)
            resetVoice (voice);

        if (layerWasAudible[(size_t) layer])
        {
            layerHighPass[(size_t) layer].reset();
            layerLowPass[(size_t) layer].reset();
            layerWasAudible[(size_t) layer] = false;
        }
        return 0.0f;
    }

    layerWasAudible[(size_t) layer] = true;

    const float leftPan = p.pan > 0.0f ? 1.0f - p.pan : 1.0f;
    const float rightPan = p.pan < 0.0f ? 1.0f + p.pan : 1.0f;

    for (auto& voice : layerVoices)
    {
        if (! voice.active || voice.sample == nullptr)
        {
            resetVoice (voice);
            continue;
        }

        if (voice.delayRemaining > 0)
        {
            --voice.delayRemaining;
            continue;
        }

        const auto& audio = voice.sample->audio;
        const int length = audio.getNumSamples();

        if (length <= 0)
        {
            resetVoice (voice);
            continue;
        }

        const int trimStartIdx = (length <= 1) ? 0
            : juce::jlimit (0, length - 2, (int) std::floor ((double) p.trimStart * (double) length));
        const int trimEndIdx = (length <= 1) ? 1
            : juce::jlimit (trimStartIdx + 1, length, (int) std::ceil ((double) p.trimEnd * (double) length));
        const int trimmedLength = trimEndIdx - trimStartIdx;

        bool loopActive = isLoopActive (p);
        int loopStartOff = 0, loopEndOff = 0;
        if (loopActive)
        {
            const int loopStartIdx = juce::jlimit (trimStartIdx, trimEndIdx - 1,
                (int) std::floor ((double) p.loopStart * (double) length));
            const int loopEndIdx = juce::jlimit (loopStartIdx + 1, trimEndIdx,
                (int) std::ceil ((double) p.loopEnd * (double) length));
            loopStartOff = loopStartIdx - trimStartIdx;
            loopEndOff = loopEndIdx - trimStartIdx;
            if (loopEndOff >= trimmedLength || loopEndOff - loopStartOff < 4)
                loopActive = false; // degenerate loop for this sample length
        }

        if (trimmedLength <= 0 || (! loopActive && voice.travel >= (double) trimmedLength))
        {
            resetVoice (voice);
            continue;
        }

        // Reading phase: `travel` advances monotonically (envelope timeline),
        // while the read phase wraps inside the loop region once looping.
        double phase = voice.travel;
        if (loopActive)
        {
            const double loopLen = (double) (loopEndOff - loopStartOff);
            if (! p.reverse)
            {
                if (phase >= (double) loopEndOff)
                    phase = (double) loopStartOff + std::fmod (phase - (double) loopEndOff, loopLen);
            }
            else
            {
                double rev = (double) (trimmedLength - 1) - phase; // descending read offset
                if (rev < (double) loopStartOff)
                {
                    const double deficit = (double) loopStartOff - rev;
                    rev += std::ceil (deficit / loopLen) * loopLen;
                }
                phase = (double) (trimmedLength - 1) - rev;
            }
        }

        const double u = juce::jlimit (0.0, 1.0, voice.travel / (double) trimmedLength);
        const double baseSpeed = (voice.sample->sourceSampleRate / sr)
                               * std::pow (2.0, ((double) p.pitchSemitones
                                                + (double) p.detuneCents * 0.01) / 12.0);
        const double pogoSemitones = (double) p.pogo * 24.0 * std::pow (1.0 - u, 2.5);
        const double speed = baseSpeed * std::pow (2.0, pogoSemitones / 12.0);

        const double rawSamplePos = p.reverse
            ? ((double) (trimEndIdx - 1) - phase)
            : ((double) trimStartIdx + phase);
        const double clampedPos = juce::jlimit ((double) trimStartIdx, (double) (trimEndIdx - 1), rawSamplePos);

        const int index0 = juce::jlimit (trimStartIdx, trimEndIdx - 1, (int) std::floor (clampedPos));
        const int index1 = juce::jmin (trimEndIdx - 1, index0 + 1);
        const float fraction = (float) juce::jlimit (0.0, 1.0, clampedPos - (double) index0);

        const float rawL = audio.getSample (0, index0)
                           + (audio.getSample (0, index1) - audio.getSample (0, index0)) * fraction;
        const float rawR = audio.getSample (1, index0)
                           + (audio.getSample (1, index1) - audio.getSample (1, index0)) * fraction;

        // Mid/side width: 0% collapses to mono, 100% preserves the source,
        // and 200% doubles the side information. The default is transparent.
        const float mid = 0.5f * (rawL + rawR);
        const float side = 0.5f * (rawL - rawR) * p.width;
        const float wideL = mid + side;
        const float wideR = mid - side;

        // Derive envelope timing from base speed so dynamic Pogo bends never warp ADSR schedules.
        const float safeBaseSpeed = (float) juce::jmax (0.0001, baseSpeed);
        const float totalOutputSamples = (float) trimmedLength / safeBaseSpeed;
        const float elapsedSamplesBase = (float) (voice.travel / safeBaseSpeed);
        const float remainingSamplesBase = loopActive
            ? 1.0e9f
            : (float) (((double) trimmedLength - voice.travel) / safeBaseSpeed);
        const float totalDurationMs = (totalOutputSamples / (float) sr) * 1000.0f;
        const float elapsedMs = (elapsedSamplesBase / (float) sr) * 1000.0f;
        const float remainingMs = (remainingSamplesBase / (float) sr) * 1000.0f;

        float envelope = 1.0f;
        if (p.envEnabled)
        {
            const auto sched = computeEnvelopeSchedule (p, totalDurationMs);
            if (loopActive)
            {
                // Looped voices follow the full time-based envelope; once the
                // release has fully decayed the voice is retired below.
                envelope = evaluateCompleteEnvelopeAtMs (p, sched, elapsedMs);
                voice.inRelease = elapsedMs >= sched.releaseStartMs;
            }
            else if (remainingMs <= sched.releaseMs)
            {
                if (! voice.inRelease)
                {
                    voice.releaseStartLevel = envelopeLevelAtMs (p, sched, elapsedMs);
                    voice.inRelease = true;
                }

                const float releaseProgress = juce::jlimit (0.0f, 1.0f, 1.0f - remainingMs / juce::jmax (0.1f, sched.releaseMs));
                envelope = flSegmentLevel (releaseProgress, voice.releaseStartLevel, 0.0f,
                                           p.releaseCurve, p.releaseTension);
            }
            else
            {
                envelope = envelopeLevelAtMs (p, sched, elapsedMs);
            }
        }
        else
        {
            voice.inRelease = false;
        }

        if (loopActive && envelope <= 1.0e-4f)
        {
            // Envelope finished (or zero sustain reached): stop the loop.
            resetVoice (voice);
            continue;
        }

        const float fadeInSamples = p.fadeInMs * 0.001f * (float) sr;
        const float fadeOutSamples = p.fadeOutMs * 0.001f * (float) sr;
        const float fadeInGain = fadeInSamples > 0.5f
            ? juce::jlimit (0.0f, 1.0f, (float) voice.ageSamples / fadeInSamples)
            : 1.0f;
        const float fadeOutGain = fadeOutSamples > 0.5f
            ? juce::jlimit (0.0f, 1.0f, remainingSamplesBase / fadeOutSamples)
            : 1.0f;

        const float gain = p.gain * envelope * fadeInGain * fadeOutGain
                         * (p.invertPolarity ? -1.0f : 1.0f);
        left += wideL * gain * leftPan;
        right += wideR * gain * rightPan;

        voice.travel += speed;
        ++voice.ageSamples;

        if (! loopActive && voice.travel >= (double) trimmedLength)
            resetVoice (voice);
    }

    if (layerHighPassActive[(size_t) layer])
    {
        left = layerHighPass[(size_t) layer].processSample (0, left);
        right = layerHighPass[(size_t) layer].processSample (1, right);
    }

    if (layerLowPassActive[(size_t) layer])
    {
        left = layerLowPass[(size_t) layer].processSample (0, left);
        right = layerLowPass[(size_t) layer].processSample (1, right);
    }

    return (left + right) * 0.5f;
}

double LayeredSampleEngine::computeActiveTailSeconds() noexcept
{
    const double sr = juce::jmax (1.0, currentSampleRate.load (std::memory_order_acquire));
    double maxTailSeconds = 0.0;

    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        const bool audible = isLayerAudible (layer);
        const auto& p = parameters[(size_t) layer];
        const auto& layerVoices = voices[(size_t) layer];

        for (int v = 0; v < kMaxVoicesPerLayer; ++v)
        {
            const auto& voice = layerVoices[(size_t) v];
            if (! audible || ! voice.active || voice.sample == nullptr)
            {
                publishVoiceTailState (layer, v, false, false, 0.0, 0.0);
                continue;
            }

            const int length = voice.sample->audio.getNumSamples();
            if (length <= 0)
            {
                publishVoiceTailState (layer, v, false, false, 0.0, 0.0);
                continue;
            }

            const int trimStartIdx = (length <= 1) ? 0
                : juce::jlimit (0, length - 2, (int) std::floor ((double) p.trimStart * (double) length));
            const int trimEndIdx = (length <= 1) ? 1
                : juce::jlimit (trimStartIdx + 1, length, (int) std::ceil ((double) p.trimEnd * (double) length));
            const int trimmedLength = trimEndIdx - trimStartIdx;

            bool loopActive = isLoopActive (p);
            if (loopActive)
            {
                const int loopStartIdx = juce::jlimit (trimStartIdx, trimEndIdx - 1,
                    (int) std::floor ((double) p.loopStart * (double) length));
                const int loopEndIdx = juce::jlimit (loopStartIdx + 1, trimEndIdx,
                    (int) std::ceil ((double) p.loopEnd * (double) length));
                const int loopSpan = (loopEndIdx - trimStartIdx) - (loopStartIdx - trimStartIdx);
                if (loopEndIdx - trimStartIdx >= trimmedLength || loopSpan < 4)
                    loopActive = false;
            }

            if (trimmedLength <= 0 || (! loopActive && voice.travel >= (double) trimmedLength)
                || ! loopActive)
            {
                publishVoiceTailState (layer, v, false, false, 0.0, 0.0);
                continue;
            }

            const double baseSpeed = (voice.sample->sourceSampleRate / sr)
                                   * std::pow (2.0, ((double) p.pitchSemitones
                                                    + (double) p.detuneCents * 0.01) / 12.0);
            const double safeBaseSpeed = juce::jmax (0.0001, baseSpeed);
            const double u0 = juce::jlimit (0.0, 1.0, voice.travel / (double) trimmedLength);
            const double delaySeconds = (double) juce::jmax (0, voice.delayRemaining) / sr;

            if (loopActive)
            {
                // Looping voices end with the time-based envelope, or loop on
                // until stolen when no envelope is enabled (bounded metadata).
                double remainingSeconds = kLoopingVoiceTailSeconds;
                double releaseRemainingSeconds = 0.0;
                bool inRelease = false;
                if (p.envEnabled)
                {
                    const float totalDurationMs = (float) (((double) trimmedLength / safeBaseSpeed) / sr * 1000.0);
                    const auto sched = computeEnvelopeSchedule (p, totalDurationMs);
                    const double elapsedSeconds = (voice.travel / safeBaseSpeed) / sr;
                    remainingSeconds = juce::jmax (0.0,
                        ((double) sched.releaseStartMs + (double) sched.releaseMs) * 0.001 - elapsedSeconds);
                    inRelease = elapsedSeconds >= (double) sched.releaseStartMs * 0.001;
                    releaseRemainingSeconds = remainingSeconds;
                }

                publishVoiceTailState (layer, v, true, inRelease,
                                       delaySeconds + remainingSeconds,
                                       delaySeconds + releaseRemainingSeconds);
                maxTailSeconds = juce::jmax (maxTailSeconds, delaySeconds + remainingSeconds);
                continue;
            }

            auto integratePogoSamples = [&] (double uStart, double uEnd) noexcept -> double
            {
                if (uEnd <= uStart)
                    return 0.0;

                if (std::abs (p.pogo) < 1.0e-4f)
                    return ((uEnd - uStart) * (double) trimmedLength) / safeBaseSpeed;

                constexpr int kQuadSteps = 4;
                const double du = (uEnd - uStart) / (double) kQuadSteps;
                double invSpeedSum = 0.0;
                for (int step = 0; step < kQuadSteps; ++step)
                {
                    const double uMid = uStart + ((double) step + 0.5) * du;
                    const double pogoSt = (double) p.pogo * 24.0 * std::pow (1.0 - uMid, 2.5);
                    invSpeedSum += 1.0 / juce::jmax (0.0001, safeBaseSpeed * std::pow (2.0, pogoSt / 12.0));
                }
                return (double) trimmedLength * du * invSpeedSum;
            };

            const double playSamplesRemaining = integratePogoSamples (u0, 1.0);
            const double remainingSeconds = delaySeconds + playSamplesRemaining / sr;

            double releaseRemainingSeconds = 0.0;
            bool inRelease = p.envEnabled && voice.inRelease;
            if (p.envEnabled)
            {
                const float totalDurationMs = (float) (((double) trimmedLength / safeBaseSpeed) / sr * 1000.0);
                const auto sched = computeEnvelopeSchedule (p, totalDurationMs);
                const double schedRelNorm = juce::jlimit (0.0, 1.0,
                                                          ((double) sched.releaseMs * 0.001 * sr * safeBaseSpeed)
                                                          / (double) trimmedLength);
                const double uRelStart = juce::jmax (u0, 1.0 - schedRelNorm);
                if (u0 >= 1.0 - schedRelNorm)
                    inRelease = true;

                releaseRemainingSeconds = inRelease
                    ? (playSamplesRemaining / sr)
                    : (integratePogoSamples (uRelStart, 1.0) / sr);
            }

            publishVoiceTailState (layer, v, true, inRelease, remainingSeconds, releaseRemainingSeconds);
            maxTailSeconds = juce::jmax (maxTailSeconds, remainingSeconds);
        }
    }

    return maxTailSeconds;
}

double LayeredSampleEngine::getTailLengthSeconds() const noexcept
{
    return tailLengthSeconds.load (std::memory_order_acquire);
}

LayeredSampleEngine::VoiceTailSnapshot LayeredSampleEngine::getVoiceTailSnapshot (int layer, int voiceIndex) const noexcept
{
    VoiceTailSnapshot snapshot;
    if (! juce::isPositiveAndBelow (layer, kNumLayers)
        || ! juce::isPositiveAndBelow (voiceIndex, kMaxVoicesPerLayer))
        return snapshot;

    const auto& state = voiceTailStates[(size_t) layer][(size_t) voiceIndex];
    snapshot.active = state.active.load (std::memory_order_acquire);
    if (! snapshot.active)
        return snapshot;

    snapshot.inRelease = state.inRelease.load (std::memory_order_relaxed);
    snapshot.remainingSeconds = state.remainingSeconds.load (std::memory_order_relaxed);
    snapshot.releaseRemainingSeconds = state.releaseRemainingSeconds.load (std::memory_order_relaxed);
    return snapshot;
}

void LayeredSampleEngine::processBypassed() noexcept
{
    const AudioBlockEpochGuard epochGuard (*this);

    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        for (int v = 0; v < kMaxVoicesPerLayer; ++v)
        {
            resetVoice (voices[(size_t) layer][(size_t) v]);
            publishVoiceTailState (layer, v, false, false, 0.0, 0.0);
        }
        nextVoiceToSteal[(size_t) layer] = 0;
        layerHighPass[(size_t) layer].reset();
        layerLowPass[(size_t) layer].reset();
    }

    previousInputLevel = 0.0f;
    refractoryRemaining = 0;
    tailLengthSeconds.store (0.0, std::memory_order_release);
}

void LayeredSampleEngine::processBlock (const juce::AudioBuffer<float>& triggerInput,
                                        juce::AudioBuffer<float>& masterOutput,
                                        const std::array<juce::AudioBuffer<float>*, kNumLayers>& layerOutputs,
                                        const juce::MidiBuffer& midi,
                                        bool manualTrigger) noexcept
{
    const AudioBlockEpochGuard epochGuard (*this);

    const int numSamples = juce::jmin (triggerInput.getNumSamples(), masterOutput.getNumSamples());
    const int inputChannels = triggerInput.getNumChannels();
    const int outputChannels = masterOutput.getNumChannels();

    if (numSamples <= 0 || inputChannels <= 0 || outputChannels <= 0
        || delayLeft.empty() || delayRight.empty())
    {
        tailLengthSeconds.store (computeActiveTailSeconds(), std::memory_order_release);
        return;
    }

    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        if (clearRequests[(size_t) layer].exchange (false, std::memory_order_acq_rel))
        {
            for (auto& voice : voices[(size_t) layer])
                resetVoice (voice);
            nextVoiceToSteal[(size_t) layer] = 0;
        }
        if (previewRequests[(size_t) layer].exchange (false, std::memory_order_acq_rel))
            startLayer (layer, true);
    }

    for (auto& buffer : layerBuffers)
    {
        if (numSamples > buffer.getNumSamples())
        {
            tailLengthSeconds.store (computeActiveTailSeconds(), std::memory_order_release);
            return;
        }

        buffer.clear (0, numSamples);
    }

    masterOutput.clear (0, numSamples);
    for (auto* bus : layerOutputs)
        if (bus != nullptr)
            bus->clear (0, numSamples);

    const bool pendingManualTrigger = triggerRequested.exchange (false, std::memory_order_acq_rel) || manualTrigger;

    juce::MidiBuffer::Iterator midiIterator (midi);
    juce::MidiMessage midiMessage;
    int midiPosition = 0;
    bool hasMidiEvent = midiIterator.getNextEvent (midiMessage, midiPosition);

    const int trigMode = triggerMode.load (std::memory_order_acquire);
    const float trigThreshold = threshold.load (std::memory_order_acquire);
    const bool audioEnabled = trigMode == 0 || trigMode == 2;
    const bool midiEnabled = trigMode == 1 || trigMode == 2;
    const int maxDelay = maximumDelaySamples.load (std::memory_order_acquire);

    for (int sample = 0; sample < numSamples; ++sample)
    {
        bool externalTriggeredThisSample = false;

        if (pendingManualTrigger && sample == 0)
        {
            triggerAllLayers();
            externalTriggeredThisSample = true;
        }

        while (hasMidiEvent && midiPosition <= sample)
        {
            if (midiEnabled && midiMessage.isNoteOn() && ! externalTriggeredThisSample)
            {
                triggerAllLayers();
                externalTriggeredThisSample = true;
            }

            hasMidiEvent = midiIterator.getNextEvent (midiMessage, midiPosition);
        }

        const float inputL = triggerInput.getSample (0, sample);
        const float inputR = inputChannels > 1 ? triggerInput.getSample (1, sample) : inputL;
        const float inputLevel = juce::jmax (std::abs (inputL), std::abs (inputR));

        if (audioEnabled && ! externalTriggeredThisSample && refractoryRemaining <= 0
            && inputLevel >= trigThreshold && previousInputLevel < trigThreshold)
        {
            triggerAllLayers();
            refractoryRemaining = refractorySamples;
        }

        previousInputLevel = inputLevel;
        if (refractoryRemaining > 0)
            --refractoryRemaining;

        delayLeft[(size_t) delayWritePosition] = inputL;
        delayRight[(size_t) delayWritePosition] = inputR;
        const int readPosition = (delayWritePosition + (int) delayLeft.size() - maxDelay)
                                 % (int) delayLeft.size();
        const float dryL = delayLeft[(size_t) readPosition];
        const float dryR = delayRight[(size_t) readPosition];
        delayWritePosition = (delayWritePosition + 1) % (int) delayLeft.size();

        float masterL = dryL;
        float masterR = dryR;

        for (int layer = 0; layer < kNumLayers; ++layer)
        {
            float layerL = 0.0f, layerR = 0.0f;
            renderLayerSample (layer, layerL, layerR);

            layerBuffers[(size_t) layer].setSample (0, sample, layerL);
            layerBuffers[(size_t) layer].setSample (1, sample, layerR);

            if (auto* bus = layerOutputs[(size_t) layer])
            {
                if (bus->getNumChannels() > 0)
                    bus->setSample (0, sample, layerL);
                if (bus->getNumChannels() > 1)
                    bus->setSample (1, sample, layerR);
            }

            // Mixer / Insert routing: insert layers feed only their dedicated
            // output bus and are excluded from the summed Master output.
            if (! parameters[(size_t) layer].insertRouting)
            {
                masterL += layerL;
                masterR += layerR;
            }
        }

        if (outputChannels > 1)
        {
            masterOutput.setSample (0, sample, masterL);
            masterOutput.setSample (1, sample, masterR);
        }
        else
            masterOutput.setSample (0, sample, 0.5f * (masterL + masterR));
    }

    tailLengthSeconds.store (computeActiveTailSeconds(), std::memory_order_release);
}

const juce::AudioBuffer<float>& LayeredSampleEngine::getLayerBuffer (int layer) const noexcept
{
    jassert (juce::isPositiveAndBelow (layer, kNumLayers));
    return layerBuffers[(size_t) juce::jlimit (0, kNumLayers - 1, layer)];
}

void LayeredSampleEngine::computePreviewSpectrum (SampleData& data)
{
    // Static per-sample spectrum: Hann-windowed FFT frames, maximum magnitude
    // per log-spaced bin (20 Hz .. 20 kHz), matching the live monitor scaling.
    // A small self-contained radix-2 FFT keeps this free of juce_dsp so the
    // standalone engine test build (JUCE shim) compiles it unchanged.
    constexpr int fftOrder = 12;
    constexpr int fftSize = 1 << fftOrder;

    const int sampleCount = data.audio.getNumSamples();
    const double sampleRate = data.sourceSampleRate > 0.0 ? data.sourceSampleRate : 44100.0;
    if (sampleCount < fftSize)
        return; // too short for a meaningful spectrum; keep the -120 dB floor

    std::array<float, fftSize> window {};
    double windowSum = 0.0;
    for (int n = 0; n < fftSize; ++n)
    {
        window[(size_t) n] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) n
                                                    / (float) (fftSize - 1));
        windowSum += window[(size_t) n];
    }
    const float scale = 2.0f / (float) juce::jmax (windowSum, 1.0);

    std::array<float, kPreviewSpectrumBins> bestL {}, bestR {};
    bestL.fill (-1.0e9f);
    bestR.fill (-1.0e9f);

    const int frameCount = juce::jmin ((sampleCount - fftSize) / (fftSize / 2) + 1, 512);
    std::vector<float> re (fftSize), im (fftSize);

    for (int frame = 0; frame < frameCount; ++frame)
    {
        const int start = (int) (((juce::int64) frame * (sampleCount - fftSize)) / juce::jmax (1, frameCount - 1));
        for (int channel = 0; channel < 2; ++channel)
        {
            for (int n = 0; n < fftSize; ++n)
            {
                re[(size_t) n] = data.audio.getSample (channel, start + n) * window[(size_t) n];
                im[(size_t) n] = 0.0f;
            }

            // In-place iterative radix-2 FFT (bit-reverse + butterfly stages).
            for (int i = 1, j = 0; i < fftSize; ++i)
            {
                int bit = fftSize >> 1;
                for (; (j & bit) != 0; bit >>= 1)
                    j ^= bit;
                j ^= bit;
                if (i < j)
                {
                    std::swap (re[(size_t) i], re[(size_t) j]);
                    std::swap (im[(size_t) i], im[(size_t) j]);
                }
            }

            for (int len = 2; len <= fftSize; len <<= 1)
            {
                const float ang = -juce::MathConstants<float>::twoPi / (float) len;
                const float wRe = std::cos (ang), wIm = std::sin (ang);
                const int half = len >> 1;
                for (int i = 0; i < fftSize; i += len)
                {
                    float cRe = 1.0f, cIm = 0.0f;
                    for (int k = 0; k < half; ++k)
                    {
                        const float uRe = re[(size_t) (i + k)], uIm = im[(size_t) (i + k)];
                        const float vRe = re[(size_t) (i + k + half)] * cRe - im[(size_t) (i + k + half)] * cIm;
                        const float vIm = re[(size_t) (i + k + half)] * cIm + im[(size_t) (i + k + half)] * cRe;
                        re[(size_t) (i + k)] = uRe + vRe;
                        im[(size_t) (i + k)] = uIm + vIm;
                        re[(size_t) (i + k + half)] = uRe - vRe;
                        im[(size_t) (i + k + half)] = uIm - vIm;
                        const float nextRe = cRe * wRe - cIm * wIm;
                        cIm = cRe * wIm + cIm * wRe;
                        cRe = nextRe;
                    }
                }
            }

            auto& best = channel == 0 ? bestL : bestR;
            for (int k = 1; k < fftSize / 2; ++k)
            {
                const double freq = (double) k * sampleRate / (double) fftSize;
                if (freq < 20.0 || freq > 20000.0)
                    continue;
                const int bin = (int) std::lround ((double) (kPreviewSpectrumBins - 1)
                                                    * std::log (freq / 20.0) / std::log (1000.0));
                if (juce::isPositiveAndBelow (bin, kPreviewSpectrumBins))
                {
                    const float magnitude = std::sqrt (re[(size_t) k] * re[(size_t) k]
                                                       + im[(size_t) k] * im[(size_t) k]) * scale;
                    best[(size_t) bin] = juce::jmax (best[(size_t) bin], magnitude);
                }
            }
        }
    }

    for (int b = 0; b < kPreviewSpectrumBins; ++b)
    {
        const float l = bestL[(size_t) b], r = bestR[(size_t) b];
        data.preview.spectrumDbL[(size_t) b] = l > 1.0e-6f ? juce::jmax (-120.0f, 20.0f * std::log10 (l)) : -120.0f;
        data.preview.spectrumDbR[(size_t) b] = r > 1.0e-6f ? juce::jmax (-120.0f, 20.0f * std::log10 (r)) : -120.0f;
    }
}
