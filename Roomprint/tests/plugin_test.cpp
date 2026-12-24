// Runs the real processor + editor headlessly:
//  - audio through the reverb (no NaNs, wet signal present)
//  - a simulated clap capture through the capture buffer
//  - state save/restore including the IR
//  - PNG snapshots of every page at desktop and phone sizes
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
#include <random>

using namespace juce;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }

static void pump (int ms)
{
    const auto end = Time::getMillisecondCounter() + (uint32) ms;
    while (Time::getMillisecondCounter() < end)
        MessageManager::getInstance()->runDispatchLoopUntil (20);
}

static Button* findButton (Component& root, const String& text)
{
    for (auto* c : root.getChildren())
    {
        if (auto* b = dynamic_cast<Button*> (c); b != nullptr && b->getButtonText() == text && b->isVisible()) return b;
        if (auto* f = findButton (*c, text)) return f;
    }
    return nullptr;
}

static void snap (Component& c, const String& name)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    File out (File::getCurrentWorkingDirectory().getChildFile ("snapshots").getChildFile (name + ".png"));
    out.getParentDirectory().createDirectory();
    out.deleteFile();
    FileOutputStream os (out);
    PNGImageFormat().writeImageToStream (img, os);
    std::printf ("snapshot %s\n", out.getFullPathName().toRawUTF8());
}

int main()
{
    ScopedJuceInitialiser_GUI gui;
    const double sr = 48000; const int bs = 512;

    auto proc = std::make_unique<RoomprintProcessor>();
    proc->setPlayConfigDetails (2, 2, sr, bs);
    proc->prepareToPlay (sr, bs);
    pump (300);

    // ---- 1. Reverb audio path ----
    *proc->apvts.getRawParameterValue ("mix") = 100.0f;
    AudioBuffer<float> buf (2, bs); MidiBuffer midi;
    double energyAfterImpulse = 0; bool finite = true;
    for (int b = 0; b < 200; ++b)
    {
        buf.clear();
        if (b == 0) { buf.setSample (0, 0, 1.0f); buf.setSample (1, 0, 1.0f); }
        proc->processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i)
        {
            const float v = buf.getSample (c, i);
            if (! std::isfinite (v)) finite = false;
            if (b > 10) energyAfterImpulse += v * v;
        }
        if (b == 0) pump (200); // let the convolution's background loader swap the IR in
    }
    std::printf ("reverb tail energy after 100 ms: %.4f\n", energyAfterImpulse);
    check (finite, "reverb output is finite");
    check (energyAfterImpulse > 1e-4, "an impulse produces a reverb tail");

    // ---- 2. Simulated clap capture through the plugin ----
    proc->setInputArmed (true);
    proc->startCapture (RoomprintProcessor::CaptureMode::impulse, 10.0f);
    std::mt19937 g (3); std::normal_distribution<float> nd (0, 1);
    const float rt = 0.8f;
    std::vector<float> room ((size_t) (sr * 1.2));
    for (size_t i = 0; i < room.size(); ++i) room[i] = nd (g) * 0.1f * std::pow (10.0f, -3.0f * (float) i / (float) sr / rt);
    room[0] = 1.0f;
    std::vector<float> signal ((size_t) (sr * 8), 0.0f);
    for (auto& s : signal) s = nd (g) * 0.0004f;
    for (int k = 0; k < 3; ++k)
        for (size_t i = 0; i < room.size(); ++i) signal[(size_t) (sr * (0.8 + 2.4 * k)) + i] += room[i] * 0.5f;
    bool outputSilent = true;
    for (size_t pos = 0; pos + bs <= signal.size(); pos += bs)
    {
        for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, signal.data() + pos, bs);
        proc->processBlock (buf, midi);
        if (buf.getMagnitude (0, bs) > 0) outputSilent = false;
    }
    proc->stopCapture();
    auto captured = proc->getCapturedAudio();
    std::printf ("captured %.2f s\n", captured.size() / sr);
    check (outputSilent, "output is muted while capturing (no feedback)");
    check (captured.size() >= (size_t) (sr * 7.5), "capture buffer recorded the input");
    auto res = rp::processImpulseRecording (captured.data(), (int) captured.size(), sr, rp::ClapSettings());
    std::printf ("captured room: claps=%d RT60=%.2f (true %.2f) quality=%s\n", res.impulsesFound, res.rt60Seconds, rt, res.qualityLabel().toRawUTF8());
    check (res.ok && res.impulsesFound == 3 && std::abs (res.rt60Seconds - rt) < 0.2f, "plugin capture -> IR matches the simulated room");
    proc->setInputArmed (false);
    proc->setSourceIR (AudioBuffer<float> (res.ir), sr, "Test Room", true);
    pump (300);

    // ---- 3. State round trip ----
    if (auto* dp = proc->apvts.getParameter ("decay")) dp->setValueNotifyingHost (dp->convertTo0to1 (60.0f));
    MemoryBlock state; proc->getStateInformation (state);
    auto proc2 = std::make_unique<RoomprintProcessor>();
    proc2->setStateInformation (state.getData(), (int) state.getSize());
    std::printf ("state size: %zu bytes\n", state.getSize());
    check (proc2->getIRName() == "Test Room" && proc2->getSourceIR().getNumSamples() == res.ir.getNumSamples(), "IR survives save/restore");
    check (std::abs (proc2->apvts.getRawParameterValue ("decay")->load() - 60.0f) < 0.01f, "parameters survive save/restore");

    // ---- 4. Snapshots ----
    {
        auto ed = std::unique_ptr<AudioProcessorEditor> (proc->createEditor());
        ed->setVisible (true);
        for (auto [w, h, tag] : { std::tuple<int,int,const char*> { 940, 620, "desktop" }, { 390, 800, "phone" }, { 340, 568, "smallphone" }, { 844, 390, "landscape" }, { 640, 900, "tablet" } })
        {
            ed->setSize (w, h);
            pump (150);
            if (auto* b = findButton (*ed, "REVERB"))  { b->onClick(); pump (100); snap (*ed, String (tag) + "_1_reverb"); }
            if (auto* b = findButton (*ed, "CAPTURE")) { b->onClick(); pump (100); snap (*ed, String (tag) + "_2_capture_choose"); }
            if (auto* b = findButton (*ed, "Clap"))
                { b->onClick(); pump (100); snap (*ed, String (tag) + "_3_setup"); }
            if (auto* b = findButton (*ed, "Next")) { b->onClick(); pump (100); snap (*ed, String (tag) + "_4_reference"); }
            if (auto* b = findButton (*ed, "Skip")) { b->onClick(); pump (100); snap (*ed, String (tag) + "_5_record"); }
            if (auto* b = findButton (*ed, "Record"))
            {
                auto c = ed->getLocalArea (b, b->getLocalBounds()).getCentre();
                auto* hit = ed->getComponentAt (c);
                auto* hb = dynamic_cast<Button*> (hit);
                std::printf ("%s: a tap on Record lands on: %s\n", tag, hb ? hb->getButtonText().toRawUTF8() : "something else");
                check (hit == b, "Record button can be tapped");
                b->onClick();
                for (size_t pos = 0; pos + bs <= signal.size(); pos += bs)
                {
                    for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, signal.data() + pos, bs);
                    proc->processBlock (buf, midi);
                    if (pos == (size_t) (sr * 4) / bs * bs) { pump (60); snap (*ed, String (tag) + "_5b_recording"); }
                }
                pump (60);
                if (auto* s2 = findButton (*ed, "Stop")) { s2->onClick(); pump (150); snap (*ed, String (tag) + "_6_result"); }
                else check (false, "Stop button present while recording");
            }
            if (auto* b = findButton (*ed, "Start over")) b->onClick(); else check (false, "result page reached");
            pump (50);
            if (auto* b = findButton (*ed, "GUIDE"))   { b->onClick(); pump (100); snap (*ed, String (tag) + "_7_guide"); }
        }
        ed = nullptr;
    }

    proc = nullptr; proc2 = nullptr;
    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILURES", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
