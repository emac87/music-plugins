#include "Band.h"

namespace od
{
void Band::updateFilters (const float* v)
{
    auto changed = [this] (int i, float x) { if (cache[i] == x) return false; cache[i] = x; return true; };
    const int t = (int) v[bFiltType];
    if (changed (0, (float) t) | changed (1, v[bFiltFreq]) | changed (2, v[bFiltRes]))
    {
        const float f = v[bFiltFreq], r = v[bFiltRes], q = 0.6f * std::pow (25.0f, r);
        if (t == ftVowel)
        {
            // The filter frequency sweeps through A - E - I - O - U
            static const float F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 300, 2200, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
            const float p = clampf (std::log (f / 20.0f) / std::log (1000.0f), 0, 1) * 4.0f;
            const int i = std::min ((int) p, 3);
            for (int k = 0; k < 3; ++k) fc[k].pass (F[i][k] * std::pow (F[i + 1][k] / F[i][k], p - (float) i), 3.0f + 12.0f * r, fs);
        }
        else if (t == ftPeak) fc[0].bell (f, 1.0f + 6.0f * r, 6.0f + 18.0f * r, fs);
        else { fc[0].pass (f, q, fs); fc[1].pass (f, 0.7f, fs); }
    }
    if (changed (3, v[bBass]))     ec[0].lowShelf (140, 0.7f, v[bBass], fs);
    if (changed (4, v[bMid]))      ec[1].bell (750, 0.6f, v[bMid], fs);
    if (changed (5, v[bTreble]))   ec[2].bell (3200, 0.6f, v[bTreble], fs);
    if (changed (6, v[bPresence])) ec[3].highShelf (7500, 0.7f, v[bPresence], fs);
}

void Band::runFilter (float* w[2], int n, int type)
{
    for (int ch = 0; ch < 2; ++ch)
    {
        float* x = w[ch]; Svf &f0 = filt[0][ch], &f1 = filt[1][ch], &f2 = filt[2][ch];
        switch (type)
        {
            case ftLp12:  for (int i = 0; i < n; ++i) x[i] = f0.lp (x[i], fc[0]); break;
            case ftLp24:  for (int i = 0; i < n; ++i) x[i] = f1.lp (f0.lp (x[i], fc[0]), fc[1]); break;
            case ftHp12:  for (int i = 0; i < n; ++i) x[i] = f0.hp (x[i], fc[0]); break;
            case ftHp24:  for (int i = 0; i < n; ++i) x[i] = f1.hp (f0.hp (x[i], fc[0]), fc[1]); break;
            case ftBand:  for (int i = 0; i < n; ++i) x[i] = f0.bp (x[i], fc[0]) * 1.5f; break;
            case ftNotch: for (int i = 0; i < n; ++i) { const float v = x[i]; x[i] = v - f0.bp (v, fc[0]); } break;
            case ftPeak:  for (int i = 0; i < n; ++i) x[i] = f0.eq (x[i], fc[0]); break;
            case ftVowel: for (int i = 0; i < n; ++i) { const float v = x[i]; x[i] = 2.2f * (f0.bp (v, fc[0]) + 0.7f * f1.bp (v, fc[1]) + 0.4f * f2.bp (v, fc[2])); } break;
            default: break;
        }
    }
}

void Band::runStages (float* w[2], int n, int routing)
{
    const size_t bytes = sizeof (float) * (size_t) n;
    auto both = [&] (int s, float* l, float* r) { stages[s].process (l, 0, n); stages[s].process (r, 1, n); };
    switch (routing)
    {
        case rParallel:
        {
            int count = 0;
            for (auto& s : stages) count += s.active() ? 1 : 0;
            if (count == 0) return;
            float* sum[2] = { b2[0], b2[1] };
            std::memset (sum[0], 0, bytes); std::memset (sum[1], 0, bytes);
            for (int s = 0; s < numStages; ++s)
            {
                if (! stages[s].active()) continue;
                std::memcpy (a[0], w[0], bytes); std::memcpy (a[1], w[1], bytes);
                both (s, a[0], a[1]);
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) sum[ch][i] += a[ch][i];
            }
            const float g = 1.0f / (float) count;
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) w[ch][i] = sum[ch][i] * g;
            break;
        }
        case rPairs:      // 1 > 2 next to 3 > 4
        {
            const bool p1 = stages[0].active() || stages[1].active(), p2 = stages[2].active() || stages[3].active();
            if (p1 && p2)
            {
                std::memcpy (a[0], w[0], bytes); std::memcpy (a[1], w[1], bytes);
                both (0, w[0], w[1]); both (1, w[0], w[1]); both (2, a[0], a[1]); both (3, a[0], a[1]);
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) w[ch][i] = 0.5f * (w[ch][i] + a[ch][i]);
            }
            else for (int s = 0; s < numStages; ++s) both (s, w[0], w[1]);
            break;
        }
        case rMidSide:    // 1 > 2 on the middle, 3 > 4 on the sides
            for (int i = 0; i < n; ++i) { const float l = w[0][i], r = w[1][i]; w[0][i] = 0.5f * (l + r); w[1][i] = 0.5f * (l - r); }
            stages[0].process (w[0], 0, n); stages[1].process (w[0], 0, n);
            stages[2].process (w[1], 1, n); stages[3].process (w[1], 1, n);
            for (int i = 0; i < n; ++i) { const float m = w[0][i], s = w[1][i]; w[0][i] = m + s; w[1][i] = m - s; }
            break;
        default:
            for (int s = 0; s < numStages; ++s) both (s, w[0], w[1]);
            break;
    }
}

void Band::process (float* const dry[2], float* outL, float* outR, float* dryL, float* dryR, int n,
                    const float* v, bool audible, bool midSide, bool autoGain, bool freeFb)
{
    jassert (n <= maxN);
    updateFilters (v);
    const bool on = v[bOn] > 0.5f;
    const float mixT = on ? v[bMix] : 0.0f, lvl = v[bLevel] <= -47.9f ? 0.0f : dbToLin (v[bLevel]);
    const float pan = v[bLevelPan];
    const float lt[2] = { lvl * std::min (1.0f, 1.0f - pan), lvl * std::min (1.0f, 1.0f + pan) };
    const float aud = audible ? 1.0f : 0.0f, wt = aud * mixT, dt = aud * (1.0f - mixT);
    const float period = clampf (fs / v[bFbFreq], 3.0f, (float) fbMask - 8.0f);

    const int routing = (int) v[bRouting];
    float loop = 1.0f;
    for (int s = 0; s < numStages; ++s)
    {
        const float* p = v + bCount + s * sCount;
        StageSettings st;
        st.type = (int) p[sType]; st.on = p[sOn] > 0.5f; st.drive = p[sDrive]; st.chr = p[sChar]; st.bias = p[sBias] * 0.8f; st.tone = p[sTone];
        st.mix = p[sMix]; st.levelDb = p[sLevel]; st.autoGain = autoGain;
        st.drivePanDb[0] = -12.0f * v[bDrivePan]; st.drivePanDb[1] = 12.0f * v[bDrivePan];
        stages[s].begin (st, n);
        loop = routing == rSerial ? loop * std::max (1.0f, stages[s].smallSignalGain()) : std::max (loop, stages[s].smallSignalGain());
    }
    // "Restricted" feedback stays just below howling no matter how much drive there is
    const float fbT = v[bFbAmt] * (freeFb ? 1.15f : 0.88f / std::max (1.0f, loop));
    if (first)
    {
        wet.snap (wt); dryG.snap (dt); lev[0].snap (lt[0]); lev[1].snap (lt[1]); width.snap (v[bWidth]); fbG.snap (fbT); fbD.snap (period); dyn.snap (1); first = false;
    }
    wet.begin (wt, n); dryG.begin (dt, n); lev[0].begin (lt[0], n); lev[1].begin (lt[1], n); width.begin (v[bWidth], n); fbG.begin (fbT, n); fbD.begin (period, n);

    float* w[2] = { buf[0], buf[1] };
    const size_t bytes = sizeof (float) * (size_t) n;
    std::memcpy (w[0], dry[0], bytes); std::memcpy (w[1], dry[1], bytes);

    // ---- level detector and dynamics (right: heavy compression, left: gate)
    const float ka = onePoleK (70.0f, fs), kr = onePoleK (1.6f, fs);
    float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        const float e = std::max (std::abs (w[0][i]), std::abs (w[1][i]));
        pk = std::max (pk, e);
        env += (e > env ? ka : kr) * (e - env);
    }
    inPeak = std::max (pk, inPeak);
    const bool idle = wet.cur == 0 && wt == 0;
    if (! idle)
    {
        const float dy = v[bDyn];
        float gdb = 0;
        if (dy > 0.001f)
        {
            const float lv = linToDb (env * 1.3f), th = -6.0f - 34.0f * dy, over = lv - th, slope = 0.5f + 0.45f * dy;
            gdb = (over > 0 ? -over * slope : 0.0f) + (-th - 12.0f > 0 ? (-th - 12.0f) * slope * 0.75f : 0.0f);
        }
        else if (dy < -0.001f)
        {
            const float lv = linToDb (env * 1.3f), th = -62.0f - 50.0f * dy;
            gdb = lv < th ? std::max (-80.0f, (lv - th) * (1.0f - 5.0f * dy)) : 0.0f;
        }
        dynGainDb = gdb;
        dyn.begin (dbToLin (gdb), n);
        if (dyn.cur != 1.0f || dyn.inc != 0) for (int i = 0; i < n; ++i) { const float g = dyn.at (i); w[0][i] *= g; w[1][i] *= g; }
        dyn.end (n);

        const int ft = (int) v[bFiltType]; const bool post = v[bFiltPost] > 0.5f;
        if (ft != ftOff && ! post) runFilter (w, n, ft);

        // ---- stages, with the feedback loop around them
        if (fbG.cur > 1.0e-5f || fbT > 0)
        {
            const float kdc = onePoleK (25.0f, fs), klp = onePoleK (9000.0f, fs);
            int done = 0;
            while (done < n)
            {
                const float dNow = std::min (fbD.at (done), period);
                const int m = std::min (n - done, std::max (1, (int) dNow - 2));
                float* p[2] = { w[0] + done, w[1] + done };
                for (int i = 0; i < m; ++i)
                {
                    const float dl = std::max ((float) m + 1.0f, fbD.at (done + i)) , g = fbG.at (done + i);
                    const float rp = (float) ((fbW + i) & fbMask) - dl, fl = std::floor (rp); const int ix = (int) fl; const float fr = rp - fl;
                    for (int ch = 0; ch < 2; ++ch)
                        p[ch][i] += g * lerp (fb[ch][(size_t) (ix & fbMask)], fb[ch][(size_t) ((ix + 1) & fbMask)], fr);
                }
                runStages (p, m, routing);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < m; ++i)
                    {
                        const float y = p[ch][i];
                        fbDc[ch] += kdc * (y - fbDc[ch]); fbLp[ch] += klp * (y - fbDc[ch] - fbLp[ch]);
                        fb[ch][(size_t) ((fbW + i) & fbMask)] = tsat (fbLp[ch]);
                    }
                fbW = (fbW + m) & fbMask;
                done += m;
            }
        }
        else runStages (w, n, routing);

        if (ft != ftOff && post) runFilter (w, n, ft);
        for (int e = 0; e < 4; ++e)
        {
            if (std::abs (v[bBass + e]) < 0.01f) { eq[e][0].reset(); eq[e][1].reset(); continue; }
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) w[ch][i] = eq[e][ch].eq (w[ch][i], ec[e]);
        }

        float op = 0;
        for (int i = 0; i < n; ++i)
        {
            float l = w[0][i] * lev[0].at (i), r = w[1][i] * lev[1].at (i);
            const float wd = width.at (i);
            if (midSide) r *= wd;
            else { const float m = 0.5f * (l + r), s = 0.5f * (l - r) * wd; l = m + s; r = m - s; }
            const float g = wet.at (i);
            l *= g; r *= g;
            outL[i] += l; outR[i] += r;
            op = std::max (op, std::max (std::abs (l), std::abs (r)));
        }
        outPeak = std::max (outPeak, op);
    }
    for (auto& s : stages) s.end();
    if (dryG.cur != 0 || dt != 0)
        for (int i = 0; i < n; ++i) { const float g = dryG.at (i); outL[i] += dry[0][i] * g; outR[i] += dry[1][i] * g; }
    for (int i = 0; i < n; ++i) { dryL[i] += dry[0][i]; dryR[i] += dry[1][i]; }
    if (idle || dt > 0.5f) outPeak = std::max (outPeak, pk * dt);
    wet.end (n); dryG.end (n); lev[0].end (n); lev[1].end (n); width.end (n); fbG.end (n); fbD.end (n);
}
}
