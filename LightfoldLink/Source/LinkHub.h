#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <cstring>

/** What one plug-in instance measures on its track. Written on the audio thread, read by the hub. */
struct LinkSource
{
    std::atomic<float> bass { 0 }, mid { 0 }, treb { 0 }, level { 0 };
    std::atomic<double> bpm { 0 }, pos { -1 };
    std::atomic<int> playing { 0 };
    std::atomic<juce::uint32> lastBlockMs { 0 };
    juce::AbstractFifo fifo { 512 };
    std::array<juce::uint32, 512> midi {};
};

/** One per host process, shared by every instance. Lightfold (browser, Mac or Windows) asks
    http://127.0.0.1:47801/link about 30 times a second and gets one small JSON reading back:
    the loudest instance's bass / mids / highs / loudness, the host's tempo, beat and play state,
    and the MIDI that arrived since the last question. Only this computer can reach it. */
class LinkHub : private juce::Thread
{
public:
    static constexpr int port = 47801;

    LinkHub() : juce::Thread ("Lightfold Link") { startThread(); }

    ~LinkHub() override
    {
        signalThreadShouldExit();
        server.close();
        stopThread (3000);
    }

    void add (LinkSource* s)     { const juce::ScopedLock l (lock); sources.addIfNotAlreadyThere (s); }
    void remove (LinkSource* s)  { const juce::ScopedLock l (lock); sources.removeFirstMatchingValue (s); }

    bool isListening() const     { return listening.load(); }
    bool lightfoldConnected() const
    {
        const auto last = lastPollMs.load();
        return last != 0 && juce::Time::getMillisecondCounter() - last < 1500;
    }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            if (! server.createListener (port, "127.0.0.1"))
            {
                listening = false;          // another host on this computer already has the port
                wait (2000);
                continue;
            }
            listening = true;
            while (! threadShouldExit())
            {
                std::unique_ptr<juce::StreamingSocket> client (server.waitForNextConnection());
                if (client == nullptr)
                    break;
                serve (*client);
            }
            server.close();
            listening = false;
        }
    }

    void serve (juce::StreamingSocket& client)
    {
        char request[2048];
        int n = 0;
        if (client.waitUntilReady (true, 250) == 1)
            n = client.read (request, (int) sizeof (request) - 1, false);
        if (n <= 0)
            return;

        const bool preflight = n >= 7 && std::strncmp (request, "OPTIONS", 7) == 0;
        const juce::String body = preflight ? juce::String() : reading();
        juce::String response;
        response << "HTTP/1.1 " << (preflight ? "204 No Content" : "200 OK") << "\r\n"
                 << "Content-Type: application/json\r\n"
                 << "Access-Control-Allow-Origin: *\r\n"
                 << "Access-Control-Allow-Private-Network: true\r\n"
                 << "Access-Control-Allow-Headers: *\r\n"
                 << "Cache-Control: no-store\r\n"
                 << "Connection: close\r\n"
                 << "Content-Length: " << (int) body.getNumBytesAsUTF8() << "\r\n\r\n"
                 << body;
        client.write (response.toRawUTF8(), (int) response.getNumBytesAsUTF8());
        if (! preflight)
            lastPollMs = juce::Time::getMillisecondCounter();
    }

    juce::String reading()
    {
        float b = 0, m = 0, t = 0, l = 0;
        double bpm = 0, pos = -1;
        int playing = 0;
        juce::String midi;
        const auto now = juce::Time::getMillisecondCounter();

        const juce::ScopedLock sl (lock);
        for (auto* s : sources)
        {
            if (now - s->lastBlockMs.load() < 400)   // this track is running right now
            {
                b = juce::jmax (b, s->bass.load());
                m = juce::jmax (m, s->mid.load());
                t = juce::jmax (t, s->treb.load());
                l = juce::jmax (l, s->level.load());
                if (playing == 0)
                {
                    bpm = s->bpm.load();
                    pos = s->pos.load();
                    playing = s->playing.load();
                }
            }
            int start1, size1, start2, size2;
            s->fifo.prepareToRead (s->fifo.getNumReady(), start1, size1, start2, size2);
            for (int pass = 0; pass < 2; ++pass)
            {
                const int start = pass == 0 ? start1 : start2, size = pass == 0 ? size1 : size2;
                for (int i = 0; i < size; ++i)
                {
                    const auto v = s->midi[(size_t) (start + i)];
                    if (midi.isNotEmpty())
                        midi << ",";
                    midi << "[" << (int) ((v >> 16) & 255) << "," << (int) ((v >> 8) & 255) << "," << (int) (v & 255) << "]";
                }
            }
            s->fifo.finishedRead (size1 + size2);
        }

        juce::String json;
        json << "{\"b\":" << juce::String (b, 4) << ",\"m\":" << juce::String (m, 4)
             << ",\"t\":" << juce::String (t, 4) << ",\"l\":" << juce::String (l, 4)
             << ",\"bpm\":" << juce::String (bpm, 2) << ",\"pos\":" << juce::String (pos, 4)
             << ",\"play\":" << playing << ",\"midi\":[" << midi << "]}";
        return json;
    }

    juce::StreamingSocket server;
    juce::CriticalSection lock;
    juce::Array<LinkSource*> sources;
    std::atomic<bool> listening { false };
    std::atomic<juce::uint32> lastPollMs { 0 };
};
