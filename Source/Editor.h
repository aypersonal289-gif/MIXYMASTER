#pragma once
// Coordenadas tomadas de la imagen de referencia (1536 x 1024)
using C = juce::Colour;

struct Look : juce::LookAndFeel_V4
{
    Look() { setColour (juce::ComboBox::backgroundColourId, C (0xff0b1226));
             setColour (juce::PopupMenu::backgroundColourId, C (0xff0b1226)); }
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float v,
                           float a0, float a1, juce::Slider& s) override
    {
        auto r = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6);
        float rad = r.getWidth() / 2, a = a0 + v * (a1 - a0);
        auto col = s.findColour (juce::Slider::rotarySliderFillColourId);
        juce::Path arc; arc.addCentredArc (r.getCentreX(), r.getCentreY(), rad, rad, 0, a0, a1, true);
        g.setColour (col.withAlpha (0.2f)); g.strokePath (arc, juce::PathStrokeType (5));
        arc.clear(); arc.addCentredArc (r.getCentreX(), r.getCentreY(), rad, rad, 0, a0, a, true);
        g.setColour (col); g.strokePath (arc, juce::PathStrokeType (5));
        g.setGradientFill ({ C (0xff2a3350), r.getTopLeft(), C (0xff05070f), r.getBottomRight(), false });
        g.fillEllipse (r.reduced (9));
        g.setColour (col.brighter());
        g.drawLine ({ r.getCentre().getPointOnCircumference (rad * 0.3f, a),
                      r.getCentre().getPointOnCircumference (rad * 0.65f, a) }, 3);
    }
};

struct View : juce::Component, juce::Timer
{
    Proc& p; Look look;
    juce::Slider k[14];
    std::unique_ptr<APVTS::SliderAttachment> ka[14];
    juce::ToggleButton t[4];
    juce::TextButton power { juce::String::charToString (0x25b6) }, save { "Guardar" }, load { "Cargar" };
    std::unique_ptr<APVTS::ButtonAttachment> ta[5];
    juce::ComboBox type, preset;
    std::unique_ptr<APVTS::ComboBoxAttachment> typeA;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::dsp::FFT fft { 11 };
    juce::dsp::WindowingFunction<float> win { 2048, juce::dsp::WindowingFunction<float>::hann };
    float spec[4096] {};

    View (Proc& pr) : p (pr)
    {
        setLookAndFeel (&look);
        const int xs[] = { 45,178,311,444, 975,1110,1243,1378, 58,169,279,388 };
        for (int i = 0; i < 14; ++i)
        {
            auto& s = k[i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setPopupDisplayEnabled (true, true, this);
            s.setColour (juce::Slider::rotarySliderFillColourId, (i >= 4 && i < 8) ? C (0xffa45cff) : C (0xff19b4ff));
            addAndMakeVisible (s);
            ka[i] = std::make_unique<APVTS::SliderAttachment> (p.apvts, ids[i], s);
            if (i < 4)       s.setBounds (xs[i], 410, 92, 92);
            else if (i < 8)  s.setBounds (xs[i], 413, 92, 92);
            else if (i < 12) s.setBounds (xs[i], 620, 88, 88);
        }
        k[12].setSliderStyle (juce::Slider::LinearBar);
        k[12].setBounds (352, 763, 100, 34);
        k[13].setBounds (1414, 850, 92, 92);
        const char* lbl[] = { "Auto Leveling","Vocal Enhancer","Stereo Widening","Loudness Maximizer" };
        for (int i = 0; i < 4; ++i)
        {
            t[i].setButtonText (lbl[i]); t[i].setBounds (950, 634 + i * 41, 260, 32); addAndMakeVisible (t[i]);
            ta[i] = std::make_unique<APVTS::ButtonAttachment> (p.apvts, swIds[i], t[i]);
        }
        power.setClickingTogglesState (true);
        power.setColour (juce::TextButton::buttonColourId, C (0xff0b1a3a));
        power.setColour (juce::TextButton::buttonOnColourId, C (0xff0a6cff));
        power.setBounds (705, 612, 126, 126); addAndMakeVisible (power);
        ta[4] = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "power", power);
        type.addItemList (types, 1); type.setBounds (58, 760, 250, 40); addAndMakeVisible (type);
        typeA = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, "tipo", type);
        preset.addItemList ({ "Reggaeton Premium","Trap Profesional","Drill","Hip Hop","Rap Vocal","Pop Latino",
            "Bachata","Salsa","Dembow","Afrobeat","Voces Claras","Vocal Brillante","Beat Potente",
            "Master Streaming","Master Club","Master Comercial" }, 1);
        preset.setTextWhenNothingSelected ("Elegir preset");
        preset.setBounds (45, 875, 282, 44); addAndMakeVisible (preset);
        preset.onChange = [this] { apply (preset.getSelectedItemIndex()); };
        save.setBounds (345, 878, 86, 38); load.setBounds (442, 878, 82, 38);
        addAndMakeVisible (save); addAndMakeVisible (load);
        save.onClick = [this] { dialog (true); };
        load.onClick = [this] { dialog (false); };
        startTimerHz (30);
    }
    ~View() override { setLookAndFeel (nullptr); }

    void apply (int i)
    {
        // voz beat balance separa comp eq limit brillo reverb delay ancho amb (en %)
        static const int v[16][12] = {
          {50,70,45,35,45,40,45,40,12,8,25,10},{45,80,40,45,50,40,55,45,15,15,35,15},
          {45,85,40,30,55,45,50,30,12,10,20,15},{45,65,50,25,45,35,40,25,10,8,20,10},
          {70,30,45,10,55,50,35,35,15,12,10,8},{65,45,55,35,40,35,40,50,18,10,30,12},
          {55,30,55,35,25,25,20,35,25,10,30,20},{50,45,55,40,30,25,25,40,18,5,35,15},
          {45,85,35,30,55,40,60,40,8,12,25,8},{45,65,50,45,35,30,35,35,18,18,40,20},
          {75,0,50,0,35,50,20,30,8,0,0,0},{65,0,40,10,35,35,20,70,20,12,15,10},
          {0,85,30,15,45,30,35,20,0,0,10,0},{15,20,45,15,30,35,35,20,0,0,10,0},
          {15,55,35,20,50,35,70,30,0,0,15,0},{25,35,40,25,45,35,60,40,0,0,20,0} };
        if (i < 0) return;
        for (int j = 0; j < 12; ++j)
        {
            auto* q = p.apvts.getParameter (ids[j]);
            q->beginChangeGesture(); q->setValueNotifyingHost (v[i][j] / 100.0f); q->endChangeGesture();
        }
    }

    void dialog (bool saving)
    {
        chooser = std::make_unique<juce::FileChooser> ("Preset",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.ampreset");
        int flags = juce::FileBrowserComponent::canSelectFiles
                  | (saving ? juce::FileBrowserComponent::saveMode : juce::FileBrowserComponent::openMode);
        chooser->launchAsync (flags, [this, saving] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (saving) { if (auto x = p.apvts.copyState().createXml()) x->writeTo (f.withFileExtension ("ampreset")); }
            else if (auto x = juce::parseXML (f))
                if (x->hasTagName ("AM")) p.apvts.replaceState (juce::ValueTree::fromXml (*x));
        });
    }

    void timerCallback() override
    {
        float d[4096] {};
        int w = p.pos.load();
        for (int i = 0; i < 2048; ++i) d[i] = p.scope[(w + i) % 2048].load();
        win.multiplyWithWindowingTable (d, 2048);
        fft.performFrequencyOnlyForwardTransform (d);
        for (int i = 0; i < 1024; ++i)
        {
            float db = juce::Decibels::gainToDecibels (d[i] / 512.0f, -72.0f);
            spec[i] = juce::jmax ((db + 72.0f) / 72.0f, spec[i] * 0.85f);
        }
        repaint();
    }

    void text (juce::Graphics& g, const juce::String& s, int x, int y, int w, int h, float size,
               C c = juce::Colours::white, int just = juce::Justification::centred)
    {
        g.setColour (c); g.setFont (juce::Font (juce::FontOptions (size, juce::Font::bold)));
        g.drawFittedText (s, x, y, w, h, just, 2);
    }
    void panel (juce::Graphics& g, int x, int y, int w, int h, const char* title)
    {
        juce::Rectangle<float> r ((float) x, (float) y, (float) w, (float) h);
        g.setColour (C (0xff0a1022)); g.fillRoundedRectangle (r, 18);
        g.setColour (C (0xff6f7fa8)); g.drawRoundedRectangle (r, 18, 2);
        text (g, title, x + 20, y + 8, w - 30, 28, 21, juce::Colours::white, juce::Justification::left);
    }
    void bars (juce::Graphics& g, juce::Rectangle<int> r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float f = (float) i / n;
            int bin = 1 + (int) std::pow (900.0f, f);
            float h = spec[bin] * r.getHeight();
            g.setColour (C (0xff19b4ff).interpolatedWith (C (0xffb23cff), f));
            g.fillRect (r.getX() + f * r.getWidth(), r.getBottom() - h, (float) r.getWidth() / n - 2, h);
        }
    }
    void meter (juce::Graphics& g, juce::Rectangle<float> r, float gain)
    {
        float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (gain) + 48.0f) / 48.0f);
        juce::ColourGradient gr (C (0xff00d060), r.getX(), 0, C (0xffff2030), r.getRight(), 0, false);
        gr.addColour (0.7, C (0xffe8e800));
        g.setGradientFill (gr); g.fillRect (r.withWidth (r.getWidth() * v));
    }

    void paint (juce::Graphics& g) override
    {
        const C blue (0xff19b4ff), purple (0xffb23cff), green (0xff30e870);
        g.setGradientFill ({ C (0xff0c1633), 768, 0, C (0xff02040a), 768, 1024, false });
        g.fillAll();
        text (g, "FL STUDIO\nCompatible", 145, 20, 200, 70, 26);
        text (g, "ADRIANMUSIC", 480, 8, 580, 66, 62, C (0xffe6ecff));
        text (g, "MIX & MASTER ASSISTANT", 480, 74, 580, 32, 27);
        text (g, "AI POWERED", 480, 108, 580, 26, 19, blue);
        text (g, juce::String::fromUTF8 ("Mezcla \xe2\x80\xa2 Masteriza \xe2\x80\xa2 Perfecciona\ncomo un Profesional"), 1130, 35, 380, 65, 20);
        panel (g, 25, 138, 505, 200, "ANALIZADOR DE AUDIO");
        bars (g, { 45, 180, 470, 100 }, 90);
        const float pk = p.peak.load(), db = juce::Decibels::gainToDecibels (pk);
        text (g, "Pico: " + juce::String (db, 1) + " dB" + (pk >= 0.96f ? "  LIMITE" : ""), 45, 294, 400, 28, 18, green);
        for (int i = 3; i > 0; --i) { g.setColour (blue.withAlpha (0.12f)); g.drawEllipse (625, 158, 290, 290, i * 9.0f); }
        g.setColour (blue); g.drawEllipse (625, 158, 290, 290, 6);
        text (g, "AM", 668, 310, 200, 70, 62);
        text (g, "AI ASSISTANT", 668, 378, 200, 26, 19);
        bars (g, { 700, 220, 136, 80 }, 24);
        panel (g, 1008, 138, 495, 195, "MASTER FINAL");
        meter (g, { 1028, 188, 442, 36 }, pk);
        text (g, "PICO: " + juce::String (db, 1) + "   |   RMS: "
                 + juce::String (juce::Decibels::gainToDecibels (p.rms.load()), 1), 1028, 240, 442, 30, 20);
        panel (g, 25, 355, 605, 210, "MEZCLA INTELIGENTE");
        panel (g, 950, 357, 555, 208, "MASTERIZACION PRO");
        panel (g, 25, 578, 605, 235, "EFECTOS ESPACIALES");
        panel (g, 920, 578, 585, 232, "PROCESAMIENTO AVANZADO");
        for (int i = 0; i < 12; ++i)
            text (g, names[i], k[i].getX() - 18, k[i].getBottom() + 2, k[i].getWidth() + 36, 46, 17);
        text (g, "POWER MIX", 668, 555, 200, 30, 22);
        g.setColour (blue); g.drawEllipse (683, 590, 170, 170, 5);
        const bool on = power.getToggleState();
        text (g, on ? "ASISTENTE ACTIVO" : "ASISTENTE INACTIVO", 645, 772, 246, 32, 18, on ? green : juce::Colours::grey);
        const float wd = p.width.load(), fill = juce::jlimit (0.0f, 1.0f, wd);
        text (g, "Ancho Estereo", 1270, 620, 190, 24, 17);
        for (int i = 0; i < 30; ++i)
        {
            float a = -1.35f + i * 0.093f;
            juce::Point<float> c (1365, 760);
            g.setColour (i / 30.0f <= fill ? green.interpolatedWith (blue, i / 30.0f) : C (0xff1c2540));
            g.drawLine ({ c.getPointOnCircumference (70, a), c.getPointOnCircumference (105, a) }, 5);
        }
        text (g, juce::String (juce::roundToInt (wd * 100)) + "%", 1305, 730, 120, 40, 30);
        panel (g, 25, 832, 515, 112, "PRESETS PROFESIONALES");
        bars (g, { 560, 835, 450, 90 }, 100);
        text (g, juce::String::fromUTF8 ("TU M\xc3\x9aSICA, EN SU M\xc3\x81XIMO NIVEL"), 560, 934, 450, 28, 18);
        panel (g, 1040, 835, 465, 115, "SALIDA FINAL");
        meter (g, { 1090, 890, 300, 12 }, pk);
        text (g, "Volumen: " + juce::String (k[13].getValue(), 1) + " dB", 1090, 912, 300, 26, 17);
        text (g, "PROD:ADRIANMUSIC", 30, 970, 340, 36, 28, purple, juce::Justification::left);
        text (g, "VST3  |  64-BIT  |  FL STUDIO READY", 1100, 975, 405, 28, 16);
    }
};

struct Editor : juce::AudioProcessorEditor
{
    View view;
    Editor (Proc& p) : AudioProcessorEditor (p), view (p)
    {
        addAndMakeVisible (view); view.setSize (1536, 1024);
        setResizable (true, true); setResizeLimits (768, 512, 1536, 1024);
        getConstrainer()->setFixedAspectRatio (1.5);
        setSize (1152, 768);
    }
    void resized() override { view.setTransform (juce::AffineTransform::scale (getWidth() / 1536.0f)); }
};
