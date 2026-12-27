#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

// 0-3 mezcla, 4-7 master, 8-11 espacio, 12 cantidad FX, 13 salida
static const char* ids[] = {"voz","beat","balance","separa","comp","eq","limit","brillo",
    "reverb","delay","ancho","amb","fx","salida"};
static const char* names[] = {"Voces\nClaras","Beat\nPotente","Balance\nPerfecto","Separacion\nEstereo",
    "Compresion\nTransparente","EQ\nDinamico","Limitador\nInteligente","Brillo\nProfesional",
    "Reverb\nPro","Delay\nStereo","Ancho\nEstereo","Ambiente\n3D","Cantidad FX","Salida"};
static const char* swIds[] = {"autolv","vocal","widen","loud","power"};

struct Chain
{
    using F = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
    using AC = juce::dsp::IIR::ArrayCoefficients<float>;
    F low, mud, presence, air;
    juce::dsp::Compressor<float> comp;
    juce::dsp::Reverb reverb;
    juce::dsp::Limiter<float> limiter;
    juce::dsp::DelayLine<float> delay { 192001 };
    juce::SmoothedValue<float> out;
    double sr = 44100; float agc = 1.0f, env = 0.0f;

    void prepare (double rate, int block)
    {
        sr = rate;
        juce::dsp::ProcessSpec s { rate, (juce::uint32) block, 2 };
        for (auto* f : { &low, &mud, &presence, &air }) { f->prepare (s); f->reset(); }
        comp.prepare (s); reverb.prepare (s); limiter.prepare (s); delay.prepare (s);
        out.reset (rate, 0.03);
    }

    // p: perillas (0..1, salida en dB); sw: interruptores; type: reverb
    void process (juce::AudioBuffer<float>& b, const float* p, const bool* sw, int type)
    {
        const int n = b.getNumSamples();
        const bool power = sw[4];
        const float voz = juce::jmin (1.0f, p[0] + (sw[1] ? 0.35f : 0.0f));
        auto g = [] (float db) { return juce::Decibels::decibelsToGain (db); };

        // Auto Gain: lleva el RMS hacia -18 dB, con limite de +/-9 dB
        if (sw[0] || power)
        {
            float rms = juce::jmax (b.getRMSLevel (0, 0, n), b.getRMSLevel (1, 0, n));
            float target = rms > 0.003f ? juce::jlimit (0.35f, 2.8f, 0.126f / rms) : 1.0f;
            float next = agc + (target - agc) * (1.0f - std::exp ((float) (-n / (sr * 0.5))));
            b.applyGainRamp (0, n, agc, next); agc = next;
        }
        else { b.applyGainRamp (0, n, agc, 1.0f); agc = 1.0f; }

        // EQ dinamico: el corte de 300 Hz sigue la energia de entrada
        env += 0.2f * (b.getRMSLevel (0, 0, n) - env);
        *low.state      = AC::makeLowShelf  (sr, 100.0f, 0.7f, g (p[1] * 6.0f));
        *mud.state      = AC::makePeakFilter (sr, 300.0f, 1.0f, g (-p[2] * 3.0f - p[5] * juce::jmin (6.0f, env * 24.0f)));
        *presence.state = AC::makePeakFilter (sr, 3200.0f, 0.8f, g (voz * 5.0f));
        *air.state      = AC::makeHighShelf (sr, 9000.0f, 0.7f, g (p[7] * 5.0f));

        juce::dsp::AudioBlock<float> block (b);
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        low.process (ctx); mud.process (ctx); presence.process (ctx); air.process (ctx);

        const float c = juce::jmin (1.0f, p[4] + (power ? 0.25f : 0.0f));
        comp.setThreshold (-24.0f * c); comp.setRatio (1.0f + 3.0f * c);
        comp.setAttack (15.0f); comp.setRelease (120.0f);
        comp.process (ctx);
        b.applyGain (g (c * 5.0f));

        // Saturacion suave (excitador)
        const float drive = p[7] * 0.5f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                float& x = b.getWritePointer (ch)[i];
                x += drive * (std::tanh (x * 1.5f) / 1.5f - x);
            }

        // Delay ping-pong
        const float wetD = p[9] * p[12] * 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float l = delay.popSample (0, (float) (sr * 0.30));
            float r = delay.popSample (1, (float) (sr * 0.30));
            delay.pushSample (0, b.getSample (0, i) + r * 0.35f);
            delay.pushSample (1, l * 0.35f);
            b.addSample (0, i, l * wetD); b.addSample (1, i, r * wetD);
        }

        // Hall, Room, Plate, Church, Studio, Arena
        static const float size[] = { .80f, .30f, .55f, .92f, .40f, .97f };
        static const float damp[] = { .40f, .60f, .20f, .35f, .55f, .50f };
        juce::Reverb::Parameters rv;
        rv.roomSize = size[type]; rv.damping = damp[type];
        rv.wetLevel = (p[8] + p[11] * 0.5f) * p[12] * 0.3f; rv.dryLevel = 0.5f; rv.width = 1.0f;
        reverb.setParameters (rv); reverb.process (ctx);

        // Mid/Side: los graves no se tocan en Mid, la suma mono se conserva
        const float width = 1.0f + p[3] * 0.4f + p[10] * 0.6f + (sw[2] ? 0.2f : 0.0f);
        for (int i = 0; i < n; ++i)
        {
            float m = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
            float s = 0.5f * (b.getSample (0, i) - b.getSample (1, i)) * width;
            b.setSample (0, i, m + s); b.setSample (1, i, m - s);
        }

        limiter.setThreshold (-1.0f - p[6] * 8.0f - (sw[3] ? 3.0f : 0.0f));
        limiter.setRelease (100.0f);
        limiter.process (ctx);

        out.setTargetValue (g (p[13]));
        out.applyGain (b, n);
        for (int ch = 0; ch < 2; ++ch)   // techo de seguridad -0.3 dBFS
            juce::FloatVectorOperations::clip (b.getWritePointer (ch), b.getReadPointer (ch), -0.966f, 0.966f, n);
    }
};
