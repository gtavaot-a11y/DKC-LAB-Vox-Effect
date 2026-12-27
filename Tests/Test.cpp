// Runs the engine, the processor, the window and the built .vst3 without a DAW.
#include "../Source/Processor.h"
#include "../Source/Updater.h"
#include <iostream>
using namespace brush;
static int fails = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "  ok   " : "  FAIL ") << what << std::endl; if (! ok) ++fails; }

struct Head : juce::AudioPlayHead
{
    bool on = false; double ppq = 0, bpm = 120;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (on); i.setPpqPosition (ppq); i.setBpm (bpm); i.setTimeSignature (TimeSignature { 4, 4 }); return i; }
};
static double pitchOf (const std::vector<float>& s, double sr)       // autocorrelation
{
    const int a = (int) s.size() / 4, n = juce::jmin (4096, (int) s.size() / 2); double best = 0; int lag = 0; std::vector<double> c;
    for (int l = (int) (sr / 900); l < (int) (sr / 45); ++l)
    { double x = 0, y = 0, z = 0; for (int i = 0; i < n; ++i) { x += s[(size_t) (a + i)] * s[(size_t) (a + i + l)]; y += std::pow (s[(size_t) (a + i)], 2); z += std::pow (s[(size_t) (a + i + l)], 2); } c.push_back (x / std::sqrt (y * z + 1e-12)); best = juce::jmax (best, c.back()); }
    for (size_t i = 1; i + 1 < c.size(); ++i) if (c[i] > best * 0.93 && c[i] >= c[i - 1] && c[i] >= c[i + 1]) { lag = (int) (i + (size_t) (sr / 900)); break; }
    return lag ? sr / lag : 0;
}
static void wav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{ f.deleteFile(); juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatWriter> x (w.createWriterFor (f.createOutputStream().release(), sr, 2, 16, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
static void shot (juce::Component& c, const juce::File& f)
{ auto i = c.createComponentSnapshot (c.getLocalBounds()); f.deleteFile(); juce::PNGImageFormat png; auto o = f.createOutputStream(); png.writeImageToStream (i, *o); }
static bool finite (const juce::AudioBuffer<float>& b) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 4) return false; return true; }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile ("testout"); out.createDirectory();
    const double sr = 44100;

    {
        struct T : juce::Timer { int n = 0; void timerCallback() override { ++n; } } timer; timer.startTimer (15); int posted = 0; juce::MessageManager::callAsync ([&] { ++posted; });
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1000); std::cout << "message loop: " << timer.n << " ticks in 1 s, async " << posted << std::endl;
        juce::DocumentWindow w ("x", juce::Colours::black, 0); w.setVisible (true); timer.n = 0; juce::MessageManager::getInstance()->runDispatchLoopUntil (1000); std::cout << "with a window: " << timer.n << " ticks in 1 s" << std::endl;
    }
    std::cout << "engine" << std::endl;
    {
        std::vector<float> v ((size_t) sr * 4, 0.0f);                 // 200 Hz voice-like tone from 1.0 s to 2.0 s
        for (int i = (int) sr; i < (int) sr * 2; ++i) for (int h = 1; h < 20; ++h) v[(size_t) i] += (float) (0.12 / h * std::sin (juce::MathConstants<double>::twoPi * 200 * h * i / sr));
        for (int f = 0; f < numFx; ++f)
            for (int set = 0; set < 3; ++set)
            {
                Region r; r.id = 1; r.fx = f; r.start = 1; r.end = 2; for (int i = 0; i < 4; ++i) r.p[(size_t) i] = set == 0 ? info (f).p[i].def : set == 1 ? 0.0f : 1.0f; if (set) r.p[3] = 0.707f;
                auto c = render (r, v, sr, 120); const float mag = c->audio.getMagnitude (0, c->audio.getNumSamples());
                check (finite (c->audio) && mag > 0.01f && mag < 1.6f, juce::String (info (f).name) + " set " + juce::String (set) + " peak " + juce::String (mag, 2) + " from " + juce::String (c->offset / sr, 2) + " s, " + juce::String (c->audio.getNumSamples() / sr, 2) + " s long");
                r.start = 0; r.end = 0.01; render (r, v, sr, 120); r.end = 4; r.start = 3.99; render (r, v, sr, 120);
            }
        auto at = [&] (int fx, float pv) { Region r; r.fx = fx; r.start = 1; r.end = 2; for (int i = 0; i < 4; ++i) r.p[(size_t) i] = info (fx).p[i].def; r.p[0] = pv; r.p[3] = 0.707f; auto c = render (r, v, sr, 120); return pitchOf (std::vector<float> (c->audio.getReadPointer (0), c->audio.getReadPointer (0) + c->audio.getNumSamples()), sr); };
        double f = at (high, 1.0f); check (std::abs (f - 400) < 6, "High +12 st: 200 Hz became " + juce::String (f, 1) + " Hz (want 400)");
        f = at (deep, 1.0f); check (std::abs (f - 100) < 2, "Deep -12 st: 200 Hz became " + juce::String (f, 1) + " Hz (want 100)");
        f = at (deep, 4.0f / 11); check (std::abs (f - 149.8) < 3, "Deep -5 st: 200 Hz became " + juce::String (f, 1) + " Hz (want 149.8)");
        Region r; r.fx = swell; r.start = 1; r.end = 2; for (int i = 0; i < 4; ++i) r.p[(size_t) i] = info (swell).p[i].def; r.p[0] = 0.5f;
        auto c = render (r, v, sr, 120); const int q = (int) (sr * 0.25);
        check (c->offset == 0 && c->audio.getRMSLevel (0, 0, q) < 0.3f * c->audio.getRMSLevel (0, 3 * q, q), "Swell rises into the word");
        r.fx = stutter; r.p = { 3.0f / 7, 0.8f, 0.4f, 0.66f }; c = render (r, v, sr, 120);
        check (std::abs (c->offset + c->audio.getNumSamples() - 44100) <= 1 && c->audio.getNumSamples() == 22050, "Stutter 4 x 1/16 at 120 BPM ends exactly on the word");
        r.fx = throwFx; r.p = { 0.6f, 0.5f, 0.55f, 0.6f }; c = render (r, v, sr, 120); check (c->offset == 44100 + 22050, "Throw 1/4: first echo is one beat later");
    }

    std::cout << "processor" << std::endl;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "voice.wav")));
    juce::AudioBuffer<float> song (2, (int) rd->lengthInSamples); rd->read (&song, 0, song.getNumSamples(), 0, true, true);
    VoxProcessor p; Head h; p.setPlayHead (&h); p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512);
    juce::MidiBuffer mb;
    auto roll = [&] (juce::AudioProcessor& x, double startPpq, int samples, juce::AudioBuffer<float>* rec)
    {
        juce::Random rnd (3); int pos = 0; h.on = true;
        while (pos < samples)
        {
            const int n = juce::jmin (samples - pos, 1 + rnd.nextInt (512));     // FL Studio sends uneven block sizes
            juce::AudioBuffer<float> b (2, n); b.clear();
            for (int c = 0; c < 2; ++c) if (pos < song.getNumSamples()) b.copyFrom (c, 0, song, c, pos, juce::jmin (n, song.getNumSamples() - pos));
            h.ppq = startPpq + pos / sr * 2; x.processBlock (b, mb);
            if (rec) for (int c = 0; c < 2; ++c) rec->copyFrom (c, pos, b, c, 0, n);
            pos += n;
        }
        h.on = false; juce::AudioBuffer<float> b (2, 64); b.clear(); x.processBlock (b, mb);
    };
    p.arm(); roll (p, 34.0, song.getNumSamples(), nullptr); p.poll();        // starts mid-bar: bar 9, beat 3
    auto cap = p.capture();
    check (cap && cap->audio.getNumSamples() == song.getNumSamples(), "capture has every sample");
    { float d = 0; for (int i = 0; i < song.getNumSamples(); ++i) d = juce::jmax (d, std::abs (song.getSample (0, i) - cap->audio.getSample (0, i))); check (d == 0, "capture is bit-exact"); }
    check (cap->ppq == 34.0 && p.exportBar() == 9, "knows it began in bar 9");
    std::cout << "  words found: " << cap->words.size() << std::endl; for (auto& w : cap->words) std::cout << "    " << w.getStart() << " - " << w.getEnd() << std::endl;

    std::vector<Region> rs; const int order[] { swell, stutter, throwFx, deep, high, tape, doubler };
    for (size_t i = 0; i < 7 && i < cap->words.size(); ++i) { Region r; r.id = p.nextId(); r.fx = order[i]; r.start = cap->words[i].getStart(); r.end = cap->words[i].getEnd(); r.p = p.defaults[(size_t) r.fx]; r.replace = p.defaultReplace[(size_t) r.fx]; rs.push_back (r); }
    if (rs.size() > 5) { Region r = rs[4]; r.id = p.nextId(); r.fx = doubler; r.p = p.defaults[doubler]; r.replace = false; rs.push_back (r); }
    p.setRegions (rs, true); const auto t0 = juce::Time::getMillisecondCounterHiRes(); p.renderNow(); std::cout << "  rendered in " << juce::Time::getMillisecondCounterHiRes() - t0 << " ms" << std::endl;

    p.live = true; juce::AudioBuffer<float> liveOut (2, song.getNumSamples()); roll (p, 34.0, song.getNumSamples(), &liveOut); wav (out.getChildFile ("live.wav"), liveOut, sr);
    p.live = false; juce::AudioBuffer<float> through (2, song.getNumSamples()); roll (p, 34.0, song.getNumSamples(), &through);
    { float d = 0; for (int i = 0; i < song.getNumSamples(); ++i) d = juce::jmax (d, std::abs (song.getSample (0, i) - through.getSample (0, i))); check (d == 0, "vocal passes through untouched when Live is off"); }

    auto dir = out.getChildFile ("stems"); dir.deleteRecursively(); juce::AudioBuffer<float> sum; std::set<juce::int64> lens;
    for (int f = -1; f < numFx; ++f)
    {
        auto file = p.exportStem (f, dir); if (file == juce::File()) continue;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file)); juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true);
        lens.insert (r->lengthInSamples); if (sum.getNumSamples() == 0) { sum.makeCopyOf (b); } else for (int c = 0; c < 2; ++c) sum.addFrom (c, 0, b, c, 0, b.getNumSamples());
    }
    check (lens.size() == 1, "all exported files are the same length");
    { const int pad = (int) sr; float d = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < song.getNumSamples(); ++i) d = juce::jmax (d, std::abs (sum.getSample (c, pad + i) - liveOut.getSample (c, i))); check (d < 1.0e-3f, "exported files summed at bar 9 equal what Live plays (max difference " + juce::String (d, 6) + ")"); }

    juce::MemoryBlock st; p.getStateInformation (st);
    { VoxProcessor q; q.setStateInformation (st.getData(), (int) st.getSize()); check (q.capture() && q.capture()->audio.getNumSamples() == cap->audio.getNumSamples() && q.regions().size() == rs.size() && q.regions()[2].fx == rs[2].fx, "project save and reload keeps vocal and paint (" + juce::String ((int) st.getSize() / 1024) + " KB)");
      q.setRateAndBufferSizeDetails (48000, 512); q.prepareToPlay (48000, 512); check (std::abs (q.capture()->seconds() - cap->seconds()) < 0.001 && q.capture()->sr == 48000, "follows a sample rate change");
      q.setStateInformation ("junk", 4); }
    p.undo(); check (p.regions().empty(), "undo"); p.redo(); check (p.regions().size() == rs.size(), "redo");

    std::cout << "window" << std::endl;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->addToDesktop (0); ed->setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (600); shot (*ed, out.getChildFile ("ui_full.png"));
    { auto* pn = ed->getChildComponent (0); auto* wv = pn->getChildComponent (0); auto src = juce::Desktop::getInstance().getMainMouseSource();
      auto ev = [&] (float x, float y, float dx) { return juce::MouseEvent (src, { x, y }, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, wv, wv, juce::Time(), { dx, y }, juce::Time(), 1, x != dx); };
      const float per = (float) (wv->getWidth() / cap->seconds()); auto& w = cap->words[1]; const float cx = (float) (w.getStart() + w.getLength() / 2) * per; const auto before = p.regions().size();
      wv->mouseDown (ev (cx, 120, cx)); wv->mouseUp (ev (cx, 120, cx)); auto now = p.regions(); check (now.size() == before + 1 && std::abs (now.back().start - w.getStart()) < 0.001 && now.back().fx == swell, "clicking a word paints that word");
      juce::MessageManager::getInstance()->runDispatchLoopUntil (300); shot (*ed, out.getChildFile ("ui_edit.png"));
      const float a = (float) cap->words[5].getStart() * per, b = (float) cap->words[6].getEnd() * per; wv->mouseDown (ev (a, 120, a)); wv->mouseDrag (ev (b, 120, a)); wv->mouseUp (ev (b, 120, a)); check (p.regions().size() == before + 2, "dragging paints across words"); p.undo(); p.undo(); check (p.regions().size() == before, "undo removes the strokes"); }
    {   // how long one full redraw takes, at rest and while zooming
        auto* wv = ed->getChildComponent (0)->getChildComponent (0); juce::Image im (juce::Image::ARGB, 1080, 690, true); double a = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 60; ++i) { juce::Graphics g (im); wv->paintEntireComponent (g, true); } std::cout << "  waveform frame at rest: " << juce::String ((juce::Time::getMillisecondCounterHiRes() - a) / 60, 2) << " ms" << std::endl;
        juce::MouseWheelDetails d {}; d.deltaY = 0.8f; auto src = juce::Desktop::getInstance().getMainMouseSource();
        wv->mouseWheelMove (juce::MouseEvent (src, { 300, 120 }, {}, 0, 0, 0, 0, 0, wv, wv, juce::Time(), { 300, 120 }, juce::Time(), 1, false), d);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (900); shot (*ed, out.getChildFile ("ui_zoom.png"));
        a = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 30; ++i) { wv->setSize (1040, i & 1 ? 292 : 291); juce::Graphics g (im); wv->paintEntireComponent (g, true); } wv->setSize (1040, 292);
        std::cout << "  waveform frame while zooming: " << juce::String ((juce::Time::getMillisecondCounterHiRes() - a) / 30, 2) << " ms" << std::endl;
    }
    ed->setSize (756, 483); juce::MessageManager::getInstance()->runDispatchLoopUntil (100); shot (*ed, out.getChildFile ("ui_small.png")); ed.reset();
    { VoxProcessor e; std::unique_ptr<juce::AudioProcessorEditor> x (e.createEditor()); shot (*x, out.getChildFile ("ui_empty.png")); }

    std::cout << "updater" << std::endl;
    check (Updater::isNewer ("v1.10.0", "1.9.3") && ! Updater::isNewer ("v1.1.0", "1.1.0") && ! Updater::isNewer ("1.0.9", "1.1.0") && ! Updater::isNewer ("", "1.1.0"), "compares versions");
    for (juce::String kind : { "good", "tampered", "wronghost", "old", "missing" })          // served by Tests/fake_github.py
    {
        juce::SharedResourcePointer<Updater> keep; Updater u; juce::File got; const juce::String base ("http://127.0.0.1:8765/");
        u.api = base + kind; u.trusted = base + "download/"; u.stamp = out.getChildFile ("stamp"); u.stamp.deleteFile(); u.launch = [&] (const juce::File& f) { got = f; return true; };
        u.check (true); juce::MessageManager::getInstance()->runDispatchLoopUntil (900); const bool offered = u.state() == Updater::available;
        u.install(); juce::MessageManager::getInstance()->runDispatchLoopUntil (900);
        if (kind == "good") check (offered && u.version() == "9.2.0" && u.state() == Updater::launched && got.getSize() == 300000, "finds, downloads and opens a new version");
        else if (kind == "tampered") check (offered && u.state() == Updater::failed && got == juce::File(), "refuses a file that does not match its checksum");
        else check (! offered && got == juce::File(), "ignores: " + kind);
    }
    {
        juce::SharedResourcePointer<Updater> u; const juce::String base ("http://127.0.0.1:8765/"); u->api = base + "good"; u->trusted = base + "download/"; u->stamp = out.getChildFile ("stamp"); u->launch = [] (const juce::File&) { return true; };
        VoxProcessor e; std::unique_ptr<juce::AudioProcessorEditor> x (e.createEditor()); x->addToDesktop (0); x->setVisible (true); u->check (true); juce::MessageManager::getInstance()->runDispatchLoopUntil (1200); shot (*x, out.getChildFile ("ui_update.png"));
    }
    if (argc > 2)
    {
        std::cout << "built plugin" << std::endl; juce::VST3PluginFormat vst; juce::OwnedArray<juce::PluginDescription> found;
        vst.findAllTypesForFile (found, juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).getFullPathName()); check (found.size() == 1, "vst3 scans");
        if (found.size())
        {
            std::cout << "  " << found[0]->name << " / " << found[0]->manufacturerName << " / " << found[0]->category << std::endl; juce::String err;
            auto inst = vst.createInstanceFromDescription (*found[0], sr, 512, err); check (inst != nullptr, "vst3 loads " + err);
            if (inst)
            {
                inst->setPlayHead (&h); inst->prepareToPlay (sr, 512); juce::AudioBuffer<float> o (2, song.getNumSamples()); roll (*inst, 0, song.getNumSamples(), &o);
                check (std::abs (o.getMagnitude (0, o.getNumSamples()) - song.getMagnitude (0, song.getNumSamples())) < 1e-6f, "vst3 passes audio");
                for (int k = 0; k < 3; ++k) { std::unique_ptr<juce::AudioProcessorEditor> x (inst->createEditor()); if (k == 0) check (x != nullptr, "vst3 window opens"); x->addToDesktop (0); x->setVisible (true); juce::MessageManager::getInstance()->runDispatchLoopUntil (250); }
                juce::MemoryBlock m; inst->getStateInformation (m); inst->setStateInformation (m.getData(), (int) m.getSize()); inst->releaseResources();
            }
        }
    }
    std::cout << (fails ? "FAILURES: " + juce::String (fails) : juce::String ("ALL PASSED")) << std::endl; return fails;
}
