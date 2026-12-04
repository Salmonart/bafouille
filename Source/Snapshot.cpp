// Banc d'essai Linux : instancie le plugin, lui donne une voix, attend le rendu,
// exerce le fil audio (capture + écoute) et enregistre une image de l'interface.
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { printf ("%s %s\n", ok ? "ok   " : "ECHEC", what); if (! ok) ++fails; };
    auto pump = [] (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto waitRender = [&] (BafouilleProcessor& p, int before)
    {
        for (int i = 0; i < 80 && p.getRenderCount() == before; ++i) pump (100);
        for (int i = 0; i < 4; ++i) pump (50);
    };

    BafouilleProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);

    // Voix de synthèse : 0,5 s de silence puis trois « mots » séparés de 0,3 s.
    auto voice = [] (double t) -> float
    {
        auto w = [&] (double t0, double d, double f) -> float
        {
            if (t < t0 || t > t0 + d) return 0.0f;
            const double u = t - t0;
            float x = 0;
            for (int h = 1; h < 5; ++h) x += (float) (0.25 / h * std::sin (MathConstants<double>::twoPi * f * h * u));
            return x * (float) jmin (1.0, u * 60.0) * (float) jmin (1.0, (d - u) * 60.0);
        };
        return w (0.5, 0.4, 196.0) + w (1.2, 0.5, 262.0) + w (2.0, 0.35, 220.0);
    };
    AudioBuffer<float> block (2, 512); MidiBuffer midi;
    auto feed = [&] (int64 from, int numBlocks, bool signal)
    {
        float maxOut = 0;
        for (int b = 0; b < numBlocks; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float x = signal ? voice ((double) (from + b * 512 + i) / 48000.0) : 0.0f;
                block.setSample (0, i, x); block.setSample (1, i, x);
            }
            proc.processBlock (block, midi);
            maxOut = jmax (maxOut, block.getMagnitude (0, 512));
        }
        return maxOut;
    };

    std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
    check (ed != nullptr && ed->getWidth() == 940, "editeur cree");

    proc.armCapture();
    feed (0, 15, true);                                     // 0,16 s de silence : rien ne démarre
    check (proc.getCaptureState() == BafouilleProcessor::armed, "capture en attente tant qu'il n'y a pas de son");
    feed (15 * 512, 300, true);
    check (proc.getCaptureState() == BafouilleProcessor::recording, "capture declenchee par le son");
    proc.stopCapture();
    pump (300);
    check (proc.getCaptureState() == BafouilleProcessor::idle && proc.getSourceName() == "Capture", "source installee");

    auto words = proc.getWords();
    check (words.size() == 3, "3 mots detectes dans la capture");
    int a = 0, b = 0; proc.getSelection (a, b);
    check (words.size() == 3 && a == words[0].first && b == words[0].second, "premier mot choisi par defaut");

    for (int i = 0; i < 60 && ! proc.hasRender(); ++i) pump (100);
    check (proc.hasRender(), "rendu disponible");
    AudioBuffer<float> res; int sLen = 0, step = 0; double rate = 0;
    proc.getResult (res, sLen, step, rate);
    check (sLen == 24000 && step == 6000 && res.getNumSamples() == 24000, "4 x 1/16 a 120 BPM = 0,5 s");

    // changement de mot : nouveau rendu
    int count = proc.getRenderCount();
    proc.setSelection (words[1].first, words[1].second);
    waitRender (proc, count);
    check (proc.getRenderCount() > count, "nouveau rendu quand on choisit un autre mot");
    proc.getSelection (a, b);
    check (a == words[1].first && b == words[1].second, "selection memorisee");
    proc.setSelection (words[1].first, words[1].first + 100);
    proc.getSelection (a, b);
    check (b == words[1].second, "zone trop courte (< 30 ms) refusee");

    // paramètres
    count = proc.getRenderCount();
    proc.apvts.getParameter ("repeats")->setValueNotifyingHost (1.0f);       // 8 fois
    waitRender (proc, count);
    proc.getResult (res, sLen, step, rate);
    check (sLen == 48000, "8 repetitions = 1 s");

    count = proc.getRenderCount();
    proc.apvts.getParameter ("backverb")->setValueNotifyingHost (1.0f);
    waitRender (proc, count);
    proc.getResult (res, sLen, step, rate);
    check (sLen == 48000 && res.getNumSamples() > sLen && res.getNumSamples() % 24000 == 0, "backverb : la montee finit sur un temps");
    check (res.getMagnitude (0, sLen, res.getNumSamples() - sLen) > 0.05f, "backverb : la montee est audible");

    // écoute : Après puis Avant, avec battue
    proc.togglePreview();
    check (proc.isPreviewing(), "ecoute lancee");
    const float lvl = feed (0, 40, false);
    check (lvl > 0.3f, "l'ecoute sort du son sur une entree muette");
    proc.togglePreview();
    proc.setPreviewDry (true);
    proc.togglePreview();
    const float dryLvl = feed (0, 40, false);
    check (dryLvl > 0.1f, "Avant : la voix originale est audible");
    proc.togglePreview();
    proc.setPreviewDry (false);
    proc.setPreviewBeat (true);
    proc.togglePreview();
    float beatOnly = 0;
    for (int i = 0; i < 4; ++i) beatOnly = jmax (beatOnly, feed ((int64) i * 512, 1, false));
    check (beatOnly > 0.2f, "avec battue : le clic du premier temps est audible");
    proc.togglePreview();
    proc.setPreviewBeat (false);

    // fichier exporté
    const auto f = proc.writeRenderToFile();
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (f));
    check (rd != nullptr && rd->lengthInSamples == res.getNumSamples() && rd->bitsPerSample == 24 && rd->numChannels == 2, "WAV 24 bits ecrit et relisible");
    if (rd != nullptr) printf ("      %s\n", f.getFullPathName().toRawUTF8());
    check (proc.loadFile (f).isEmpty() && proc.getSourceName().startsWith ("Bafouille_"), "chargement d'un fichier audio");

    // préréglages
    check (proc.saveUserPreset ("Essai") && proc.getPresetNames().contains ("Essai"), "prereglage utilisateur enregistre");
    proc.loadPreset (2);
    check ((int) proc.apvts.getRawParameterValue ("rate")->load() == 1 && proc.apvts.getRawParameterValue ("pan")->load() > 0.99f, "prereglage d'usine applique (Ping-pong)");
    proc.loadPreset (4);
    check (proc.apvts.getRawParameterValue ("backverb")->load() > 0.5f && proc.apvts.getRawParameterValue ("chorus")->load() > 0.5f, "prereglage Reve : backverb + chorus");
    BafouilleProcessor::getPresetFolder().getChildFile ("Essai.bafouille").deleteFile();
    MemoryBlock state; proc.getStateInformation (state);
    proc.loadPreset (0);
    proc.setStateInformation (state.getData(), (int) state.getSize());
    check (proc.apvts.getRawParameterValue ("backverb")->load() > 0.5f, "etat du projet sauvegarde / restaure");

    // image : une voix capturée, 2e mot choisi, backverb actif
    {
        proc.armCapture(); feed (0, 320, true); proc.stopCapture(); pump (300);
        auto w2 = proc.getWords();
        int before = proc.getRenderCount();
        proc.loadPreset (0);
        proc.apvts.getParameter ("backverb")->setValueNotifyingHost (1.0f);
        proc.setSelection (w2[1].first, w2[1].second);
        waitRender (proc, before);
    }
    for (int i = 0; i < 20; ++i) pump (100);
    if (argc > 1)
    {
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        File out (argv[1]); out.deleteFile();
        FileOutputStream os (out);
        check (PNGImageFormat().writeImageToStream (img, os), "image de l'interface");
    }
    ed.reset();
    printf (fails ? "ECHECS : %d\n" : "TOUT OK\n", fails);
    return fails;
}
