#include "Processor.h"
using namespace brush;

void Capture::analyse()
{
    const int n = audio.getNumSamples();
    mono.resize ((size_t) n);
    for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (audio.getSample (0, i) + audio.getSample (1, i));
    peaks.assign ((size_t) (n / 256 + 1), 0.0f);
    for (int i = 0; i < n; ++i) peaks[(size_t) (i / 256)] = juce::jmax (peaks[(size_t) (i / 256)], std::abs (mono[(size_t) i]));
    words = findWords (mono, sr);
}

float Playlist::dryAt (juce::int64 pos) const
{
    float g = 1.0f;
    const float f = (float) (cap->sr * 0.005);
    for (auto& h : holes)
    {
        const float d = pos < h.getStart() ? (float) (h.getStart() - pos) : pos >= h.getEnd() ? (float) (pos - h.getEnd()) : 0.0f;
        g = juce::jmin (g, d / f);
    }
    return g;
}

VoxProcessor::VoxProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      Thread ("DKC Vox render")
{
    for (int f = 0; f < numFx; ++f)
    {
        for (int i = 0; i < 4; ++i) defaults[(size_t) f][(size_t) i] = info (f).p[i].def;
        defaultReplace[(size_t) f] = info (f).replaces;
    }
    recPeaks.assign ((size_t) (maxSeconds * 192000 / 256 / 4) + 16, 0.0f);
    startThread (juce::Thread::Priority::normal);
}
VoxProcessor::~VoxProcessor() { signalThreadShouldExit(); notify(); stopThread (20000); }

//==============================================================================
void VoxProcessor::arm()
{
    stopPlay();
    state = idle;
    const juce::ScopedLock sl (getCallbackLock());
    captureDone = false;
    recRate = currentRate();
    rec.setSize (2, (int) (recRate * maxSeconds), false, false, true);
    recPos = 0; recPeakCount = 0; peakHold = 0; peakFill = 0;
    state = armed;
}

void VoxProcessor::stopCapture()
{
    if (state == armed) state = idle;
    else if (state == recording) { const juce::ScopedLock sl (getCallbackLock()); state = idle; captureDone = true; }
}

void VoxProcessor::poll()
{
    if (! captureDone.exchange (false)) return;
    const int n = recPos.load();
    if (n < 2048) return;
    auto c = std::make_shared<Capture>();
    c->audio.setSize (2, n);
    for (int ch = 0; ch < 2; ++ch) c->audio.copyFrom (ch, 0, rec, ch, 0, n);
    rec.setSize (2, 1);
    c->sr = recRate; c->bpm = recBpm; c->ppq = recPpq; c->beatsPerBar = recBeats; c->beatsPerBarQ = recBarQ;
    c->analyse();
    setCapture (c);
}

std::shared_ptr<const Capture> VoxProcessor::capture() const { const juce::ScopedLock sl (model); return cap; }

void VoxProcessor::setCapture (std::shared_ptr<Capture> c)
{
    juce::MemoryBlock flac;
    {
        juce::FlacAudioFormat f;
        auto* out = new juce::MemoryOutputStream (flac, false);
        const double sr = c->sr;
        if (std::unique_ptr<juce::AudioFormatWriter> w { f.createWriterFor (out, sr, 2, 24, {}, 4) })
            w->writeFromAudioSampleBuffer (c->audio, 0, c->audio.getNumSamples());
        else delete out;
    }
    stopPlay();
    {
        const juce::ScopedLock sl (model);
        cap = c; savedAudio = std::move (flac);
        regs.clear(); undoStack.clear(); redoStack.clear();
    }
    previewPos = 0;
    requestRender();
    sendChangeMessage();
}

std::vector<Region> VoxProcessor::regions() const { const juce::ScopedLock sl (model); return regs; }

void VoxProcessor::setRegions (std::vector<Region> r, bool undoable)
{
    {
        const juce::ScopedLock sl (model);
        if (undoable) { undoStack.push_back (regs); if (undoStack.size() > 100) undoStack.erase (undoStack.begin()); redoStack.clear(); }
        regs = std::move (r);
    }
    requestRender(); sendChangeMessage();
}
void VoxProcessor::undo()
{
    if (undoStack.empty()) return;
    { const juce::ScopedLock sl (model); redoStack.push_back (regs); regs = undoStack.back(); undoStack.pop_back(); }
    requestRender(); sendChangeMessage();
}
void VoxProcessor::redo()
{
    if (redoStack.empty()) return;
    { const juce::ScopedLock sl (model); undoStack.push_back (regs); regs = redoStack.back(); redoStack.pop_back(); }
    requestRender(); sendChangeMessage();
}

//==============================================================================
void VoxProcessor::requestRender() { ++pending; notify(); }

void VoxProcessor::run()
{
    while (! threadShouldExit())
    {
        const int seen = pending.load();
        if (seen == 0) { wait (-1); continue; }
        renderNow();
        pending -= seen;
        sendChangeMessage();
    }
}

void VoxProcessor::renderNow() { const juce::ScopedLock sl (renderLock); publish (build()); }

std::shared_ptr<Playlist> VoxProcessor::build()
{
    auto p = std::make_shared<Playlist>();
    std::vector<Region> r;
    { const juce::ScopedLock sl (model); p->cap = cap; r = regs; }
    if (p->cap == nullptr) { cache.clear(); return p; }
    const auto& c = *p->cap;
    std::map<juce::String, std::shared_ptr<Clip>> keep;
    for (auto& g : r)
    {
        juce::String key;
        key << (juce::int64) (juce::pointer_sized_int) p->cap.get() << "/" << g.id << "/" << g.fx << "/" << juce::String (g.start, 6) << "/" << juce::String (g.end, 6);
        for (auto v : g.p) key << "/" << juce::String (v, 5);
        auto it = cache.find (key);
        auto clip = it != cache.end() ? it->second : render (g, c.mono, c.sr, c.bpm);
        keep[key] = clip;
        p->clips.push_back (clip);
        if (g.replace) p->holes.push_back ({ (juce::int64) (g.start * c.sr), (juce::int64) (g.end * c.sr) });
    }
    cache = std::move (keep);
    return p;
}

void VoxProcessor::publish (std::shared_ptr<Playlist> p)
{
    const juce::SpinLock::ScopedLockType sl (swap);
    std::swap (list, p);                                // the old one is freed here, not on the audio thread
}

void VoxProcessor::play (double from, int soloId)
{
    auto c = capture();
    if (c == nullptr) return;
    solo = soloId;
    previewPos = (juce::int64) (juce::jlimit (0.0, c->seconds(), from) * c->sr);
    previewing = true;
}

//==============================================================================
void VoxProcessor::matchRate()                          // keeps the capture at the project's sample rate
{
    auto c = capture();
    const double sr = currentRate();
    if (c == nullptr || std::abs (c->sr - sr) < 0.5) return;
    auto n = std::make_shared<Capture> (*c);
    const double ratio = c->sr / sr;
    const int len = (int) (c->audio.getNumSamples() / ratio);
    n->audio.setSize (2, len);
    for (int ch = 0; ch < 2; ++ch)
    {
        const std::vector<float> s (c->audio.getReadPointer (ch), c->audio.getReadPointer (ch) + c->audio.getNumSamples());
        auto* d = n->audio.getWritePointer (ch);
        for (int i = 0; i < len; ++i) d[i] = sincRead (s, i * ratio, juce::jmin (1.0, 1.0 / ratio) * 0.97);
    }
    n->sr = sr;
    n->analyse();
    { const juce::ScopedLock sl (model); cap = n; }
    previewPos = 0;
    renderNow();
    sendChangeMessage();
}

void VoxProcessor::prepareToPlay (double sr, int)
{
    if (std::abs (sr - rate.load()) > 0.5 && state != idle) state = idle;
    rate = sr;
    livePos = -1;
    matchRate();
}

bool VoxProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == l.getMainInputChannelSet() && (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono());
}

void VoxProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buf.getNumSamples(), chans = juce::jmin (2, getTotalNumInputChannels(), buf.getNumChannels());
    if (n == 0 || chans == 0) return;
    const double sr = rate.load();

    bool rolling = false, hasPpq = false;
    double ppq = 0, tempo = bpm.load(), barQ = 4;
    int beats = 4;
    if (auto* h = getPlayHead())
        if (auto p = h->getPosition())
        {
            rolling = p->getIsPlaying();
            if (auto b = p->getBpm()) if (*b > 1) { tempo = *b; bpm = tempo; }
            if (auto q = p->getPpqPosition()) { ppq = *q; hasPpq = true; }
            if (auto t = p->getTimeSignature()) if (t->denominator > 0 && t->numerator > 0) { beats = t->numerator; barQ = t->numerator * 4.0 / t->denominator; }
        }
    const double perSample = tempo / 60.0 / sr;

    // ---- capture: starts with the song and stops with it (or when the song loops back)
    if (state == armed && rolling)
    {
        recBpm = tempo; recPpq = ppq; recHost = hasPpq; recBeats = beats; recBarQ = barQ; expectPpq = ppq;
        state = recording;
    }
    if (state == recording)
    {
        const bool jumped = recHost && std::abs (ppq - expectPpq) > 0.25;
        const int at = recPos.load(), count = juce::jmin (n, rec.getNumSamples() - at);
        if (! rolling || jumped || count <= 0) { state = idle; captureDone = true; }
        else
        {
            for (int c = 0; c < 2; ++c) rec.copyFrom (c, at, buf, juce::jmin (c, chans - 1), 0, count);
            float top = 0;
            for (int i = 0; i < count; ++i)
            {
                const float a = std::abs (buf.getSample (0, i));
                top = juce::jmax (top, a); peakHold = juce::jmax (peakHold, a);
                if (++peakFill == 1024)
                {
                    const int k = recPeakCount.load();
                    if (k < (int) recPeaks.size()) { recPeaks[(size_t) k] = peakHold; recPeakCount = k + 1; }
                    peakHold = 0; peakFill = 0;
                }
            }
            recLevel = top;
            recPos = at + count;
            expectPpq = ppq + n * perSample;
        }
    }

    // ---- playback
    const juce::SpinLock::ScopedTryLockType sl (swap);
    if (! sl.isLocked() || list == nullptr || list->cap == nullptr) { liveHead = -1; return; }
    const auto& pl = *list;
    const auto total = (juce::int64) pl.cap->audio.getNumSamples();

    auto addClips = [&] (juce::int64 pos, int only)
    {
        for (auto& c : pl.clips)
        {
            if (only >= 0 && c->id != only) continue;
            const auto a = juce::jmax (pos, c->offset), b = juce::jmin (pos + n, c->offset + c->audio.getNumSamples());
            if (b <= a) continue;
            if (chans == 1)
                for (int s = 0; s < 2; ++s) buf.addFrom (0, (int) (a - pos), c->audio, s, (int) (a - c->offset), (int) (b - a), 0.5f);
            else
                for (int s = 0; s < 2; ++s) buf.addFrom (s, (int) (a - pos), c->audio, s, (int) (a - c->offset), (int) (b - a));
        }
    };

    if (previewing)
    {
        const auto pos = previewPos.load();
        const int only = solo.load();
        juce::int64 end = total;
        for (auto& c : pl.clips) if (only < 0 || c->id == only) end = juce::jmax (only < 0 ? end : (juce::int64) 0, c->offset + c->audio.getNumSamples());
        buf.clear();
        if (only < 0)
            for (int i = 0; i < n && pos + i < total; ++i)
            {
                const float g = pos + i >= 0 ? pl.dryAt (pos + i) : 0.0f;
                for (int c = 0; c < chans; ++c) buf.setSample (c, i, pl.cap->audio.getSample (c, (int) (pos + i)) * g);
            }
        addClips (pos, only);
        auto want = pos;
        previewPos.compare_exchange_strong (want, pos + n);
        if (pos + n >= end) previewing = false;
        liveHead = -1; livePos = -1;
    }
    else if (rolling && hasPpq && state == idle)
    {
        const auto target = (juce::int64) std::llround ((ppq - pl.cap->ppq) * 60.0 / tempo * sr);
        if (livePos < 0 || std::abs (livePos - target) > 64) livePos = target;    // ride out rounding between blocks
        liveHead = (double) livePos / sr;
        if (live && std::abs (tempo - pl.cap->bpm) < 0.01)
        {
            if (! pl.holes.empty())
                for (int i = 0; i < n; ++i)
                {
                    const float g = pl.dryAt (livePos + i);
                    if (g < 1.0f) for (int c = 0; c < chans; ++c) buf.setSample (c, i, buf.getSample (c, i) * g);
                }
            addClips (livePos, -1);
        }
        livePos += n;
    }
    else { livePos = -1; liveHead = -1; }
}

//==============================================================================
double VoxProcessor::exportBar() const
{
    auto c = capture();
    return c == nullptr ? 1 : std::floor (juce::jmax (0.0, c->ppq) / c->beatsPerBarQ + 1.0e-6) + 1;
}

juce::File VoxProcessor::newExportFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("DKC LAB").getChildFile ("Vox Effect").getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
}

juce::File VoxProcessor::exportStem (int fx, const juce::File& folder)
{
    std::shared_ptr<Playlist> p;
    { const juce::ScopedLock sl (renderLock); p = build(); publish (p); }
    if (p->cap == nullptr) return {};
    const auto& c = *p->cap;

    // Every file begins on the bar line at or before the capture, so it snaps into place in the Playlist.
    const double intoBar = juce::jmax (0.0, c.ppq) - (exportBar() - 1) * c.beatsPerBarQ;
    const auto pad = (juce::int64) std::llround (intoBar * 60.0 / c.bpm * c.sr);
    const auto total = (juce::int64) c.audio.getNumSamples();
    juce::int64 end = total;
    for (auto& k : p->clips) end = juce::jmax (end, k->offset + k->audio.getNumSamples());   // one length for all files

    juce::AudioBuffer<float> out (2, (int) (pad + end));
    out.clear();
    bool any = fx < 0;
    if (fx < 0)
        for (juce::int64 i = 0; i < total; ++i)
        {
            const float g = p->dryAt (i);
            for (int s = 0; s < 2; ++s) out.setSample (s, (int) (pad + i), c.audio.getSample (s, (int) i) * g);
        }
    for (auto& k : p->clips)
        if (k->fx == fx)
        {
            any = true;
            for (int s = 0; s < 2; ++s) out.addFrom (s, (int) (pad + k->offset), k->audio, s, 0, k->audio.getNumSamples());
        }
    if (! any || ! folder.createDirectory()) return {};

    auto file = folder.getChildFile (juce::String (fx < 0 ? "Vocal" : info (fx).name) + " bar " + juce::String ((int) exportBar()) + ".wav");
    file.deleteFile();
    auto stream = file.createOutputStream();
    if (stream == nullptr) return {};
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (stream.get(), c.sr, 2, 32, {}, 0));
    if (w == nullptr) return {};
    stream.release();
    return w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples()) ? file : juce::File();
}

//==============================================================================
void VoxProcessor::getStateInformation (juce::MemoryBlock& mb)
{
    const juce::ScopedLock sl (model);
    juce::ValueTree t ("vox");
    t.setProperty ("live", live.load(), nullptr);
    for (int f = 0; f < numFx; ++f)
    {
        juce::ValueTree d ("brush");
        for (int i = 0; i < 4; ++i) d.setProperty ("p" + juce::String (i), defaults[(size_t) f][(size_t) i], nullptr);
        d.setProperty ("rep", defaultReplace[(size_t) f], nullptr);
        t.appendChild (d, nullptr);
    }
    if (cap != nullptr)
    {
        t.setProperty ("bpm", cap->bpm, nullptr); t.setProperty ("ppq", cap->ppq, nullptr);
        t.setProperty ("beats", cap->beatsPerBar, nullptr); t.setProperty ("barq", cap->beatsPerBarQ, nullptr);
        t.setProperty ("audio", juce::var (savedAudio), nullptr);
        for (auto& r : regs)
        {
            juce::ValueTree g ("word");
            g.setProperty ("fx", r.fx, nullptr); g.setProperty ("a", r.start, nullptr); g.setProperty ("b", r.end, nullptr); g.setProperty ("rep", r.replace, nullptr);
            for (int i = 0; i < 4; ++i) g.setProperty ("p" + juce::String (i), r.p[(size_t) i], nullptr);
            t.appendChild (g, nullptr);
        }
    }
    juce::MemoryOutputStream out (mb, false);
    t.writeToStream (out);
}

void VoxProcessor::setStateInformation (const void* data, int size)
{
    auto t = juce::ValueTree::readFromData (data, (size_t) size);
    if (! t.hasType ("vox")) return;
    live = (bool) t["live"];
    std::shared_ptr<Capture> c;
    juce::MemoryBlock blob;
    if (auto* b = t["audio"].getBinaryData())
    {
        blob = *b;
        juce::FlacAudioFormat f;
        if (std::unique_ptr<juce::AudioFormatReader> r { f.createReaderFor (new juce::MemoryInputStream (blob, false), true) })
            if (r->lengthInSamples > 0 && r->lengthInSamples < (juce::int64) (r->sampleRate * (maxSeconds + 1)))
            {
                c = std::make_shared<Capture>();
                c->audio.setSize (2, (int) r->lengthInSamples);
                r->read (&c->audio, 0, (int) r->lengthInSamples, 0, true, true);
                c->sr = r->sampleRate; c->bpm = t.getProperty ("bpm", 140.0); c->ppq = t["ppq"];
                c->beatsPerBar = t.getProperty ("beats", 4); c->beatsPerBarQ = juce::jmax (0.25, (double) t.getProperty ("barq", 4.0));
                c->analyse();
            }
    }
    std::vector<Region> r;
    int f = 0;
    for (auto g : t)
        if (g.hasType ("brush") && f < numFx)
        {
            for (int i = 0; i < 4; ++i) defaults[(size_t) f][(size_t) i] = juce::jlimit (0.0f, 1.0f, (float) g["p" + juce::String (i)]);
            defaultReplace[(size_t) f++] = (bool) g["rep"];
        }
        else if (g.hasType ("word") && c != nullptr)
        {
            Region x; x.id = nextId(); x.fx = juce::jlimit (0, (int) numFx - 1, (int) g["fx"]);
            x.start = juce::jlimit (0.0, c->seconds(), (double) g["a"]); x.end = juce::jlimit (x.start, c->seconds(), (double) g["b"]); x.replace = (bool) g["rep"];
            for (int i = 0; i < 4; ++i) x.p[(size_t) i] = juce::jlimit (0.0f, 1.0f, (float) g["p" + juce::String (i)]);
            r.push_back (x);
        }
    stopPlay();
    { const juce::ScopedLock sl (model); cap = c; savedAudio = blob; regs = r; undoStack.clear(); redoStack.clear(); }
    if (getSampleRate() > 0) matchRate();
    requestRender(); sendChangeMessage();
}

#ifndef VOX_TEST
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VoxProcessor(); }
#endif
