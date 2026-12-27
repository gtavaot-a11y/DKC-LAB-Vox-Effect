#pragma once
// Looks for a newer release on GitHub, and installs it only when the user clicks Update.
#include <juce_events/juce_events.h>
#include <juce_cryptography/juce_cryptography.h>

class Updater : public juce::ChangeBroadcaster, private juce::Thread
{
public:
    enum State { idle, available, downloading, launched, failed };
    juce::String api { "https://api.github.com/repos/" VOX_REPO "/releases/latest" }, trusted { "https://github.com/" VOX_REPO "/releases/download/" };
    juce::File stamp { juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("DKC LAB/Vox Effect/last-update-check") };
    std::function<bool (const juce::File&)> launch = [] (const juce::File& f) { return f.startAsProcess(); };

    Updater() : Thread ("DKC Vox update") {}
    ~Updater() override
    {
        signalThreadShouldExit();
        { const juce::ScopedLock sl (lock); if (stream != nullptr) stream->cancel(); }
        stopThread (15000);
    }

    State state() const          { return (State) st.load(); }
    int percent() const          { return pc.load(); }
    juce::String version() const { const juce::ScopedLock sl (lock); return found; }

    void check (bool force = false)                    // quiet, and at most twice a day unless an update is waiting
    {
        if (isThreadRunning() || st != idle) return;
        if (! force && stamp.existsAsFile() && juce::Time::getCurrentTime() - stamp.getLastModificationTime() < juce::RelativeTime::hours (12) && stamp.loadFileAsString().trim() == VOX_VERSION) return;
        installing = false; startThread (juce::Thread::Priority::low);
    }
    void install()
    {
        if (isThreadRunning() || (st != available && st != failed)) return;
       #if JUCE_WINDOWS
        installing = true; pc = 0; set (downloading); startThread();
       #else
        juce::URL ("https://github.com/" VOX_REPO "/releases/latest").launchInDefaultBrowser();
       #endif
    }

    static bool isNewer (const juce::String& a, const juce::String& b)
    {
        auto x = juce::StringArray::fromTokens (a.trimCharactersAtStart ("vV"), ".", ""), y = juce::StringArray::fromTokens (b.trimCharactersAtStart ("vV"), ".", "");
        for (int i = 0; i < 3; ++i) if (x[i].getIntValue() != y[i].getIntValue()) return x[i].getIntValue() > y[i].getIntValue();
        return false;
    }

private:
    void set (State s) { st = s; sendChangeMessage(); }

    bool fetch (const juce::String& address, juce::OutputStream& out, juce::int64 limit, juce::int64 expected)
    {
        auto s = std::make_unique<juce::WebInputStream> (juce::URL (address), false);
        s->withConnectionTimeout (8000).withExtraHeaders ("User-Agent: DKC-LAB-Vox-Effect\r\nAccept: application/vnd.github+json, application/octet-stream");
        { const juce::ScopedLock sl (lock); stream = s.get(); }
        bool ok = ! threadShouldExit() && s->connect (nullptr) && s->getStatusCode() == 200;
        juce::int64 total = 0; juce::HeapBlock<char> buf (65536);
        while (ok && ! threadShouldExit())
        {
            const int n = s->read (buf, 65536); if (n <= 0) break;
            total += n; ok = total <= limit && out.write (buf, (size_t) n);
            if (expected > 0) { const int q = (int) (total * 100 / expected); if (q != pc.exchange (q)) sendChangeMessage(); }
        }
        { const juce::ScopedLock sl (lock); stream = nullptr; }
        return ok && ! threadShouldExit() && (expected <= 0 || total == expected);
    }

    void run() override
    {
        if (! installing)
        {
            juce::MemoryOutputStream mo; if (! fetch (api, mo, 2000000, 0)) return;     // offline, or no release yet: try again next time
            stamp.getParentDirectory().createDirectory(); stamp.replaceWithText (VOX_VERSION);
            const auto j = juce::JSON::parse (mo.toString()); const auto tag = j["tag_name"].toString();
            if (! isNewer (tag, VOX_VERSION)) return;
            if (auto* a = j["assets"].getArray())
                for (auto& x : *a)
                    if (x["name"].toString() == "DKC-LAB-Vox-Effect-Setup.exe" && x["browser_download_url"].toString().startsWith (trusted) && x["digest"].toString().startsWith ("sha256:"))
                    {
                        { const juce::ScopedLock sl (lock); found = tag.trimCharactersAtStart ("vV"); link = x["browser_download_url"].toString(); hash = x["digest"].toString().fromFirstOccurrenceOf (":", false, false); size = (juce::int64) x["size"]; }
                        stamp.deleteFile(); set (available); return;
                    }
            return;
        }
        // The file must be exactly the one GitHub lists for the release, or it is thrown away.
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("DKC LAB Update"); dir.createDirectory();
        const auto file = dir.getChildFile ("DKC-LAB-Vox-Effect-Setup.exe"); file.deleteFile(); bool ok = false;
        { juce::FileOutputStream o (file); ok = o.openedOk() && size > 0 && fetch (link, o, 200000000, size); }
        if (threadShouldExit()) return;
        ok = ok && juce::SHA256 (file).toHexString().equalsIgnoreCase (hash);
        if (! ok) { file.deleteFile(); set (failed); return; }
        set (launch (file) ? launched : failed);
    }

    juce::CriticalSection lock; juce::WebInputStream* stream = nullptr; juce::String found, link, hash; juce::int64 size = 0;
    std::atomic<int> st { idle }, pc { 0 }; std::atomic<bool> installing { false };
};
