#include "CaptureWizard.h"

using namespace juce;
using rpui::Colours::dim;

namespace
{
    String U (const char* utf8) { return String::fromUTF8 (utf8); }


    const char* kSetupText =
                "\xe2\x80\xa2 Make it as quiet as you can: fans, AC, fridge, TV and notifications off.\n"
        "\xe2\x80\xa2 Put the mic (or your iPhone/iPad) where a listener's ears would be, not right against a wall.\n"
        "\xe2\x80\xa2 Stand where the instrument would be, about 2\xe2\x80\x93" "4 m (6\xe2\x80\x93" "12 ft) from the mic. Closer sounds drier, farther sounds roomier.\n"
        "\xe2\x80\xa2 Clap once now to check your level. Aim for green/amber on the meter. Red means too loud: turn the input gain down.\n\n"
        "In a DAW? Put Roomprint on a track whose input is your mic and turn on input monitoring (or record-arm). "
        "Roomprint mutes its output while capturing so nothing can feed back.";

    const char* kRefText =
                "Hold your hands about 10\xe2\x80\x93" "15 cm (4\xe2\x80\x93" "6 in) from the mic and clap once, the same way you'll clap in the room.\n\n"
        "This tells Roomprint what your clap itself sounds like, so it can remove the clap's own tone and keep only the room. "
        "That's called deconvolution. Skip it if you like: a built-in clap EQ is used instead.";

    const char* kRecordText =
                "Press Record, then clap 3\xe2\x80\x93" "5 times: sharp, loud claps with slightly cupped hands. "
        "After each clap, wait until the room is completely silent (2\xe2\x80\x93" "3 seconds, longer in big spaces) before the next one. "
        "Press Stop when you're done. Roomprint picks the best clap automatically.";

    const char* kSweepText =
                "Roomprint plays a 6-second tone that glides from deep bass to high treble through your speaker while the mic records. "
        "The maths then turns the sweep back into a perfect \"clap\" with far less background noise.\n\n"
        "\xe2\x80\xa2 Use a speaker (not headphones) placed where the instrument would be; mic where the listener would be.\n"
        "\xe2\x80\xa2 Moderate volume: enough to fill the room, not so loud anything rattles.\n"
        "\xe2\x80\xa2 Standalone app: pick your input and output in Options \xe2\x86\x92 Audio/MIDI Settings.\n"
        "\xe2\x80\xa2 The IR includes your speaker's tone, so better speakers give a truer room.\n\n"
        "Stay quiet until it finishes (about 10 seconds).";
}

CaptureWizard::CaptureWizard (RoomprintProcessor& p) : proc (p)
{
    title.setFont (rpui::font (22.0f, true));
    stepLabel.setFont (rpui::font (13.0f));
    stepLabel.setColour (Label::textColourId, rpui::Colours::accent2);
    stepLabel.setJustificationType (Justification::centredRight);
    addAndMakeVisible (title);
    addAndMakeVisible (stepLabel);

    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setCaretVisible (false);
    body.setScrollbarsShown (true);
    body.setFont (rpui::font (15.0f));
    body.setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
    body.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);

    clapCard.onClick   = [this] { method = Method::clap;  goTo (Step::setup); };
    sweepCard.onClick  = [this] { method = Method::sweep; goTo (Step::sweepSetup); };
    importCard.onClick = [this] { method = Method::import; importRecording(); };

    chooseHint.setText (U ("What you need:\n"
                           "\xe2\x80\xa2 Clap: any mic, including the one in your iPhone, iPad or Mac.\n"
                           "\xe2\x80\xa2 Sine sweep: a speaker and a mic. Works best in the standalone app.\n"
                           "\xe2\x80\xa2 Import: a WAV/AIFF recorded in the room containing one or more sharp bangs (balloon, starter pistol, clap, slapstick).\n\n"
                           "Not sure? Start with Clap. Capturing takes about a minute and you can retake as often as you like."),
                        dontSendNotification);
    chooseHint.setFont (rpui::font (14.0f));
    chooseHint.setColour (Label::textColourId, dim);
    chooseHint.setJustificationType (Justification::topLeft);
    levelStatus.setFont (rpui::font (14.0f, true));
    refStatus.setFont (rpui::font (14.0f, true));
    recInfo.setFont (rpui::font (14.0f));
    recInfo.setJustificationType (Justification::centred);
    stats.setFont (rpui::font (14.0f));
    stats.setColour (Label::textColourId, rpui::Colours::accent2);

    warningsBox.setMultiLine (true, true);
    warningsBox.setReadOnly (true);
    warningsBox.setCaretVisible (false);
    warningsBox.setFont (rpui::font (13.5f));
    warningsBox.setColour (TextEditor::backgroundColourId, rpui::Colours::panel);

    correctionBox.addItem ("None (raw clap)", 1);
    correctionBox.addItem ("Generic clap EQ", 2);
    correctionBox.addItem ("My reference clap", 3);
    correctionBox.onChange = [this] { if (step == Step::result) runProcessing(); };
    averageToggle.onClick  = [this] { if (step == Step::result) runProcessing(); };
    correctionLabel.setFont (rpui::font (13.0f));
    correctionLabel.setColour (Label::textColourId, dim);
    nameLabel.setFont (rpui::font (13.0f));
    nameLabel.setColour (Label::textColourId, dim);
    nameEditor.setFont (rpui::font (15.0f));
    nameEditor.setJustification (Justification::centredLeft);
    nameEditor.setIndents (8, 0);

    refButton.onClick    = [this] { startReference(); };
    recordButton.onClick = [this] { proc.isCapturing() ? stopRecording() : startRecording(); };
    sweepButton.onClick  = [this] { startSweep(); };
    rpui::makePrimary (recordButton);
    rpui::makePrimary (sweepButton);
    rpui::makePrimary (useButton);

    backButton.onClick = [this]
    {
        proc.stopCapture(); pending = Pending::none;
        switch (step)
        {
            case Step::setup:      case Step::sweepSetup: goTo (Step::choose); break;
            case Step::reference:  goTo (Step::setup); break;
            case Step::record:     goTo (Step::reference); break;
            case Step::sweepRun:   goTo (Step::sweepSetup); break;
            case Step::choose: case Step::result: default: goTo (Step::choose); break;
        }
    };
    nextButton.onClick = [this]
    {
        if (step == Step::setup)          goTo (Step::reference);
        else if (step == Step::reference) goTo (Step::record);
    };
    skipButton.onClick = [this] { refClap.clear(); goTo (Step::record); };
    retakeButton.onClick = [this]
    {
        goTo (method == Method::sweep ? Step::sweepSetup : method == Method::import ? Step::choose : Step::record);
    };
    startOverButton.onClick = [this] { refClap.clear(); goTo (Step::choose); };
    useButton.onClick = [this] { useResult(); };
    exportButton.onClick = [this] { exportResult(); };

    managed = { &body, &chooseHint, &clapCard, &sweepCard, &importCard, &meter, &levelStatus, &refButton, &refStatus, &live, &recInfo,
                &recordButton, &sweepButton, &resultView, &stats, &warningsBox, &correctionLabel, &correctionBox, &averageToggle,
                &nameLabel, &nameEditor, &backButton, &nextButton, &skipButton, &useButton, &exportButton, &retakeButton, &startOverButton };
    for (auto* c : managed) addChildComponent (c);

    goTo (Step::choose);
    startTimerHz (30);
}

CaptureWizard::~CaptureWizard()
{
    stopTimer();
    proc.stopCapture();
    proc.setInputArmed (false);
    if (armed && onArmChanged) onArmChanged (false);
}

void CaptureWizard::visibilityChanged()
{
    if (! isVisible()) { proc.stopCapture(); pending = Pending::none; if (step == Step::record || step == Step::sweepRun) goTo (step == Step::record ? Step::record : Step::sweepSetup); }
    updateArming();
}

void CaptureWizard::updateArming()
{
    const bool shouldArm = isShowing() && (step == Step::setup || step == Step::reference || step == Step::record
                                           || step == Step::sweepSetup || step == Step::sweepRun);
    if (shouldArm == armed) return;
    armed = shouldArm;
    proc.setInputArmed (armed);
    if (onArmChanged) onArmChanged (armed);
}

void CaptureWizard::setBody (const String& text)
{
    body.setText (text, false);  // callers pass UTF-8 via U()
    body.moveCaretToTop (false);
}

void CaptureWizard::showOnly (std::initializer_list<Component*> list)
{
    for (auto* c : managed) c->setVisible (false);
    for (auto* c : list) c->setVisible (true);
}

void CaptureWizard::goTo (Step s)
{
    step = s;
    switch (s)
    {
        case Step::choose:
            title.setText ("Capture a room", dontSendNotification);
            stepLabel.setText ("Choose a method", dontSendNotification);
            setBody ("An impulse response (IR) is a recording of how a space answers one short, sharp sound. "
                     "Capture one and Roomprint can put any instrument \"inside\" that space. New to this? Read the Guide tab.");
            showOnly ({ &body, &clapCard, &sweepCard, &importCard, &chooseHint });
            break;

        case Step::setup:
            title.setText ("Set up", dontSendNotification);
            stepLabel.setText ("Step 1 of 4", dontSendNotification);
            setBody (U (kSetupText));
            levelStatus.setText ("Clap once to test your level", dontSendNotification);
            levelStatus.setColour (Label::textColourId, dim);
            showOnly ({ &body, &meter, &levelStatus, &backButton, &nextButton });
            break;

        case Step::reference:
            title.setText ("Reference clap", dontSendNotification);
            stepLabel.setText ("Step 2 of 4 (optional)", dontSendNotification);
            setBody (U (kRefText));
            refStatus.setText (refClap.empty() ? "" : U ("Reference clap captured \xe2\x9c\x93"), dontSendNotification);
            refStatus.setColour (Label::textColourId, rpui::Colours::good);
            nextButton.setEnabled (! refClap.empty());
            showOnly ({ &body, &meter, &refButton, &refStatus, &backButton, &skipButton, &nextButton });
            break;

        case Step::record:
            title.setText ("Record your claps", dontSendNotification);
            stepLabel.setText ("Step 3 of 4", dontSendNotification);
            setBody (U (kRecordText));
            recordButton.setButtonText ("Record");
            recInfo.setText ("Ready", dontSendNotification);
            live.emptyText = "Press Record to start";
            live.setData ({}, 20.0f, proc.getCurrentSampleRate() / RoomprintProcessor::envelopeBlock, {});
            nextButton.setEnabled (true);
            showOnly ({ &body, &meter, &live, &recInfo, &recordButton, &backButton });
            break;

        case Step::sweepSetup:
            title.setText ("Sine sweep", dontSendNotification);
            stepLabel.setText ("Step 1 of 2", dontSendNotification);
            setBody (U (kSweepText));
            showOnly ({ &body, &meter, &levelStatus, &sweepButton, &backButton });
            levelStatus.setText ("Mic level (should stay out of the red during the sweep)", dontSendNotification);
            levelStatus.setColour (Label::textColourId, dim);
            break;

        case Step::sweepRun:
            title.setText ("Measuring...", dontSendNotification);
            stepLabel.setText ("Step 2 of 2", dontSendNotification);
            setBody ("Stay quiet. The sweep is playing and the mic is listening for the room's tail.");
            live.emptyText = "Waiting for audio...";
            live.setData ({}, RoomprintProcessor::sweepSeconds + RoomprintProcessor::sweepTailSeconds,
                          proc.getCurrentSampleRate() / RoomprintProcessor::envelopeBlock, {});
            showOnly ({ &body, &meter, &live, &recInfo, &backButton });
            break;

        case Step::result:
            title.setText ("Your room", dontSendNotification);
            stepLabel.setText (method == Method::sweep ? "Done" : "Step 4 of 4", dontSendNotification);
            showResult();
            if (method == Method::sweep)
                showOnly ({ &resultView, &stats, &warningsBox, &nameLabel, &nameEditor, &useButton, &exportButton, &retakeButton, &startOverButton });
            else
                showOnly ({ &resultView, &stats, &warningsBox, &correctionLabel, &correctionBox, &averageToggle,
                            &nameLabel, &nameEditor, &useButton, &exportButton, &retakeButton, &startOverButton });
            break;
    }
    updateArming();
    layoutStep();
    repaint();
}

//==============================================================================
void CaptureWizard::timerCallback()
{
    const float pk = proc.getAndResetInputPeak();
    meter.pushPeak (pk);

    const float db = Decibels::gainToDecibels (pk, -80.0f);
    if (db > recentPeakDb) { recentPeakDb = db; recentPeakAge = 0; }
    else if (++recentPeakAge > 45) { recentPeakDb = jmax (-80.0f, recentPeakDb - 2.0f); }

    if (step == Step::setup && recentPeakAge < 45 && recentPeakDb > -45.0f)
    {
        if (recentPeakDb > -1.0f)       { levelStatus.setText ("Too loud: turn the input gain down", dontSendNotification); levelStatus.setColour (Label::textColourId, rpui::Colours::bad); }
        else if (recentPeakDb < -24.0f) { levelStatus.setText ("A bit quiet: clap louder or raise the gain", dontSendNotification); levelStatus.setColour (Label::textColourId, rpui::Colours::warn); }
        else                            { levelStatus.setText (U ("Good level \xe2\x9c\x93"), dontSendNotification); levelStatus.setColour (Label::textColourId, rpui::Colours::good); }
    }

    const double envRate = proc.getCurrentSampleRate() / RoomprintProcessor::envelopeBlock;

    if (pending == Pending::claps || pending == Pending::sweep)
    {
        std::vector<float> env;
        proc.copyCaptureEnvelope (env);
        std::vector<int> marks;
        float shown = 20.0f;
        if (pending == Pending::claps)
        {
            marks = rp::findImpulses (env.data(), (int) env.size(), envRate);
            const float secs = proc.getCaptureSeconds();
            shown = secs < 18.0f ? 20.0f : secs + 2.0f;
            recInfo.setText (String (secs, 1) + U (" s   \xc2\xb7   claps heard: ") + String ((int) marks.size()), dontSendNotification);
        }
        else
        {
            shown = RoomprintProcessor::sweepSeconds + RoomprintProcessor::sweepTailSeconds;
            const float secs = proc.getCaptureSeconds();
            recInfo.setText (secs < RoomprintProcessor::sweepSeconds ? "Playing sweep..." : "Listening to the tail...", dontSendNotification);
        }
        live.setData (env, shown, envRate, marks);
    }

    if (pending != Pending::none && ! proc.isCapturing())
    {
        const auto which = pending;
        pending = Pending::none;
        if (which == Pending::reference)
        {
            auto audio = proc.getCapturedAudio();
            auto peaks = rp::findImpulses (audio.data(), (int) audio.size(), proc.getCurrentSampleRate());
            refButton.setEnabled (true);
            refButton.setButtonText ("Record reference clap");
            if (peaks.empty())
            {
                refStatus.setText ("No clap heard. Try again, a little louder.", dontSendNotification);
                refStatus.setColour (Label::textColourId, rpui::Colours::warn);
            }
            else
            {
                refClap = std::move (audio);
                refStatus.setText (U ("Reference clap captured \xe2\x9c\x93"), dontSendNotification);
                refStatus.setColour (Label::textColourId, rpui::Colours::good);
                nextButton.setEnabled (true);
            }
        }
        else if (which == Pending::claps)
        {
            stopRecording();
        }
        else if (which == Pending::sweep)
        {
            recording = proc.getCapturedAudio();
            recordingRate = proc.getCurrentSampleRate();
            sweepUsed = proc.getSweep();
            sweepF2 = proc.getSweepF2();
            runProcessing();
            if (result.ok) goTo (Step::result);
            else
            {
                rpui::showMessage (this, "Couldn't measure the room", result.error);
                goTo (Step::sweepSetup);
            }
        }
    }
}

//==============================================================================
void CaptureWizard::startReference()
{
    refClap.clear();
    proc.startCapture (RoomprintProcessor::CaptureMode::impulse, 2.0f);
    pending = Pending::reference;
    refButton.setEnabled (false);
    refButton.setButtonText ("Clap now!");
    refStatus.setText ("Listening for 2 seconds...", dontSendNotification);
    refStatus.setColour (Label::textColourId, rpui::Colours::accent);
}

void CaptureWizard::startRecording()
{
    proc.startCapture (RoomprintProcessor::CaptureMode::impulse, maxClapSeconds);
    pending = Pending::claps;
    live.emptyText = "Waiting for audio...";
    recordButton.setButtonText ("Stop");
    backButton.setEnabled (false);
}

void CaptureWizard::stopRecording()
{
    proc.stopCapture();
    pending = Pending::none;
    backButton.setEnabled (true);
    recordButton.setButtonText ("Record");
    recording = proc.getCapturedAudio();
    recordingRate = proc.getCurrentSampleRate();
    if (recording.size() < (size_t) (recordingRate * 0.5)) { recInfo.setText ("Too short, try again", dontSendNotification); return; }

    correctionBox.setItemEnabled (3, ! refClap.empty());
    correctionBox.setSelectedId (refClap.empty() ? 2 : 3, dontSendNotification);
    runProcessing();
    if (result.ok) goTo (Step::result);
    else
    {
        recInfo.setText ("No usable clap found", dontSendNotification);
        rpui::showMessage (this, "No clap found", result.error);
    }
}

void CaptureWizard::startSweep()
{
    goTo (Step::sweepRun);
    proc.startCapture (RoomprintProcessor::CaptureMode::sweep, 0.0f);
    pending = Pending::sweep;
}

void CaptureWizard::importRecording()
{
    rpui::chooseAudioFile (this, chooser, "Choose a recording of a clap, balloon pop or starter pistol",
                           [this] (std::unique_ptr<InputStream> stream, String name)
    {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> reader (stream != nullptr ? fm.createReaderFor (std::move (stream)) : nullptr);
        if (reader == nullptr)
        {
            rpui::showMessage (this, "Couldn't open file", "Try a WAV or AIFF recording.");
            return;
        }
        const int len = (int) std::min (reader->lengthInSamples, (int64) (reader->sampleRate * 120.0));
        AudioBuffer<float> buf ((int) reader->numChannels, len);
        reader->read (&buf, 0, len, 0, true, true);
        recording.assign ((size_t) len, 0.0f);
        for (int c = 0; c < buf.getNumChannels(); ++c)
            for (int i = 0; i < len; ++i) recording[(size_t) i] += buf.getSample (c, i) / (float) buf.getNumChannels();
        recordingRate = reader->sampleRate;
        importedName = name;
        correctionBox.setItemEnabled (3, ! refClap.empty());
        correctionBox.setSelectedId (1, dontSendNotification); // balloons/pistols are already full-range
        runProcessing();
        if (result.ok) goTo (Step::result);
        else rpui::showMessage (this, "No impulse found", result.error);
    });
}

void CaptureWizard::runProcessing()
{
    if (method == Method::sweep)
    {
        result = rp::processSweepRecording (recording.data(), (int) recording.size(), sweepUsed, recordingRate,
                                            RoomprintProcessor::sweepF1, sweepF2);
    }
    else
    {
        rp::ClapSettings cs;
        const int sel = correctionBox.getSelectedId();
        cs.correction = sel == 1 ? rp::Correction::none : sel == 3 ? rp::Correction::reference : rp::Correction::generic;
        cs.averageClaps = averageToggle.getToggleState();
        const bool useRef = cs.correction == rp::Correction::reference && ! refClap.empty()
                            && std::abs (recordingRate - proc.getCurrentSampleRate()) < 1.0;
        result = rp::processImpulseRecording (recording.data(), (int) recording.size(), recordingRate, cs,
                                              useRef ? refClap.data() : nullptr, useRef ? (int) refClap.size() : 0);
    }
    if (step == Step::result) showResult();
}

void CaptureWizard::showResult()
{
    if (! result.ok) { stats.setText (result.error, dontSendNotification); return; }

    String what = method == Method::sweep ? String ("Sine sweep")
                : method == Method::import ? (importedName.isNotEmpty() ? importedName : String ("Imported recording"))
                : String ("Claps");
    resultView.setIR (result.ir, result.sampleRate, result.rt60Seconds, what);

    String s;
    if (method != Method::sweep)
        s << "Found " << result.impulsesFound << (result.impulsesFound == 1 ? " impulse" : " impulses")
          << (result.impulsesUsed > 1 ? U (" \xc2\xb7 averaged ") + String (result.impulsesUsed) : String (U (" \xc2\xb7 used the best one"))) << "   ";
    s << "Reverb time (RT60): " << (result.rt60Seconds > 0 ? String (result.rt60Seconds, 2) + " s" : String ("n/a"))
      << "   Quality: " << result.qualityLabel() << " (" << String (roundToInt (result.snrDb)) << " dB above noise)";
    stats.setText (s, dontSendNotification);

    String w;
    if (result.warnings.isEmpty()) w = U ("\xe2\x9c\x93 Clean capture. Press \"Use as reverb\" to play through it, or export the WAV for other apps.");
    for (auto& line : result.warnings) w << U ("\xe2\x80\xa2 ") << line << "\n";
    warningsBox.setText (w.trimEnd(), false);
    warningsBox.setColour (TextEditor::textColourId, result.warnings.isEmpty() ? rpui::Colours::good : rpui::Colours::warn);
    warningsBox.applyColourToAllText (result.warnings.isEmpty() ? rpui::Colours::good : rpui::Colours::warn);

    if (nameEditor.isEmpty() || nameEditor.getText().startsWith ("Room "))
        nameEditor.setText (method == Method::import && importedName.isNotEmpty()
                              ? importedName + " IR"
                              : "Room " + Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M"), false);
}

void CaptureWizard::useResult()
{
    if (! result.ok) return;
    AudioBuffer<float> ir (result.ir);
    proc.setSourceIR (std::move (ir), result.sampleRate, nameEditor.getText().trim().isEmpty() ? String ("My room") : nameEditor.getText().trim(), true);
    if (onStatus) onStatus ("Loaded \"" + proc.getIRName() + "\" into the reverb");
    if (onUseAsReverb) onUseAsReverb();
}

void CaptureWizard::exportResult()
{
    if (! result.ok) return;
    PopupMenu m;
    m.addItem (1, "Stereo WAV (recommended for most reverbs)");
    m.addItem (2, "Mono WAV (exactly as measured)");
    m.showMenuAsync (rpui::menuFor (&exportButton), [this] (int r)
    {
        if (r == 0) return;
        AudioBuffer<float> ir = r == 1 ? rp::monoToStereo (result.ir, result.sampleRate) : result.ir;
        if (r == 1) { const float mag = ir.getMagnitude (0, ir.getNumSamples()); if (mag > 0) ir.applyGain (0.9f / mag); }
        rpui::exportWav (this, chooser, ir, result.sampleRate, nameEditor.getText(), [this] (bool ok, String msg)
        {
            if (onStatus) onStatus (msg);
            if (! ok) rpui::showMessage (this, "Export failed", msg);
        });
    });
}

//==============================================================================
void CaptureWizard::paint (Graphics& g)
{
    g.fillAll (rpui::Colours::bg);
    if (step == Step::choose) return;
    // progress dots
    const int total = method == Method::sweep ? 2 : 4;
    int current = 0;
    switch (step)
    {
        case Step::setup: case Step::sweepSetup: current = 1; break;
        case Step::reference: case Step::sweepRun: current = 2; break;
        case Step::record: current = 3; break;
        case Step::result: current = total; break;
        case Step::choose: default: break;
    }
    const int r = 5, gap = 8;
    int x = 18, y = title.getBottom() + 4;
    for (int i = 1; i <= total; ++i, x += r * 2 + gap)
    {
        g.setColour (i <= current ? rpui::Colours::accent : rpui::Colours::line);
        g.fillEllipse ((float) x, (float) y, (float) r * 2, (float) r * 2);
    }
}

void CaptureWizard::resized() { layoutStep(); }

void CaptureWizard::layoutStep()
{
    auto r = getLocalBounds().reduced (16, 12);
    const bool narrow = r.getWidth() < 600;

    auto head = r.removeFromTop (32);
    stepLabel.setBounds (head.removeFromRight (170));
    title.setBounds (head);
    r.removeFromTop (step == Step::choose ? 6 : 18);

    auto buttonRow = [&] (std::initializer_list<Button*> left, std::initializer_list<Button*> right)
    {
        auto row = r.removeFromBottom (44);
        r.removeFromBottom (10);
        const int bw = narrow ? (row.getWidth() - 8 * (int) (left.size() + right.size() - 1)) / (int) (left.size() + right.size()) : 150;
        for (auto* b : left)  { b->setBounds (row.removeFromLeft (bw)); row.removeFromLeft (8); }
        for (auto* b : right) { b->setBounds (row.removeFromRight (bw)); row.removeFromRight (8); }
    };

    switch (step)
    {
        case Step::choose:
        {
            body.setBounds (r.removeFromTop (narrow ? 90 : 56));
            r.removeFromTop (10);
            auto cards = r.removeFromTop (jmin (r.getHeight(), narrow ? 330 : 190));
            if (narrow)
            {
                const int h = (cards.getHeight() - 20) / 3;
                for (auto* c : { &clapCard, &sweepCard, &importCard }) { c->setBounds (cards.removeFromTop (h)); cards.removeFromTop (10); }
            }
            else
            {
                const int w = (cards.getWidth() - 24) / 3;
                for (auto* c : { &clapCard, &sweepCard, &importCard }) { c->setBounds (cards.removeFromLeft (w)); cards.removeFromLeft (12); }
            }
            r.removeFromTop (14);
            chooseHint.setBounds (r.removeFromTop (130));
            break;
        }
        case Step::setup:
            buttonRow ({ &backButton }, { &nextButton });
            levelStatus.setBounds (r.removeFromBottom (26));
            meter.setBounds (r.removeFromBottom (20));
            r.removeFromBottom (8);
            body.setBounds (r);
            break;

        case Step::reference:
            buttonRow ({ &backButton }, { &nextButton, &skipButton });
            refStatus.setBounds (r.removeFromBottom (26));
            refButton.setBounds (r.removeFromBottom (48).withSizeKeepingCentre (jmin (r.getWidth(), 280), 48));
            r.removeFromBottom (8);
            meter.setBounds (r.removeFromBottom (16));
            r.removeFromBottom (8);
            body.setBounds (r);
            break;

        case Step::record:
        {
            buttonRow ({ &backButton }, {});
            if (narrow)
            {
                // Phone width: a lone Back button would fill the whole row and cover Record, so share the row.
                auto row = backButton.getBounds();
                backButton.setBounds (row.removeFromLeft (row.getWidth() / 3 - 4));
                row.removeFromLeft (8);
                recordButton.setBounds (row);
            }
            else recordButton.setBounds (backButton.getBounds().withX (r.getCentreX() - 90).withWidth (180));
            recInfo.setBounds (r.removeFromBottom (24));
            meter.setBounds (r.removeFromBottom (14));
            r.removeFromBottom (6);
            const int bodyH = jmin (r.getHeight() / 2, narrow ? 170 : 110);
            body.setBounds (r.removeFromTop (bodyH));
            r.removeFromTop (8);
            live.setBounds (r);
            break;
        }
        case Step::sweepSetup:
            buttonRow ({ &backButton }, { &sweepButton });
            levelStatus.setBounds (r.removeFromBottom (24));
            meter.setBounds (r.removeFromBottom (16));
            r.removeFromBottom (8);
            body.setBounds (r);
            break;

        case Step::sweepRun:
            buttonRow ({ &backButton }, {});
            recInfo.setBounds (r.removeFromBottom (24));
            meter.setBounds (r.removeFromBottom (14));
            r.removeFromBottom (6);
            body.setBounds (r.removeFromTop (50));
            live.setBounds (r);
            break;

        case Step::result:
        {
            if (narrow)
            {
                auto row2 = r.removeFromBottom (44); r.removeFromBottom (8);
                auto row1 = r.removeFromBottom (44); r.removeFromBottom (10);
                useButton.setBounds (row1.removeFromLeft (row1.getWidth() / 2 - 4)); row1.removeFromLeft (8); exportButton.setBounds (row1);
                retakeButton.setBounds (row2.removeFromLeft (row2.getWidth() / 2 - 4)); row2.removeFromLeft (8); startOverButton.setBounds (row2);
            }
            else buttonRow ({ &startOverButton, &retakeButton }, { &useButton, &exportButton });

            auto nameRow = r.removeFromBottom (34);
            nameLabel.setBounds (nameRow.removeFromLeft (50));
            nameEditor.setBounds (nameRow.removeFromLeft (jmin (nameRow.getWidth(), 360)));
            r.removeFromBottom (8);
            if (method != Method::sweep)
            {
                auto opt = r.removeFromBottom (narrow ? 72 : 34);
                if (narrow)
                {
                    auto a = opt.removeFromTop (34); correctionLabel.setBounds (a.removeFromLeft (150)); correctionBox.setBounds (a);
                    opt.removeFromTop (4); averageToggle.setBounds (opt);
                }
                else
                {
                    correctionLabel.setBounds (opt.removeFromLeft (150));
                    correctionBox.setBounds (opt.removeFromLeft (220));
                    opt.removeFromLeft (20);
                    averageToggle.setBounds (opt);
                }
                r.removeFromBottom (8);
            }
            warningsBox.setBounds (r.removeFromBottom (narrow ? 90 : 66));
            r.removeFromBottom (6);
            stats.setBounds (r.removeFromBottom (narrow ? 42 : 24));
            r.removeFromBottom (4);
            resultView.setBounds (r);
            break;
        }
    }
}
