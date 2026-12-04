#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
const int   kRepeats[]  = { 2, 4, 8 };
const float kPerBeat[]  = { 1.0f, 2.0f, 3.0f, 4.0f };   // 1/4, 1/8, 1/8T, 1/16
const double kCaptureSeconds = 15.0;

struct Factory { const char* name; std::vector<std::pair<const char*, float>> values; };

// Valeurs réelles (non normalisées). Tout paramètre absent reprend sa valeur par défaut.
const Factory kFactory[] = {
    { "Classique", {} },
    { "Montée 8 fois",  { { "repeats", 2.0f }, { "rate", 3.0f }, { "fadeMode", 1.0f }, { "fade", 0.9f } } },
    { "Ping-pong",      { { "repeats", 1.0f }, { "rate", 1.0f }, { "fadeMode", 0.0f }, { "pan", 1.0f } } },
    { "Téléphone",      { { "repeats", 1.0f }, { "rate", 3.0f }, { "phone", 1.0f }, { "fadeMode", 0.0f }, { "pan", 0.3f } } },
    { "Rêve",           { { "repeats", 1.0f }, { "rate", 1.0f }, { "chorus", 1.0f }, { "backverb", 1.0f }, { "fade", 0.5f } } },
    { "Écho sortant",   { { "repeats", 2.0f }, { "rate", 1.0f }, { "fadeMode", 2.0f }, { "fade", 0.8f }, { "pan", 0.6f } } },
};
const int kNumFactory = (int) (sizeof (kFactory) / sizeof (kFactory[0]));
}

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout BafouilleProcessor::createLayout()
{
    using P = AudioParameterFloat; using B = AudioParameterBool; using C = AudioParameterChoice;
    AudioProcessorValueTreeState::ParameterLayout l;

    l.add (std::make_unique<C> (ParameterID { "repeats", 1 }, "Repetitions", StringArray { "2", "4", "8" }, 1));
    l.add (std::make_unique<C> (ParameterID { "rate", 1 }, "Debit", StringArray { "1/4", "1/8", "1/8T", "1/16" }, 3));
    l.add (std::make_unique<C> (ParameterID { "fadeMode", 1 }, "Fondu", StringArray { "Aucun", "Entree", "Sortie" }, 1));
    l.add (std::make_unique<P> (ParameterID { "fade", 1 }, "Force du fondu", NormalisableRange<float> (0.0f, 1.0f), 0.6f));
    l.add (std::make_unique<P> (ParameterID { "pan", 1 }, "Panoramique", NormalisableRange<float> (0.0f, 1.0f), 0.5f));
    l.add (std::make_unique<B> (ParameterID { "phone", 1 }, "Telephone", false));
    l.add (std::make_unique<B> (ParameterID { "chorus", 1 }, "Chorus", false));
    l.add (std::make_unique<P> (ParameterID { "chorusAmt", 1 }, "Quantite de chorus", NormalisableRange<float> (0.0f, 1.0f), 0.5f));
    l.add (std::make_unique<B> (ParameterID { "backverb", 1 }, "Backverb", false));
    l.add (std::make_unique<P> (ParameterID { "backverbAmt", 1 }, "Niveau du backverb", NormalisableRange<float> (0.0f, 1.0f), 0.6f));
    l.add (std::make_unique<P> (ParameterID { "gain", 1 }, "Gain", NormalisableRange<float> (-24.0f, 12.0f), 0.0f));
    l.add (std::make_unique<B> (ParameterID { "normalize", 1 }, "Normaliser", true));
    return l;
}

BafouilleProcessor::BafouilleProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      Thread ("Bafouille render"),
      apvts (*this, nullptr, "BAFOUILLE", createLayout())
{
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            apvts.addParameterListener (wp->paramID, this);

    captureBuffer.setSize (2, (int) (kCaptureSeconds * 48000.0));
    startThread();
}

BafouilleProcessor::~BafouilleProcessor()
{
    stopThread (4000);
}

bool BafouilleProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo()) && out == layouts.getMainInputChannelSet();
}

void BafouilleProcessor::prepareToPlay (double sampleRate, int)
{
    capState = idle;
    capLen = 0;
    currentRate = sampleRate;
    captureBuffer.setSize (2, (int) (kCaptureSeconds * sampleRate), false, true, false);
}

//==============================================================================
void BafouilleProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), chs = buffer.getNumChannels();
    if (n == 0 || chs == 0) return;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                if (*bpm > 20.0 && *bpm < 400.0)
                    hostBpm = *bpm;

    // --- Capture de l'entrée : démarre au premier son --------------------------
    int st = capState.load();
    if (st == armed || st == recording)
    {
        const float* l = buffer.getReadPointer (0);
        const float* r = chs > 1 ? buffer.getReadPointer (1) : l;
        int start = 0;

        if (st == armed)
        {
            start = -1;
            for (int i = 0; i < n; ++i)
                if (std::abs (l[i]) > 0.003f || std::abs (r[i]) > 0.003f) { start = i; break; }

            if (start >= 0)
            {
                capLen = 0;
                int expected = armed;
                st = capState.compare_exchange_strong (expected, recording) ? (int) recording : expected;
            }
        }

        if (st == recording && start >= 0)
        {
            const int len = capLen.load();
            const int todo = jmin (captureBuffer.getNumSamples() - len, n - start);
            if (todo > 0)
            {
                captureBuffer.copyFrom (0, len, l + start, todo);
                captureBuffer.copyFrom (1, len, r + start, todo);
                capLen = len + todo;
            }
            if (len + todo >= captureBuffer.getNumSamples())
            {
                int expected = recording;
                capState.compare_exchange_strong (expected, done);
            }
        }
    }

    // --- Écoute du rendu (ajoutée au signal direct) ----------------------------
    int pp = previewPos.load();
    if (pp >= 0)
    {
        SpinLock::ScopedTryLockType lock (previewLock);
        const auto& pb = previewDry.load() ? previewSource : preview;
        if (lock.isLocked() && pb.getNumChannels() == 2)
        {
            const int todo = jmin (n, pb.getNumSamples() - pp);
            if (todo > 0)
                for (int ch = 0; ch < chs; ++ch)
                    buffer.addFrom (ch, 0, pb, jmin (ch, 1), pp, todo, chs == 1 ? 0.5f : 1.0f);
            if (chs == 1 && todo > 0)
                buffer.addFrom (0, 0, pb, 1, pp, todo, 0.5f);

            // « Avec battue » : un clic sur chaque temps, plus aigu sur le premier de la mesure.
            if (withBeat.load() && todo > 0 && previewRate > 0.0)
            {
                const double beatS = previewRate * 60.0 / previewBpm, len = 0.025 * previewRate;
                for (int i = 0; i < todo; ++i)
                {
                    const double t = (double) (pp + i), ph = std::fmod (t, beatS);
                    if (ph >= len) continue;
                    const bool down = ((int64) (t / beatS + 0.5) % 4) == 0;
                    const double f = down ? 1800.0 : 1200.0;
                    const float s = (float) (0.3 * std::exp (-ph / (0.006 * previewRate)) * std::sin (2.0 * MathConstants<double>::pi * f * ph / previewRate));
                    for (int ch = 0; ch < chs; ++ch) buffer.getWritePointer (ch)[i] += s;
                }
            }

            const int next = pp + jmax (0, todo);
            previewPos.compare_exchange_strong (pp, next >= pb.getNumSamples() ? -1 : next);
        }
    }
}

//==============================================================================
void BafouilleProcessor::armCapture()
{
    previewPos = -1;
    capLen = 0;
    capState = armed;
}

void BafouilleProcessor::stopCapture()
{
    int expected = recording;
    if (! capState.compare_exchange_strong (expected, done))
        capState = idle;
}

double BafouilleProcessor::getCaptureSeconds() const
{
    return capLen.load() / jmax (1.0, currentRate.load());
}

void BafouilleProcessor::finishCaptureIfDone()
{
    if (capState.load() != done) return;

    const int len = jmin (capLen.load(), captureBuffer.getNumSamples());
    bafouille::Stereo s;
    if (len > 0)
    {
        s.l.assign (captureBuffer.getReadPointer (0), captureBuffer.getReadPointer (0) + len);
        s.r.assign (captureBuffer.getReadPointer (1), captureBuffer.getReadPointer (1) + len);
    }
    capState = idle;
    if (len > 256)
        setSource (std::move (s), currentRate.load(), "Capture");
}

void BafouilleProcessor::setSource (bafouille::Stereo s, double rate, const String& name)
{
    auto w = bafouille::findWords (s, rate);
    {
        const ScopedLock sl (sourceLock);
        source = std::move (s);
        sourceRate = rate;
        sourceName = name;
        words = std::move (w);
        if (! words.empty()) { selA = words[0].first; selB = words[0].second; }
        else                 { selA = 0; selB = (int) jmin<size_t> (source.size(), (size_t) (2.0 * rate)); }
    }
    ++sourceVersion;
    renderFlag = true;
}

String BafouilleProcessor::getSourceName() const    { const ScopedLock sl (sourceLock); return sourceName; }
double BafouilleProcessor::getSourceSeconds() const { const ScopedLock sl (sourceLock); return (double) source.size() / jmax (1.0, sourceRate); }

void BafouilleProcessor::getSourceDisplay (AudioBuffer<float>& dest, double& rate) const
{
    const ScopedLock sl (sourceLock);
    const int n = (int) source.size();
    dest.setSize (2, n);
    if (n > 0)
    {
        dest.copyFrom (0, 0, source.l.data(), n);
        dest.copyFrom (1, 0, source.r.data(), n);
    }
    rate = sourceRate;
}

std::vector<std::pair<int, int>> BafouilleProcessor::getWords() const { const ScopedLock sl (sourceLock); return words; }

void BafouilleProcessor::getSelection (int& a, int& b) const { const ScopedLock sl (sourceLock); a = selA; b = selB; }

void BafouilleProcessor::setSelection (int a, int b)
{
    {
        const ScopedLock sl (sourceLock);
        const int n = (int) source.size();
        a = jlimit (0, n, a); b = jlimit (0, n, b);
        if (b - a < (int) (0.03 * sourceRate)) return;
        selA = a; selB = b;
    }
    ++sourceVersion;
    renderFlag = true;
}

String BafouilleProcessor::loadFile (const File& file)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        return fr ("Format audio non reconnu : ") + file.getFileName();

    const int toRead = (int) jmin<int64> (reader->lengthInSamples, (int64) (reader->sampleRate * 60.0));
    AudioBuffer<float> buf (2, toRead);
    reader->read (&buf, 0, toRead, 0, true, true);
    if (reader->numChannels == 1) buf.copyFrom (1, 0, buf, 0, 0, toRead);

    int first = 0;
    for (; first < toRead; ++first)
        if (std::abs (buf.getSample (0, first)) > 0.003f || std::abs (buf.getSample (1, first)) > 0.003f) break;
    if (first >= toRead - 256)
        return fr ("Ce fichier est silencieux.");

    const int keep = jmin (toRead - first, (int) (reader->sampleRate * kCaptureSeconds));
    bafouille::Stereo s;
    s.l.assign (buf.getReadPointer (0) + first, buf.getReadPointer (0) + first + keep);
    s.r.assign (buf.getReadPointer (1) + first, buf.getReadPointer (1) + first + keep);
    setSource (std::move (s), reader->sampleRate, file.getFileNameWithoutExtension());
    return {};
}

//==============================================================================
bafouille::Params BafouilleProcessor::snapshotParams (double rate, double bpm) const
{
    bafouille::Params p;
    p.sampleRate  = rate;
    p.bpm         = bpm;
    p.repeats     = kRepeats[jlimit (0, 2, (int) raw ("repeats"))];
    p.perBeat     = kPerBeat[jlimit (0, 3, (int) raw ("rate"))];
    p.fadeMode    = jlimit (0, 2, (int) raw ("fadeMode"));
    p.fade        = raw ("fade");
    p.pan         = raw ("pan");
    p.phone       = raw ("phone") > 0.5f;
    p.chorus      = raw ("chorus") > 0.5f;
    p.chorusAmt   = raw ("chorusAmt");
    p.backverb    = raw ("backverb") > 0.5f;
    p.backverbAmt = raw ("backverbAmt");
    p.gainDb      = raw ("gain");
    p.normalize   = raw ("normalize") > 0.5f;
    return p;
}

void BafouilleProcessor::run()
{
    double lastBpm = 0.0;

    while (! threadShouldExit())
    {
        wait (40);
        const double bpm = hostBpm.load();
        bool need = renderFlag.exchange (false);
        if (std::abs (bpm - lastBpm) > 0.005) need = true;      // tout dépend du tempo
        if (! need) continue;
        lastBpm = bpm;

        bafouille::Stereo word;
        double rate;
        int a, b;
        {
            const ScopedLock sl (sourceLock);
            a = selA; b = selB; rate = sourceRate;
            if (b - a < 32 || b > (int) source.size()) continue;
            word.l.assign (source.l.begin() + a, source.l.begin() + b);
            word.r.assign (source.r.begin() + a, source.r.begin() + b);
        }

        const auto p = snapshotParams (rate, bpm);
        rendering = true;
        auto res = bafouille::render (word, 0, (int) word.size(), p);
        rendering = false;
        if (res.out.size() == 0) continue;

        const int n = (int) res.out.size();
        AudioBuffer<float> wet (2, n);
        wet.copyFrom (0, 0, res.out.l.data(), n);
        wet.copyFrom (1, 0, res.out.r.data(), n);

        // « Avant » : le passage original, de la même durée, à partir du début du mot.
        AudioBuffer<float> dry (2, n);
        dry.clear();
        {
            const ScopedLock sl (sourceLock);
            const int avail = jmax (0, jmin (n, (int) source.size() - a));
            if (avail > 0)
            {
                dry.copyFrom (0, 0, source.l.data() + a, avail);
                dry.copyFrom (1, 0, source.r.data() + a, avail);
            }
        }
        const int fade = jmin (n / 4, (int) (0.02 * rate));
        if (fade > 0) { dry.applyGainRamp (n - fade, fade, 1.0f, 0.0f); wet.applyGainRamp (n - fade, fade, 1.0f, 0.0f); }

        AudioBuffer<float> wetCopy (wet);
        {
            const ScopedLock sl (resultLock);
            resultBuf = std::move (wetCopy);
            stutterLen = res.stutterLen;
            stepLen = res.step;
            resultRate = rate;
        }
        {
            const SpinLock::ScopedLockType sl (previewLock);
            std::swap (preview, wet);
            std::swap (previewSource, dry);
            previewRate = rate;
            previewBpm = bpm;
            previewPos = -1;
        }
        ++renderCount;
    }
}

bool BafouilleProcessor::hasRender() const
{
    const ScopedLock sl (resultLock);
    return resultBuf.getNumSamples() > 0;
}

void BafouilleProcessor::getResult (AudioBuffer<float>& dest, int& sLen, int& step, double& rate) const
{
    const ScopedLock sl (resultLock);
    dest.makeCopyOf (resultBuf);
    sLen = stutterLen;
    step = stepLen;
    rate = resultRate;
}

void BafouilleProcessor::togglePreview()
{
    if (previewPos.load() >= 0) { previewPos = -1; return; }
    const SpinLock::ScopedLockType sl (previewLock);
    const auto& pb = previewDry.load() ? previewSource : preview;
    if (pb.getNumSamples() > 0 && std::abs (previewRate - currentRate.load()) < 1.0)
        previewPos = 0;
}

void BafouilleProcessor::setPreviewDry (bool dry)
{
    if (previewDry.exchange (dry) == dry) return;
    if (previewPos.load() >= 0) previewPos = 0;
}

File BafouilleProcessor::getRenderFolder()
{
    return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Bafouille").getChildFile ("Rendus");
}

File BafouilleProcessor::getPresetFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Bafouille").getChildFile ("Presets");
}

File BafouilleProcessor::writeRenderToFile()
{
    AudioBuffer<float> buf; double rate;
    {
        const ScopedLock sl (resultLock);
        buf.makeCopyOf (resultBuf);
        rate = resultRate;
    }
    if (buf.getNumSamples() == 0) return {};

    auto folder = getRenderFolder();
    if (! folder.createDirectory()) folder = File::getSpecialLocation (File::tempDirectory);

    const auto name = File::createLegalFileName (getSourceName()).substring (0, 40);
    const auto file = folder.getChildFile ("Bafouille_" + (name.isEmpty() ? String ("mot") : name) + "_"
                                           + Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S") + ".wav");
    file.deleteFile();

    WavAudioFormat wav;
    if (auto stream = file.createOutputStream())
    {
        if (std::unique_ptr<AudioFormatWriter> writer { wav.createWriterFor (stream.get(), rate, 2, 24, {}, 0) })
        {
            stream.release();
            writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            writer.reset();
            return file;
        }
    }
    return {};
}

//==============================================================================
StringArray BafouilleProcessor::getPresetNames() const
{
    StringArray names;
    for (auto& f : kFactory) names.add (fr (f.name));
    auto files = getPresetFolder().findChildFiles (File::findFiles, false, "*.bafouille");
    files.sort();
    for (auto& f : files)
        names.add (f.getFileNameWithoutExtension());
    return names;
}

void BafouilleProcessor::applyValues (const NamedValueSet& values)
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
        {
            const float v = values.contains (rp->paramID) ? rp->convertTo0to1 ((float) values[rp->paramID]) : rp->getDefaultValue();
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (v);
            rp->endChangeGesture();
        }
}

void BafouilleProcessor::loadPreset (int index)
{
    NamedValueSet values;
    if (index >= 0 && index < kNumFactory)
    {
        for (auto& kv : kFactory[index].values) values.set (kv.first, kv.second);
    }
    else
    {
        auto files = getPresetFolder().findChildFiles (File::findFiles, false, "*.bafouille");
        files.sort();
        const int i = index - kNumFactory;
        if (i < 0 || i >= files.size()) return;
        if (auto xml = parseXML (files[i]))
            for (int a = 0; a < xml->getNumAttributes(); ++a)
                values.set (xml->getAttributeName (a), xml->getAttributeValue (a).getFloatValue());
    }
    applyValues (values);
}

bool BafouilleProcessor::saveUserPreset (const String& name)
{
    const auto legal = File::createLegalFileName (name.trim());
    if (legal.isEmpty() || ! getPresetFolder().createDirectory()) return false;

    XmlElement xml ("BafouillePreset");
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
            xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));
    return xml.writeTo (getPresetFolder().getChildFile (legal + ".bafouille"));
}

//==============================================================================
void BafouilleProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void BafouilleProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
    renderFlag = true;
}

AudioProcessorEditor* BafouilleProcessor::createEditor() { return new BafouilleEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BafouilleProcessor(); }
