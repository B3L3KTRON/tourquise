#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include "Sample.h"
#include "Dsp.h"

namespace torquise
{
/** Everything a track needs from the outside world for one audio block. */
struct BlockContext
{
    double sampleRate = 44100.0;
    int numSamples = 0;
    bool running = false;
    double blockStartSteps = 0.0;    // un-swung 1/16 steps
    double stepsPerSample = 0.0;     // 0 while stopped
    double samplesPerStep = 0.0;
    const juce::AudioBuffer<float>* input = nullptr;     // live input
    const juce::AudioBuffer<float>* mixPrev = nullptr;   // last block's mix (resampling)
    const juce::AudioBuffer<float>* bus2Prev = nullptr;
    float autofadeSeconds = 3.0f;
    float recOffsetMs = 0.0f;
};

/** Parameter snapshot for one track, read once per block. */
struct TrackParams
{
    bool run = false, reverse = false, mono = false, lowcut = false, freeze = false;
    int mode = 0;          // 0 Normal, 1 Grain, 2 Drill, 3 Ext In
    int sync = 0;          // 0 Pitch, 1 Stretch
    int block = 0;         // 0 All, 1 1/2, 2 1/4, 3 1/8, 4 1/16, 5 Random
    bool grid = false;
    int bars = 4;
    float tune = 64, window = 64, random = 0, density = 64, bleepy = 0;
    float volume = 100, distort = 0;
    float externalGain = 1.0f;      // XFD and solo, computed by the engine
    bool rec = false, dub = false;
    int recSource = 0;
    float dubFeedback = 115;
};

/** One LOP track: four playback engines (Normal with pitch- or stretch-sync,
    Grain, Drill, Ext In), spectral Freeze, quantised live recording with
    overdub, and the channel strip (mono, high-pass, distortion, volume,
    auto-fade). Real-time safe: all memory is allocated in prepare() or on
    the message thread. */
class LoopTrack
{
public:
    LoopTrack();
    ~LoopTrack();

    void prepare (double sampleRate, int maxBlockSize);

    /** Renders one block into getOutput(). */
    void process (const BlockContext&, const TrackParams&);

    const juce::AudioBuffer<float>& getOutput() const noexcept { return out; }

    // --- message thread ------------------------------------------------------
    SampleSlot& getSlot() noexcept { return slot; }

    /** Prepares a recording buffer of `bars` bars at the current tempo
        (allocation happens here, never on the audio thread). */
    void armRecording (int bars, double samplesPerStep, double sampleRate);

    /** Returns a finished recording (once) so it can be saved to disk. */
    const Sample* takeFinishedRecording() noexcept;
    bool hasArmedBuffer() const noexcept { return armedBuffer.load() != nullptr; }

    void setRegionStart (float normalised) noexcept { regionStart.store (juce::jlimit (0.0f, 1.0f, normalised)); }
    float getRegionStart() const noexcept { return regionStart.load(); }

    /** Completed loop cycles since the last reset (for Follow Actions). */
    int getCyclesCompleted() const noexcept { return cycles.load(); }
    void resetCycles() noexcept { cycles.store (0); }

    // --- UI read-outs ------------------------------------------------------------
    enum RecState { recIdle = 0, recArmed, recRecording, recDubArmed, recDubbing };
    int getRecState() const noexcept           { return recState.load(); }
    float getPlayhead() const noexcept         { return playhead.load(); }   // 0..1 in sample, -1 = none
    float getRecordProgress() const noexcept   { return recProgress.load(); }
    float getInputLevel() const noexcept       { return inLevel.load(); }
    float getOutputLevel() const noexcept      { return outLevel.load(); }
    float getFadeLevel() const noexcept        { return fadeLevel.load(); }
    bool dubbedSinceLastCheck() noexcept       { return dubDirty.exchange (false); }

private:
    struct Grain
    {
        bool active = false;
        double pos = 0.0, rate = 1.0;
        int age = 0, length = 1;
    };

    // engines
    void renderNormal (const Sample&, const TrackParams&, const BlockContext&, int i, float& l, float& r);
    void renderStretch (const Sample&, const TrackParams&, const BlockContext&, int i, float& l, float& r);
    void renderGrain (const Sample&, const TrackParams&, const BlockContext&, int i, float& l, float& r);
    void renderDrill (const Sample&, const TrackParams&, const BlockContext&, int i, float& l, float& r);
    void renderExtIn (const TrackParams&, float& l, float& r);

    double sourcePosition (const Sample&, const TrackParams&, double phase) const noexcept;
    void startDeclick (double fromPos, double fromRate) noexcept;

    // freeze
    void freezeCapture();
    void freezeSynthesiseFrame();

    // recording
    void processRecording (const BlockContext&, const TrackParams&, int i, double steps, float inL, float inR);
    void finishRecording (const BlockContext&);

    double sampleRate = 44100.0;
    juce::AudioBuffer<float> out;
    SampleSlot slot;
    juce::Random rng;

    // loop clock
    double lastCycle = -1.0, lastStep = -1.0;
    double cycleRandomStart = 0.0;
    std::atomic<float> regionStart { 0.0f };
    std::atomic<int> cycles { 0 };

    // declick crossfade (5 ms) for jumps in the read position
    double fadePos = 0.0, fadeRate = 1.0;
    int fadeRemaining = 0, fadeLength = 220;
    double lastReadPos = 0.0, lastReadRate = 1.0;
    int lastBlockMode = -1;
    bool lastReverse = false;

    // stretch / grain / ext-in voices
    std::array<Grain, 4> grains;
    int grainClock = 0;
    int lastGrain = -1;   // most recently started grain (WSOLA reference)

    // drill
    double drillPos = 0.0, drillRate = 1.0;
    int drillRemain = 0, drillGate = 0, drillAge = 0;

    // ext in ring buffer
    juce::AudioBuffer<float> ring;
    int ringWrite = 0;

    // freeze (phase vocoder resynthesis)
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder, hop = fftSize / 4;
    juce::dsp::FFT fft { fftOrder };
    juce::AudioBuffer<float> history;   // last fftSize samples of the dry track
    int historyWrite = 0;
    std::array<std::vector<float>, 2> freezeMag, olaBuffer;
    std::vector<float> fftWork, window;
    int olaRead = 0, hopCounter = 0;
    bool frozen = false;
    float freezeGainCorrection = 1.0f;
    audio::Smoother freezeMix;

    // channel strip
    std::array<audio::Svf, 2> hpf;
    std::array<audio::AdaaTanh, 2> sat;
    audio::Smoother volumeSm, fadeSm, monoSm, hpfSm, driveSm, extSm;

    // recording
    std::atomic<Sample*> armedBuffer { nullptr };
    Sample* recording = nullptr;           // audio thread owned while recording
    std::atomic<Sample*> finished { nullptr };
    int recWrite = 0, recLength = 0, recFade = 0;
    double recCycleSteps = 0.0;
    audio::Smoother dubGain;
    std::atomic<int> recState { recIdle };
    std::atomic<float> recProgress { 0.0f };
    std::atomic<bool> dubDirty { false };
    bool wasRec = false;

    // meters
    std::atomic<float> playhead { -1.0f }, inLevel { 0.0f }, outLevel { 0.0f }, fadeLevel { 0.0f };
};

} // namespace torquise
