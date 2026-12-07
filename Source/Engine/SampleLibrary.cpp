#include "SampleLibrary.h"

namespace torquise
{
namespace
{
    juce::File defaultRoot()
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("TORQUISE");
    }

    juce::ApplicationProperties& settings()
    {
        static std::unique_ptr<juce::ApplicationProperties> props;
        if (props == nullptr)
        {
            props = std::make_unique<juce::ApplicationProperties>();
            juce::PropertiesFile::Options o;
            o.applicationName = "TORQUISE";
            o.filenameSuffix = "settings";
            o.osxLibrarySubFolder = "Application Support";
            o.folderName = "TORQUISE";
            props->setStorageParameters (o);
        }
        return *props;
    }

    const char* folderKey (int f)
    {
        static const char* keys[] = { "folder_audio1", "folder_audio2", "folder_liverec" };
        return keys[f];
    }
}

SampleLibrary::SampleLibrary()
{
    formats.registerBasicFormats();   // WAV, AIFF, FLAC, Ogg, MP3/CoreAudio where available

    const char* defaults[] = { "Audio1", "Audio2", "LiveREC" };
    for (int f = 0; f < numFolders; ++f)
    {
        juce::File dir (settings().getUserSettings()->getValue (folderKey (f), {}));
        if (! dir.isDirectory())
            dir = defaultRoot().getChildFile (defaults[f]);
        dir.createDirectory();
        folders[(size_t) f] = dir;
    }
}

SampleLibrary::~SampleLibrary()
{
    *alive = false;
    pool.removeAllJobs (true, 5000);
}

juce::File SampleLibrary::getFolder (Folder f) const { return folders[(size_t) f]; }

void SampleLibrary::setFolder (Folder f, const juce::File& dir)
{
    if (! dir.isDirectory())
        return;
    folders[(size_t) f] = dir;
    settings().getUserSettings()->setValue (folderKey (f), dir.getFullPathName());
    settings().saveIfNeeded();
}

juce::Array<juce::File> SampleLibrary::listAudioFiles (const juce::File& dir)
{
    auto files = dir.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.caf;*.m4a");
    files.sort();
    return files;
}

juce::Array<juce::File> SampleLibrary::listFiles (Folder f) const
{
    return listAudioFiles (folders[(size_t) f]);
}

juce::File SampleLibrary::followTarget (const juce::File& current, int action, juce::Random& rng) const
{
    const auto files = listAudioFiles (current.getParentDirectory());
    if (files.isEmpty())
        return {};
    const int idx = files.indexOf (current);
    const int n = files.size();
    switch (action)
    {
        case 1: return files[(idx + 1 + n) % n];                       // Next
        case 2: return files[(idx - 1 + n) % n];                       // Prev
        case 3: return files[0];                                       // First
        case 4: return files[rng.nextInt (n)];                         // Random (may repeat)
        case 5:                                                        // Other (never the same)
        {
            if (n == 1) return files[0];
            int k = rng.nextInt (n - 1);
            if (k >= idx) ++k;
            return files[k];
        }
        default: return {};
    }
}

void SampleLibrary::loadAsync (const juce::File& file, double targetRate, std::function<void (std::unique_ptr<Sample>)> done)
{
    auto aliveFlag = alive;
    pool.addJob ([this, file, targetRate, done, aliveFlag]
    {
        std::unique_ptr<Sample> result;
        if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor (file) })
        {
            const int srcLen = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600.0));
            juce::AudioBuffer<float> src ((int) juce::jmax (1u, reader->numChannels), srcLen);
            reader->read (&src, 0, srcLen, 0, true, true);

            auto s = std::make_unique<Sample>();
            s->name = file.getFileNameWithoutExtension();
            s->file = file;

            const double ratio = reader->sampleRate / targetRate;
            const int dstLen = juce::jmax (1, (int) std::floor (srcLen / ratio));
            s->audio.setSize (2, dstLen);
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* in = src.getReadPointer (juce::jmin (ch, src.getNumChannels() - 1));
                if (std::abs (ratio - 1.0) < 1.0e-9)
                    s->audio.copyFrom (ch, 0, in, dstLen);
                else
                {
                    juce::WindowedSincInterpolator interp;   // band-limited sample-rate conversion
                    interp.process (ratio, in, s->audio.getWritePointer (ch), dstLen, srcLen, 0);
                }
            }
            s->buildOverview();
            result = std::move (s);
        }

        auto holder = std::make_shared<std::unique_ptr<Sample>> (std::move (result));
        juce::MessageManager::callAsync ([done, holder, aliveFlag]
        {
            if (*aliveFlag)
                done (std::move (*holder));
        });
    });
}

void SampleLibrary::saveRecordingAsync (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::String& baseName,
                                        std::function<void (juce::File)> done)
{
    auto copy = std::make_shared<juce::AudioBuffer<float>> (audio);
    const auto dir = folders[(size_t) liveRec];
    auto aliveFlag = alive;
    pool.addJob ([copy, sampleRate, baseName, dir, done, aliveFlag]
    {
        auto file = dir.getNonexistentChildFile (baseName, ".wav", false);
        juce::File written;
        if (auto stream = file.createOutputStream())
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (stream.release());
            if (auto* writer = wav.createWriterFor (os.get(), sampleRate, 2, 24, {}, 0))
            {
                os.release();   // writer owns the stream now
                std::unique_ptr<juce::AudioFormatWriter> w (writer);
                w->writeFromAudioSampleBuffer (*copy, 0, copy->getNumSamples());
                written = file;
            }
        }
        juce::MessageManager::callAsync ([done, written, aliveFlag]
        {
            if (*aliveFlag && done)
                done (written);
        });
    });
}

} // namespace torquise
