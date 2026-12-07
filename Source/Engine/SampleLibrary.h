#pragma once

#include <JuceHeader.h>
#include "Sample.h"

namespace torquise
{
/** Sample folders, background loading/resampling and saving of live
    recordings. Message-thread API; heavy work runs on a worker thread. */
class SampleLibrary
{
public:
    enum Folder { audio1 = 0, audio2, liveRec, numFolders };

    SampleLibrary();
    ~SampleLibrary();

    juce::File getFolder (Folder f) const;
    void setFolder (Folder f, const juce::File& dir);
    juce::Array<juce::File> listFiles (Folder f) const;
    static juce::Array<juce::File> listAudioFiles (const juce::File& dir);

    /** Loads, converts to stereo at the target rate and builds the
        overview on a worker thread; `done` is called on the message thread. */
    void loadAsync (const juce::File& file, double targetSampleRate,
                    std::function<void (std::unique_ptr<Sample>)> done);

    /** Writes a copy of the audio as 24-bit WAV into the LiveREC folder;
        `done` receives the written file on the message thread. */
    void saveRecordingAsync (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::String& baseName,
                             std::function<void (juce::File)> done);

    /** The file a Follow Action leads to, relative to `current`. */
    juce::File followTarget (const juce::File& current, int action, juce::Random&) const;

    juce::AudioFormatManager& getFormats() noexcept { return formats; }

private:
    std::array<juce::File, numFolders> folders;
    juce::AudioFormatManager formats;
    juce::ThreadPool pool { 1 };
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

} // namespace torquise
