#include "Library.h"
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

#if JUCE_MAC || JUCE_IOS || JUCE_LINUX
 #include <fcntl.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
 #define OO_MMAP 1
#else
 #define OO_MMAP 0
#endif

namespace oo
{
// ---------------------------------------------------------------- warm-up thread
class Library::Warmer : public juce::Thread
{
public:
    explicit Warmer (Library& l) : juce::Thread ("Overture Orchestra warm-up"), lib (l) {}
    ~Warmer() override { stopThread (2000); }

    void push (int s)
    {
        const juce::SpinLock::ScopedLockType sl (pushLock);   // several plug-in instances may push at once
        int a, b, c, d;
        fifo.prepareToWrite (1, a, b, c, d);
        if (b > 0) queue[(size_t) a] = s;
        else if (d > 0) queue[(size_t) c] = s;
        fifo.finishedWrite (b + d);
    }

    void run() override
    {
        // First the start of every sample (so the first note of any instrument starts cleanly)...
        for (auto& s : lib.samples)
        {
            if (threadShouldExit()) return;
            touch (*s, (int64_t) (s->rate * 0.6));
            drain();
        }
        // ...then, while playing, the whole of each sample a voice starts reading.
        while (! threadShouldExit())
        {
            wait (10);
            drain();
        }
    }

private:
    Library& lib;
    juce::AbstractFifo fifo { 4096 };
    std::array<int, 4096> queue {};
    volatile uint8_t sink = 0;
    juce::SpinLock pushLock;

    void touch (const Sample& s, int64_t frames)
    {
        auto* p = reinterpret_cast<const uint8_t*> (s.data);
        const auto bytes = (size_t) juce::jmin (frames, s.frames) * 4;
        uint8_t acc = 0;
        for (size_t i = 0; i < bytes; i += 4096) acc ^= p[i];
        if (bytes > 0) acc ^= p[bytes - 1];
        sink = sink ^ acc;
    }

    void drain()
    {
        int a, b, c, d;
        fifo.prepareToRead (fifo.getNumReady(), a, b, c, d);
        auto one = [this] (int idx)
        {
            if (idx < 0 || idx >= (int) lib.samples.size()) return;
            auto& s = *lib.samples[(size_t) idx];
            if (s.warmed.exchange (true)) return;
            touch (s, s.frames);
        };
        for (int i = 0; i < b; ++i) one (queue[(size_t) (a + i)]);
        for (int i = 0; i < d; ++i) one (queue[(size_t) (c + i)]);
        fifo.finishedRead (b + d);
    }
};

// ---------------------------------------------------------------- shared instance
std::shared_ptr<Library> Library::get()
{
    static std::mutex m;
    static std::weak_ptr<Library> shared;
    std::lock_guard<std::mutex> lock (m);
    if (auto l = shared.lock()) return l;
    auto l = std::make_shared<Library> (findSamplesFolder());
    shared = l;
    return l;
}

juce::File Library::findSamplesFolder()
{
    juce::Array<juce::File> tries;
    auto env = juce::SystemStats::getEnvironmentVariable ("OVERTURE_ORCHESTRA_SAMPLES", {});
    if (env.isNotEmpty()) tries.add (juce::File (env));

    // Inside the app (iPhone/iPad: the app and the AUv3 inside it; Mac: next to the app's resources).
    for (auto f = juce::File::getSpecialLocation (juce::File::currentExecutableFile); f.exists() && ! f.isRoot();
         f = f.getParentDirectory())
    {
        if (f.hasFileExtension ("app") || f.hasFileExtension ("appex") || f.hasFileExtension ("component")
            || f.hasFileExtension ("vst3"))
        {
            tries.add (f.getChildFile ("Samples"));
            tries.add (f.getChildFile ("Contents/Resources/Samples"));
        }
    }
    auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    tries.add (music.getChildFile ("Overture Orchestra/Samples"));
    tries.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Music/Overture Orchestra/Samples"));
    tries.add (juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory).getChildFile ("Overture Orchestra/Samples"));

    for (auto& t : tries)
        if (t.getChildFile ("orchestra.json").existsAsFile())
            return t;
    return music.getChildFile ("Overture Orchestra/Samples");
}

bool Library::mapFile (const juce::File& f, Sample& s)
{
    const uint8_t* base = nullptr;
    size_t size = 0;
#if OO_MMAP
    const int fd = ::open (f.getFullPathName().toRawUTF8(), O_RDONLY);
    if (fd < 0) return false;
    struct stat st {};
    if (fstat (fd, &st) != 0 || st.st_size < 44) { ::close (fd); return false; }
    size = (size_t) st.st_size;
    void* p = mmap (nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    ::close (fd);                                   // the mapping stays valid; no file handle is kept open
    if (p == MAP_FAILED) return false;
    base = (const uint8_t*) p;
    s.mapBase = p;
    s.mapSize = size;
#else
    auto* block = new juce::MemoryBlock();
    if (! f.loadFileAsData (*block)) { delete block; return false; }
    base = (const uint8_t*) block->getData();
    size = block->getSize();
    s.mapBase = block;
    s.mapSize = 0;
#endif
    auto u32 = [&] (size_t o) { return (uint32_t) base[o] | ((uint32_t) base[o + 1] << 8) | ((uint32_t) base[o + 2] << 16) | ((uint32_t) base[o + 3] << 24); };
    auto u16 = [&] (size_t o) { return (uint16_t) (base[o] | (base[o + 1] << 8)); };
    if (memcmp (base, "RIFF", 4) != 0 || memcmp (base + 8, "WAVE", 4) != 0) return false;
    size_t o = 12;
    bool fmtOk = false;
    while (o + 8 <= size)
    {
        const uint32_t len = u32 (o + 4);
        if (memcmp (base + o, "fmt ", 4) == 0)
        {
            fmtOk = u16 (o + 8) == 1 && u16 (o + 10) == 2 && u16 (o + 22) == 16;
            s.rate = (double) u32 (o + 12);
        }
        else if (memcmp (base + o, "data", 4) == 0)
        {
            if (! fmtOk) return false;
            const size_t avail = juce::jmin ((size_t) len, size - (o + 8));
            s.data = reinterpret_cast<const int16_t*> (base + o + 8);
            s.frames = (int64_t) (avail / 4);
            return s.frames > 4;
        }
        o += 8 + len + (len & 1);
    }
    return false;
}

Library::Library (const juce::File& folder) : root (folder)
{
    const auto jsonFile = folder.getChildFile ("orchestra.json");
    auto json = juce::JSON::parse (jsonFile);
    if (! json.isObject())
    {
        message = "Samples not found. Expected " + jsonFile.getFullPathName();
        return;
    }
    credits = json["credits"].toString();
    std::map<juce::String, int> fileIndex;
    int missing = 0;

    auto readZones = [&] (const juce::var& arr, std::vector<Zone>& out)
    {
        if (auto* a = arr.getArray())
            for (auto& z : *a)
            {
                const auto name = z["f"].toString();
                int idx;
                auto it = fileIndex.find (name);
                if (it != fileIndex.end()) idx = it->second;
                else
                {
                    auto s = std::make_unique<Sample>();
                    if (! mapFile (folder.getChildFile (name), *s)) { ++missing; fileIndex[name] = -1; continue; }
                    idx = (int) samples.size();
                    samples.push_back (std::move (s));
                    fileIndex[name] = idx;
                }
                if (idx < 0) continue;
                Zone q;
                q.sample = idx;
                q.root = (int) z["r"]; q.lo = (int) z["lo"]; q.hi = (int) z["hi"];
                q.vl = (int) z["vl"]; q.vh = (int) z["vh"];
                q.gain = std::pow (10.0f, (float) (double) z["g"] / 20.0f);
                q.loopStart = (int64_t) (juce::int64) z["ls"]; q.loopEnd = (int64_t) (juce::int64) z["le"];
                if (z.hasProperty ("rr")) { q.rr = (int) z["rr"]; q.rrn = juce::jmax (1, (int) z["rrn"]); }
                const auto& smp = *samples[(size_t) idx];
                if (q.loopEnd > smp.frames || q.loopStart < 1 || q.loopEnd - q.loopStart < 64) q.loopStart = q.loopEnd = -1;
                out.push_back (q);
            }
    };

    if (auto* arr = json["instruments"].getArray())
        for (auto& v : *arr)
        {
            Instrument in;
            in.id = v["id"].toString();
            in.name = v["name"].toString();
            in.family = v["family"].toString();
            in.attack = (float) (double) v["attack"];
            in.release = (float) (double) v["release"];
            readZones (v["zones"], in.zones);
            readZones (v["releaseZones"], in.releaseZones);
            instruments.push_back (std::move (in));
        }

    for (int m = 0; m < kMenuSize; ++m)
    {
        int found = -1;
        for (int i = 0; i < (int) instruments.size(); ++i)
            if (instruments[(size_t) i].id == kMenu[m].id) found = i;
        menuToInstrument.push_back (found);
    }
    loaded = ! instruments.empty() && ! samples.empty();
    message = loaded ? juce::String (samples.size()) + " samples ready" + (missing ? " (" + juce::String (missing) + " missing)" : juce::String())
                     : juce::String ("The sample list is empty");
    if (loaded)
    {
        warmer = std::make_unique<Warmer> (*this);
        warmer->startThread (juce::Thread::Priority::low);
    }
}

Library::~Library()
{
    warmer.reset();
    for (auto& s : samples)
    {
#if OO_MMAP
        if (s->mapBase) munmap (s->mapBase, s->mapSize);
#else
        delete (juce::MemoryBlock*) s->mapBase;
#endif
    }
}

const Instrument* Library::instrumentForMenu (int menuIndex) const
{
    if (menuIndex < 0 || menuIndex >= (int) menuToInstrument.size()) return nullptr;
    const int i = menuToInstrument[(size_t) menuIndex];
    return i < 0 ? nullptr : &instruments[(size_t) i];
}

void Library::requestWarm (int sampleIndex)
{
    if (warmer && sampleIndex >= 0 && sampleIndex < (int) samples.size() && ! samples[(size_t) sampleIndex]->warmed.load())
        warmer->push (sampleIndex);
}
} // namespace oo
