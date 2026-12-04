#include "PluginEditor.h"

using namespace juce;

//==============================================================================
BafouilleLook::BafouilleLook()
{
    setColour (ResizableWindow::backgroundColourId, look::bg);
    setColour (Label::textColourId, look::text);
    setColour (TextButton::buttonColourId, look::panel);
    setColour (TextButton::buttonOnColourId, look::accentA);
    setColour (TextButton::textColourOffId, look::text);
    setColour (TextButton::textColourOnId, look::bg);
    setColour (ComboBox::backgroundColourId, look::panel);
    setColour (ComboBox::outlineColourId, look::outline);
    setColour (ComboBox::textColourId, look::text);
    setColour (ComboBox::arrowColourId, look::dim);
    setColour (PopupMenu::backgroundColourId, look::panel);
    setColour (PopupMenu::textColourId, look::text);
    setColour (PopupMenu::highlightedBackgroundColourId, look::accentB.withAlpha (0.35f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (Slider::textBoxTextColourId, look::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, look::accentB.withAlpha (0.4f));
    setColour (TextEditor::backgroundColourId, look::bg);
    setColour (TextEditor::textColourId, look::text);
    setColour (TextEditor::outlineColourId, look::outline);
    setColour (AlertWindow::backgroundColourId, look::panel);
    setColour (AlertWindow::textColourId, look::text);
    setColour (AlertWindow::outlineColourId, look::outline);
}

void BafouilleLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (5.0f);
    const float radius = jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = a0 + pos * (a1 - a0);
    const float alpha = s.isEnabled() ? 1.0f : 0.3f;

    Path track; track.addCentredArc (c.x, c.y, radius, radius, 0.0f, a0, a1, true);
    g.setColour (look::outline.withMultipliedAlpha (alpha));
    g.strokePath (track, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));

    Path value; value.addCentredArc (c.x, c.y, radius, radius, 0.0f, a0, angle, true);
    g.setGradientFill (ColourGradient (look::accentB.withMultipliedAlpha (alpha), c.x - radius, c.y,
                                       look::accentA.withMultipliedAlpha (alpha), c.x + radius, c.y, false));
    g.strokePath (value, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (look::panel.brighter (0.08f));
    g.fillEllipse (Rectangle<float> (radius * 1.45f, radius * 1.45f).withCentre (c));
    const Point<float> tip (c.x + std::sin (angle) * radius * 0.52f, c.y - std::cos (angle) * radius * 0.52f);
    g.setColour (look::text.withMultipliedAlpha (alpha));
    g.fillEllipse (Rectangle<float> (4.5f, 4.5f).withCentre (tip));
}

void BafouilleLook::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto fill = b.getToggleState() ? look::accentA : look::panel;
    if (down) fill = fill.brighter (0.15f); else if (highlighted) fill = fill.brighter (0.07f);
    g.setColour (fill.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (b.getToggleState() ? look::accentA : look::outline);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

//==============================================================================
void WaveView::refresh()
{
    if (kind == sourceView)
    {
        proc.getSourceDisplay (data, rate);
        words = proc.getWords();
        proc.getSelection (selA, selB);
    }
    else
        proc.getResult (data, stutterLen, step, rate);
    rebuildPeaks();
    repaint();
}

void WaveView::rebuildPeaks()
{
    const int w = getWidth() - 2, n = data.getNumSamples();
    peaks.clear();
    if (w <= 0 || n <= 0 || data.getNumChannels() < 2) return;
    peaks.resize ((size_t) w);
    for (int px = 0; px < w; ++px)
    {
        const int a = (int) ((int64) px * n / w), b = jmax (a + 1, (int) ((int64) (px + 1) * n / w));
        peaks[(size_t) px] = jmax (data.getMagnitude (0, a, jmin (b, n) - a), data.getMagnitude (1, a, jmin (b, n) - a));
    }
}

int WaveView::xToSample (int x) const
{
    const int n = data.getNumSamples(), w = jmax (1, getWidth() - 2);
    return (int) jlimit<int64> (0, n, (int64) (x - 1) * n / w);
}

float WaveView::sampleToX (int s) const
{
    const int n = jmax (1, data.getNumSamples());
    return 1.0f + (float) (getWidth() - 2) * (float) s / (float) n;
}

void WaveView::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (look::panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (look::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

    if (peaks.empty())
    {
        g.setColour (look::dim);
        g.setFont (15.0f);
        g.drawFittedText (kind == sourceView
                            ? fr ("Cliquez sur « Capturer » puis chantez ou lancez la lecture de la voix,\nou déposez ici un fichier audio (WAV, AIFF, FLAC, MP3, OGG).")
                            : fr ("Le bégaiement apparaîtra ici."),
                          getLocalBounds().reduced (20), Justification::centred, 3);
        return;
    }

    const int w = (int) peaks.size(), n = data.getNumSamples();
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 18.0f;

    if (kind == sourceView)
    {
        for (auto& wd : words)
        {
            g.setColour (look::accentA.withAlpha (0.08f));
            g.fillRect (Rectangle<float> (sampleToX (wd.first), 4.0f, sampleToX (wd.second) - sampleToX (wd.first), r.getHeight() - 8.0f));
        }
        const float sx0 = sampleToX (selA), sx1 = sampleToX (selB);
        g.setColour (look::accentA.withAlpha (0.22f));
        g.fillRect (Rectangle<float> (sx0, 2.0f, sx1 - sx0, r.getHeight() - 4.0f));

        for (int px = 0; px < w; ++px)
        {
            const float x = 1.0f + (float) px;
            const bool inSel = x >= sx0 && x <= sx1;
            g.setColour (inSel ? look::accentA : look::dim.withAlpha (0.7f));
            const float hgt = jmax (0.6f, std::sqrt (jmin (1.0f, peaks[(size_t) px])) * half);
            g.fillRect (x, mid - hgt, 1.0f, hgt * 2.0f);
        }
        g.setColour (look::accentA);
        g.fillRect (sx0, 2.0f, 2.0f, r.getHeight() - 4.0f);
        g.fillRect (sx1 - 2.0f, 2.0f, 2.0f, r.getHeight() - 4.0f);

        if (rubber)
        {
            g.setColour (Colours::white.withAlpha (0.18f));
            const int x0 = jmin (dragFromX, dragToX), x1 = jmax (dragFromX, dragToX);
            g.fillRect (Rectangle<float> ((float) x0, 2.0f, (float) (x1 - x0), r.getHeight() - 4.0f));
        }

        g.setColour (look::dim);
        g.setFont (12.0f);
        g.drawText (fr ("Cliquez sur un mot pour le choisir, ou tracez une zone"), getLocalBounds().reduced (10, 4), Justification::topLeft);
        g.setColour (look::accentA);
        g.drawText (fr ("mot choisi : ") + String ((double) (selB - selA) / rate, 2) + " s", getLocalBounds().reduced (10, 4), Justification::bottomLeft);
    }
    else
    {
        const float sx = sampleToX (stutterLen);
        // grille : un trait par répétition
        if (step > 0)
            for (int s = step; s < stutterLen; s += step)
            {
                g.setColour (look::outline.brighter (0.2f));
                g.drawVerticalLine ((int) sampleToX (s), 18.0f, r.getBottom() - 6.0f);
            }

        g.setGradientFill (ColourGradient (look::accentA, 0.0f, 0.0f, look::accentB, sx, 0.0f, false));
        for (int px = 0; px < w; ++px)
        {
            const float x = 1.0f + (float) px;
            if (x >= sx) g.setColour (look::accentB.withAlpha (0.65f));
            const float hgt = jmax (0.6f, std::sqrt (jmin (1.0f, peaks[(size_t) px])) * half);
            g.fillRect (x, mid - hgt, 1.0f, hgt * 2.0f);
        }

        g.setFont (11.5f);
        g.setColour (look::accentA);
        const int reps = step > 0 ? stutterLen / step : 0;
        g.drawText (String (reps) + fr (" répétitions — ") + String ((double) stutterLen / rate, 2) + " s", 10, 4, 260, 14, Justification::left);
        if (sx < (float) getWidth() - 4.0f)
        {
            g.setColour (look::accentB);
            g.drawText ("backverb", (int) sx + 6, 4, 80, 14, Justification::left);
        }
        g.setColour (look::dim);
        g.drawText (fr ("Glissez cette forme d'onde sur une piste audio — le début du clip se cale sur le temps"),
                    getLocalBounds().reduced (10, 4), Justification::bottomLeft);

        const int pp = proc.getPreviewPosition();
        if (pp >= 0)
        {
            g.setColour (Colours::white);
            g.drawVerticalLine ((int) sampleToX (pp), 2.0f, r.getBottom() - 2.0f);
        }
    }
}

void WaveView::mouseDown (const MouseEvent& e)
{
    if (kind != sourceView) return;
    dragFromX = dragToX = e.x;
    rubber = false;
}

void WaveView::mouseDrag (const MouseEvent& e)
{
    if (kind == sourceView)
    {
        if (std::abs (e.x - dragFromX) > 4) { rubber = true; dragToX = e.x; repaint(); }
        return;
    }

    if (draggingOut || e.getDistanceFromDragStart() < 8 || ! proc.hasRender()) return;

    const auto file = proc.writeRenderToFile();
    if (! file.existsAsFile()) return;

    draggingOut = true;
    Component::SafePointer<WaveView> safe (this);
    DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                         [safe] { if (safe != nullptr) safe->draggingOut = false; });
}

void WaveView::mouseUp (const MouseEvent& e)
{
    if (kind == resultView) { draggingOut = false; return; }
    if (data.getNumSamples() == 0) return;

    if (rubber)
    {
        rubber = false;
        proc.setSelection (xToSample (jmin (dragFromX, e.x)), xToSample (jmax (dragFromX, e.x)));
        return;
    }

    // simple clic : le mot sous le curseur (ou le plus proche à moins de 20 pixels)
    const int s = xToSample (e.x);
    int best = -1; float bestD = 1.0e9f;
    for (size_t i = 0; i < words.size(); ++i)
    {
        const float d = (s >= words[i].first && s <= words[i].second) ? 0.0f
                      : jmin (std::abs (sampleToX (words[i].first) - (float) e.x), std::abs (sampleToX (words[i].second) - (float) e.x));
        if (d < bestD) { bestD = d; best = (int) i; }
    }
    if (best >= 0 && bestD <= 20.0f)
        proc.setSelection (words[(size_t) best].first, words[(size_t) best].second);
}

//==============================================================================
namespace
{
enum KnobKind { percent, decibels };
const char* const kFxIds[] = { "phone", "chorus", "backverb", "normalize" };
}

void BafouilleEditor::addKnob (const char* id, const String& name, int kind)
{
    auto* k = knobs.add (new Knob());
    k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
    k->slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k->slider.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    k->slider.setColour (Slider::textBoxTextColourId, look::text);
    k->attachment = std::make_unique<APVTS::SliderAttachment> (proc.apvts, id, k->slider);

    k->slider.textFromValueFunction = [kind] (double v) -> String
    {
        if (kind == decibels) return (v > 0.0 ? "+" : "") + String (v, 1) + " dB";
        return String (roundToInt (v * 100.0)) + " %";
    };
    k->slider.valueFromTextFunction = [kind] (const String& t) -> double
    {
        const double v = t.replaceCharacter (',', '.').retainCharacters ("0123456789.-").getDoubleValue();
        return kind == percent ? v / 100.0 : v;
    };
    k->slider.updateText();

    k->label.setText (name, dontSendNotification);
    k->label.setFont (Font (12.5f));
    k->label.setColour (Label::textColourId, look::dim);
    k->label.setJustificationType (Justification::centred);
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
}

BafouilleEditor::BafouilleEditor (BafouilleProcessor& p)
    : AudioProcessorEditor (&p), proc (p), source (p, WaveView::sourceView), result (p, WaveView::resultView)
{
    setLookAndFeel (&lookAndFeel);

    addAndMakeVisible (source);
    addAndMakeVisible (result);
    source.setMouseCursor (MouseCursor::IBeamCursor);
    result.setMouseCursor (MouseCursor::DraggingHandCursor);

    captureButton.onClick = [this]
    {
        if (proc.getCaptureState() == BafouilleProcessor::idle) proc.armCapture(); else proc.stopCapture();
    };
    loadButton.setButtonText ("Charger...");
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (fr ("Choisir un fichier audio"), File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                              [this] (const FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) { const auto err = proc.loadFile (f); if (err.isNotEmpty()) setMessage (err, true); }
                              });
    };
    previewButton.onClick = [this] { proc.togglePreview(); };
    abButton.setClickingTogglesState (true);
    abButton.onClick = [this] { proc.setPreviewDry (abButton.getToggleState()); };
    beatButton.setClickingTogglesState (true);
    beatButton.onClick = [this] { proc.setPreviewBeat (beatButton.getToggleState()); };
    folderButton.setButtonText ("Dossier des rendus");
    folderButton.onClick = [] { auto f = BafouilleProcessor::getRenderFolder(); f.createDirectory(); f.revealToUser(); };
    savePresetButton.setButtonText ("Enregistrer");
    savePresetButton.onClick = [this] { savePreset(); };
    for (auto* b : { &captureButton, &loadButton, &previewButton, &abButton, &beatButton, &folderButton, &savePresetButton }) addAndMakeVisible (b);

    presetBox.setTextWhenNothingSelected (fr ("Préréglages"));
    presetBox.onChange = [this] { if (presetBox.getSelectedId() > 0) proc.loadPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);
    refreshPresets();

    repeatsBox.addItemList ({ fr ("2 fois"), fr ("4 fois"), fr ("8 fois") }, 1);
    rateBox.addItemList ({ "1/4", "1/8", "1/8T", "1/16" }, 1);
    fadeBox.addItemList ({ "Aucun", fr ("Entrée"), "Sortie" }, 1);
    repeatsAttachment = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, "repeats", repeatsBox);
    rateAttachment = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, "rate", rateBox);
    fadeAttachment = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, "fadeMode", fadeBox);
    for (auto* c : { &repeatsBox, &rateBox, &fadeBox }) addAndMakeVisible (c);

    for (auto* l : { &repeatsLabel, &rateLabel, &fadeLabel, &statusLabel })
    {
        l->setFont (Font (12.5f));
        l->setColour (Label::textColourId, look::dim);
        addAndMakeVisible (l);
    }
    repeatsLabel.setText (fr ("Répétitions"), dontSendNotification);
    rateLabel.setText (fr ("Débit"), dontSendNotification);
    fadeLabel.setText ("Fondu", dontSendNotification);
    statusLabel.setJustificationType (Justification::centredRight);

    addKnob ("fade",        "Fondu",            percent);
    addKnob ("pan",         fr ("Panoramique"), percent);
    addKnob ("chorusAmt",   "Chorus",           percent);
    addKnob ("backverbAmt", "Backverb",         percent);
    addKnob ("gain",        "Gain",             decibels);

    const String fxNames[] = { fr ("Téléphone"), "Chorus", "Backverb", "Normaliser" };
    for (int i = 0; i < 4; ++i)
    {
        auto* b = fxButtons.add (new TextButton (fxNames[i]));
        b->setClickingTogglesState (true);
        buttonAttachments.add (new APVTS::ButtonAttachment (proc.apvts, kFxIds[i], *b));
        addAndMakeVisible (b);
    }

    setSize (940, 592);
    startTimerHz (30);
    timerCallback();
}

BafouilleEditor::~BafouilleEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void BafouilleEditor::refreshPresets()
{
    presetBox.clear (dontSendNotification);
    presetBox.addItemList (proc.getPresetNames(), 1);
}

void BafouilleEditor::savePreset()
{
    auto* w = new AlertWindow (fr ("Enregistrer le préréglage"), "Nom :", MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&lookAndFeel);
    w->addTextEditor ("name", "", {});
    w->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Annuler", 0, KeyPress (KeyPress::escapeKey));
    Component::SafePointer<BafouilleEditor> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w] (int resultCode)
    {
        const auto name = w->getTextEditorContents ("name");
        w->setLookAndFeel (nullptr);
        if (safe == nullptr || resultCode != 1) return;
        if (safe->proc.saveUserPreset (name)) { safe->refreshPresets(); safe->setMessage (fr ("Préréglage enregistré."), false); }
        else safe->setMessage (fr ("Impossible d'enregistrer ce préréglage."), true);
    }), true);
}

void BafouilleEditor::setMessage (const String& m, bool isError)
{
    message = m; messageIsError = isError; messageTicks = 150;
}

void BafouilleEditor::filesDropped (const StringArray& files, int, int)
{
    if (files.isEmpty()) return;
    const auto err = proc.loadFile (File (files[0]));
    if (err.isNotEmpty()) setMessage (err, true);
}

void BafouilleEditor::timerCallback()
{
    proc.finishCaptureIfDone();

    const auto state = proc.getCaptureState();
    captureButton.setToggleState (state != BafouilleProcessor::idle, dontSendNotification);
    captureButton.setButtonText (state == BafouilleProcessor::armed ? fr ("En attente du son... (annuler)")
                               : state == BafouilleProcessor::recording ? fr ("Capture ") + String (proc.getCaptureSeconds(), 1) + fr (" s (arrêter)")
                               : String ("Capturer"));

    const bool has = proc.hasRender();
    previewButton.setEnabled (has);
    previewButton.setToggleState (proc.isPreviewing(), dontSendNotification);
    previewButton.setButtonText (proc.isPreviewing() ? fr ("Arrêter") : fr ("Écouter"));

    if (proc.getSourceVersion() != lastSourceVersion)
    {
        lastSourceVersion = proc.getSourceVersion();
        source.refresh();
    }
    if (proc.getRenderCount() != lastRenderCount)
    {
        lastRenderCount = proc.getRenderCount();
        result.refresh();
    }
    else if (proc.isPreviewing() || result.isMouseOverOrDragging())
        result.repaint();

    knobs[0]->slider.setEnabled ((int) proc.apvts.getRawParameterValue ("fadeMode")->load() != 0);
    knobs[2]->slider.setEnabled (fxButtons[1]->getToggleState());
    knobs[3]->slider.setEnabled (fxButtons[2]->getToggleState());
    abButton.setButtonText (abButton.getToggleState() ? fr ("Avant : original") : fr ("Après : bégaiement"));
    beatButton.setButtonText (beatButton.getToggleState() ? "Avec battue" : "Voix seule");

    if (messageTicks > 0 && --messageTicks == 0) message.clear();
    if (message.isNotEmpty())
    {
        statusLabel.setColour (Label::textColourId, messageIsError ? look::warn : look::accentA);
        statusLabel.setText (message, dontSendNotification);
    }
    else
    {
        statusLabel.setColour (Label::textColourId, look::dim);
        const auto name = proc.getSourceName();
        String s = name.isEmpty() ? String ("Aucune source") : "Source : " + name + " (" + String (proc.getSourceSeconds(), 1) + " s)";
        s << "   |   " << String (proc.getBpm(), 1) << " BPM";
        if (proc.isRendering()) s << "   |   calcul...";
        statusLabel.setText (s, dontSendNotification);
    }
}

//==============================================================================
void BafouilleEditor::paint (Graphics& g)
{
    g.fillAll (look::bg);

    // Lueur du bandeau
    g.setGradientFill (ColourGradient (look::accentB.withAlpha (0.12f), 40.0f, 10.0f, look::bg.withAlpha (0.0f), 420.0f, 10.0f, true));
    g.fillRect (0, 0, getWidth(), 130);

    // Logo : quatre répétitions qui montent, sur la grille
    for (int k = 0; k < 4; ++k)
    {
        const float h = 9.0f + 5.0f * (float) k, x = 20.0f + (float) k * 7.5f;
        g.setColour (look::accentA.interpolatedWith (look::accentB, (float) k / 3.0f));
        g.fillRoundedRectangle (x, 41.0f - h, 5.0f, h, 2.5f);
    }

    // Titre avec ses « échos » de bégaiement
    const Font tf = Font (27.0f, Font::bold).withExtraKerningFactor (0.10f);
    // « B-B-BAFOUILLE » : deux B fantômes qui bégaient avant le mot
    float x = 62.0f;
    for (int k = 0; k < 2; ++k)
    {
        GlyphArrangement gb;
        gb.addLineOfText (tf, "B-", x, 38.0f);
        Path bp; gb.createPath (bp);
        g.setColour (look::accentA.withAlpha (k == 0 ? 0.22f : 0.45f));
        g.fillPath (bp);
        x = bp.getBounds().getRight() + 4.0f;
    }
    GlyphArrangement ga;
    ga.addLineOfText (tf, "BAFOUILLE", x, 38.0f);
    Path tp; ga.createPath (tp);
    const auto tb = tp.getBounds();
    g.setGradientFill (ColourGradient (look::accentA, tb.getX(), 0.0f, look::accentB, tb.getRight(), 0.0f, false));
    g.fillPath (tp);

    // Sous-titre
    const float sx = tb.getRight() + 14.0f;
    g.setColour (look::outline.brighter (0.3f));
    g.fillRect (sx, 17.0f, 1.0f, 22.0f);
    g.setFont (Font (10.5f, Font::bold).withExtraKerningFactor (0.14f));
    g.setColour (look::accentA.withAlpha (0.9f));
    g.drawText (fr ("BÉGAIEMENT VOCAL"), (int) sx + 12, 15, 180, 13, Justification::left);
    g.setColour (look::dim);
    g.drawText ("SUR LE TEMPS  /  VST3", (int) sx + 12, 29, 180, 13, Justification::left);

    // Filet dégradé
    g.setGradientFill (ColourGradient (look::accentA.withAlpha (0.7f), 20.0f, 0.0f, look::outline, (float) getWidth() * 0.5f, 0.0f, false));
    g.fillRect (20.0f, 54.0f, (float) getWidth() - 40.0f, 1.0f);
}

void BafouilleEditor::resized()
{
    auto r = getLocalBounds().reduced (20, 0);

    auto header = r.removeFromTop (54).withTrimmedTop (13).withTrimmedBottom (11);
    savePresetButton.setBounds (header.removeFromRight (100));
    header.removeFromRight (8);
    presetBox.setBounds (header.removeFromRight (210));

    r.removeFromTop (12);
    auto row = r.removeFromTop (32);
    captureButton.setBounds (row.removeFromLeft (200));
    row.removeFromLeft (8);
    loadButton.setBounds (row.removeFromLeft (90));
    row.removeFromLeft (8);
    previewButton.setBounds (row.removeFromLeft (90));
    row.removeFromLeft (8);
    abButton.setBounds (row.removeFromLeft (160));
    row.removeFromLeft (8);
    beatButton.setBounds (row.removeFromLeft (110));
    row.removeFromLeft (12);
    statusLabel.setBounds (row);

    r.removeFromTop (10);
    source.setBounds (r.removeFromTop (150));
    r.removeFromTop (8);
    result.setBounds (r.removeFromTop (110));

    r.removeFromTop (14);
    row = r.removeFromTop (30);
    repeatsLabel.setBounds (row.removeFromLeft (76));
    repeatsBox.setBounds (row.removeFromLeft (84));
    row.removeFromLeft (14);
    rateLabel.setBounds (row.removeFromLeft (44));
    rateBox.setBounds (row.removeFromLeft (70));
    row.removeFromLeft (14);
    fadeLabel.setBounds (row.removeFromLeft (44));
    fadeBox.setBounds (row.removeFromLeft (90));
    row.removeFromLeft (24);
    fxButtons[0]->setBounds (row.removeFromLeft (104));
    row.removeFromLeft (6);
    fxButtons[1]->setBounds (row.removeFromLeft (84));
    row.removeFromLeft (6);
    fxButtons[2]->setBounds (row.removeFromLeft (92));
    fxButtons[3]->setBounds (row.removeFromRight (100));

    r.removeFromTop (16);
    auto knobRow = r.removeFromTop (106);
    const int kw = knobRow.getWidth() / knobs.size();
    for (auto* k : knobs)
    {
        auto cell = knobRow.removeFromLeft (kw);
        k->label.setBounds (cell.removeFromTop (16));
        k->slider.setBounds (cell.reduced (30, 0));
    }

    folderButton.setBounds (getWidth() - 20 - 150, getHeight() - 36, 150, 24);
}
