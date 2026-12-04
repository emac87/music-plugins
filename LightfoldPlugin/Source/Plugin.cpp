#include "Plugin.h"
#include "BinaryData.h"
#include <cstring>

//==============================================================================
/** The projector window: nothing but a web view in output mode. Full screen on a second display
    when there is one, otherwise an ordinary window that can be dragged to it. */
class OutputWindow : public juce::Component
{
public:
    explicit OutputWindow (LightfoldProcessor& p) : owner (p), browser (LightfoldProcessor::browserOptions (p))
    {
        setOpaque (true);
        setName ("Lightfold Output");
        addAndMakeVisible (browser);

        const juce::Displays::Display* projector = nullptr;
        for (auto& d : juce::Desktop::getInstance().getDisplays().displays)
            if (! d.isMain) { projector = &d; break; }

        if (projector != nullptr)
        {
            addToDesktop (juce::ComponentPeer::windowAppearsOnTaskbar);
            setBounds (projector->totalArea);
            setAlwaysOnTop (true);
        }
        else
        {
            addToDesktop (juce::ComponentPeer::windowAppearsOnTaskbar | juce::ComponentPeer::windowHasTitleBar
                          | juce::ComponentPeer::windowIsResizable | juce::ComponentPeer::windowHasCloseButton
                          | juce::ComponentPeer::windowHasMinimiseButton | juce::ComponentPeer::windowHasMaximiseButton);
            centreWithSize (960, 540);
        }
        setVisible (true);
        browser.goToURL (juce::WebBrowserComponent::getResourceProviderRoot() + "index.html?output=1");
    }

    ~OutputWindow() override { removeFromDesktop(); }

    void paint (juce::Graphics& g) override   { g.fillAll (juce::Colours::black); }
    void resized() override                   { browser.setBounds (getLocalBounds()); }
    void userTriedToCloseWindow() override    { owner.requestCloseOutput(); }

    LightfoldProcessor& owner;
    juce::WebBrowserComponent browser;
};

//==============================================================================
class LightfoldEditor : public juce::AudioProcessorEditor
{
public:
    explicit LightfoldEditor (LightfoldProcessor& p)
        : juce::AudioProcessorEditor (&p), owner (p), browser (LightfoldProcessor::browserOptions (p))
    {
        addAndMakeVisible (browser);
        setResizable (true, true);
        setResizeLimits (820, 540, 3200, 2000);
        setSize (1180, 760);
        owner.setEditorBrowser (&browser);
        browser.goToURL (juce::WebBrowserComponent::getResourceProviderRoot() + "index.html");
    }

    ~LightfoldEditor() override               { owner.setEditorBrowser (nullptr); }
    void paint (juce::Graphics& g) override   { g.fillAll (juce::Colour (0xff0b0d12)); }
    void resized() override                   { browser.setBounds (getLocalBounds()); }

private:
    LightfoldProcessor& owner;
    juce::WebBrowserComponent browser;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LightfoldEditor)
};

//==============================================================================
LightfoldProcessor::LightfoldProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    startTimerHz (30);
}

LightfoldProcessor::~LightfoldProcessor()
{
    stopTimer();
    output.reset();
}

void LightfoldProcessor::prepareToPlay (double sampleRate, int)
{
    const auto sr = (float) juce::jmax (8000.0, sampleRate);
    a1 = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 150.0f / sr);     // bass below about 150 Hz
    a2 = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 2000.0f / sr);    // highs above about 2 kHz
    lp1 = lp2 = 0;
}

bool LightfoldProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void LightfoldProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    // The audio is left exactly as it came in. Measure the first channel.
    if (n > 0 && buffer.getNumChannels() > 0)
    {
        const float* d = buffer.getReadPointer (0);
        float sb = 0, sm = 0, sh = 0, sl = 0;
        for (int i = 0; i < n; ++i)
        {
            const float x = d[i];
            lp1 += a1 * (x - lp1);
            lp2 += a2 * (x - lp2);
            const float m = lp2 - lp1, hi = x - lp2;
            sb += lp1 * lp1; sm += m * m; sh += hi * hi; sl += x * x;
        }
        const float inv = 1.0f / (float) n, fall = 0.8f;
        bass  = juce::jmax (std::sqrt (sb * inv), bass.load() * fall);
        mid   = juce::jmax (std::sqrt (sm * inv), mid.load() * fall);
        treb  = juce::jmax (std::sqrt (sh * inv), treb.load() * fall);
        level = juce::jmax (std::sqrt (sl * inv), level.load() * fall);
    }

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int size = msg.getRawDataSize();
        if (size < 1 || size > 3 || msg.isSysEx())
            continue;
        const juce::uint8* raw = msg.getRawData();
        const juce::uint32 v = ((juce::uint32) raw[0] << 16) | ((juce::uint32) (size > 1 ? raw[1] : 0) << 8) | (juce::uint32) (size > 2 ? raw[2] : 0);
        int start1, size1, start2, size2;
        fifo.prepareToWrite (1, start1, size1, start2, size2);
        if (size1 > 0)
        {
            midiRing[(size_t) start1] = v;
            fifo.finishedWrite (1);
        }
    }

    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            if (const auto tempo = position->getBpm())         bpm = *tempo;
            if (const auto ppq = position->getPpqPosition())   pos = *ppq;
            playing = position->getIsPlaying() ? 1 : 0;
        }
    }
}

//==============================================================================
// The project travels as JSON text. It is always parsed and written out again before it is
// put into a page, so nothing but real JSON ever reaches the web views.
void LightfoldProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    const juce::ScopedLock sl (projectLock);
    dest.append (project.toRawUTF8(), project.getNumBytesAsUTF8());
}

void LightfoldProcessor::setStateInformation (const void* data, int size)
{
    juce::var parsed;
    if (size > 0 && juce::JSON::parse (juce::String::fromUTF8 ((const char*) data, size), parsed).wasOk() && parsed.isObject())
    {
        const juce::ScopedLock sl (projectLock);
        project = juce::JSON::toString (parsed, true);
        pendingLoad = true;   // handed to the pages from the timer, on the message thread
    }
}

juce::String LightfoldProcessor::projectOrNull()
{
    const juce::ScopedLock sl (projectLock);
    return project.isEmpty() ? juce::String ("null") : project;
}

//==============================================================================
static juce::File webDataFolder()
{
    auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                      .getChildFile ("Lightfold").getChildFile ("PluginWebView");
    folder.createDirectory();
    return folder;
}

juce::WebBrowserComponent::Options LightfoldProcessor::browserOptions (LightfoldProcessor& p)
{
    using Options = juce::WebBrowserComponent::Options;
    return Options()
        .withBackend (Options::Backend::webview2)
        .withWinWebView2Options (Options::WinWebView2()
                                     .withUserDataFolder (webDataFolder())
                                     .withBackgroundColour (juce::Colours::black))
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider ([] (const juce::String& url) { return LightfoldProcessor::resource (url); })
        .withEventListener ("lfReady",   [&p] (juce::var v) { p.pageReady (v); })
        .withEventListener ("lfState",   [&p] (juce::var v) { p.editorState (v); })
        .withEventListener ("lfOutput",  [&p] (juce::var)   { p.toggleOutput(); })
        .withEventListener ("lfOutSize", [&p] (juce::var v) { p.outputSize (v); });
}

std::optional<juce::WebBrowserComponent::Resource> LightfoldProcessor::resource (const juce::String& url)
{
    auto name = url.upToFirstOccurrenceOf ("?", false, false).fromLastOccurrenceOf ("/", false, false);
    if (name.isEmpty())
        name = "index.html";

    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        if (name != BinaryData::originalFilenames[i])
            continue;
        int size = 0;
        const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
        if (data == nullptr)
            break;
        std::vector<std::byte> bytes ((size_t) size);
        std::memcpy (bytes.data(), data, (size_t) size);
        const auto ext = name.fromLastOccurrenceOf (".", false, false).toLowerCase();
        const juce::String mime = ext == "html" ? "text/html"
                                : ext == "js"   ? "text/javascript"
                                : ext == "css"  ? "text/css"
                                : ext == "png"  ? "image/png"
                                                : "application/octet-stream";
        return juce::WebBrowserComponent::Resource { std::move (bytes), mime };
    }
    return std::nullopt;
}

void LightfoldProcessor::setEditorBrowser (juce::WebBrowserComponent* b)
{
    editorBrowser = b;
    editorReady = false;
}

void LightfoldProcessor::toEditor (const juce::String& js)
{
    if (editorReady && editorBrowser != nullptr)
        editorBrowser->evaluateJavascript (js);
}

void LightfoldProcessor::toOutput (const juce::String& js)
{
    if (outputReady && output != nullptr)
        output->browser.evaluateJavascript (js);
}

void LightfoldProcessor::pageReady (const juce::var& v)
{
    if (v["from"].toString() == "output")
    {
        outputReady = true;
        toOutput ("window.lightfoldState(" + projectOrNull() + ")");
        return;
    }
    editorReady = true;
    toEditor ("window.lightfoldLoad(" + projectOrNull() + ")");
    toEditor (juce::String ("window.lightfoldOutOpen(") + (output != nullptr ? "true" : "false") + ")");
    if (outW > 0)
        toEditor ("window.lightfoldOutSize(" + juce::String (outW) + "," + juce::String (outH) + ")");
}

void LightfoldProcessor::editorState (const juce::var& v)
{
    juce::var parsed;
    if (! juce::JSON::parse (v.toString(), parsed).wasOk() || ! parsed.isObject())
        return;
    const auto json = juce::JSON::toString (parsed, true);
    {
        const juce::ScopedLock sl (projectLock);
        project = json;
    }
    toOutput ("window.lightfoldState(" + json + ")");
}

void LightfoldProcessor::outputSize (const juce::var& v)
{
    outW = (int) v["w"];
    outH = (int) v["h"];
    if (outW > 0)
        toEditor ("window.lightfoldOutSize(" + juce::String (outW) + "," + juce::String (outH) + ")");
}

void LightfoldProcessor::toggleOutput()
{
    if (output != nullptr)
    {
        closeOutput();
        return;
    }
    outputReady = false;
    output = std::make_unique<OutputWindow> (*this);
    toEditor ("window.lightfoldOutOpen(true)");
}

void LightfoldProcessor::closeOutput()
{
    output.reset();
    outputReady = false;
    outW = outH = 0;
    toEditor ("window.lightfoldOutOpen(false)");
}

juce::String LightfoldProcessor::reading()
{
    juce::String midi;
    int start1, size1, start2, size2;
    fifo.prepareToRead (fifo.getNumReady(), start1, size1, start2, size2);
    for (int pass = 0; pass < 2; ++pass)
    {
        const int start = pass == 0 ? start1 : start2, size = pass == 0 ? size1 : size2;
        for (int i = 0; i < size; ++i)
        {
            const auto v = midiRing[(size_t) (start + i)];
            if (midi.isNotEmpty())
                midi << ",";
            midi << "[" << (int) ((v >> 16) & 255) << "," << (int) ((v >> 8) & 255) << "," << (int) (v & 255) << "]";
        }
    }
    fifo.finishedRead (size1 + size2);

    juce::String json;
    json << "{\"b\":" << juce::String (bass.load(), 4) << ",\"m\":" << juce::String (mid.load(), 4)
         << ",\"t\":" << juce::String (treb.load(), 4) << ",\"l\":" << juce::String (level.load(), 4)
         << ",\"bpm\":" << juce::String (bpm.load(), 2) << ",\"pos\":" << juce::String (pos.load(), 4)
         << ",\"play\":" << playing.load() << ",\"midi\":[" << midi << "]}";
    return json;
}

void LightfoldProcessor::timerCallback()
{
    if (wantClose.exchange (false))
        closeOutput();

    if (pendingLoad.exchange (false))
    {
        toEditor ("window.lightfoldLoad(" + projectOrNull() + ")");
        toOutput ("window.lightfoldState(" + projectOrNull() + ")");
    }

    if (! editorReady && ! outputReady)
        return;

    // about 30 times a second: what the track is doing right now
    const auto js = "window.lightfoldLink&&window.lightfoldLink(" + reading() + ")";
    toEditor (js);
    toOutput (js);
}

//==============================================================================
juce::AudioProcessorEditor* LightfoldProcessor::createEditor()
{
    return new LightfoldEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LightfoldProcessor();
}
