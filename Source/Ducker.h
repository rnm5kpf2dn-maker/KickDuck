#pragma once
#include <algorithm>
#include <cmath>

// Kick seviyesine gore 808'e uygulanacak kazanci hesaplar.
struct Ducker
{
    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset() { env = 0; ref = floorLevel; gain = 1; hold = 0; }

    // kick: sidechain sinyalinin o anki mutlak tepe degeri
    float process (float kick, float amount, float attackMs, float releaseMs)
    {
        // Zarf: aninda yukselir, 25 ms tutar (50 Hz'lik kick'te titremesin), sonra duser.
        if (kick >= env)      { env = kick; hold = int (0.025 * sampleRate); }
        else if (hold > 0)    { --hold; }
        else                  { env *= coeff (15.0f); }

        // Referans: kick'in yakin zamandaki en yuksek seviyesi. Boylece threshold gerekmez.
        ref = std::max ({ env, ref * coeff (3000.0f), floorLevel });

        const float trigger = env > floorLevel ? std::min (1.0f, 2.0f * env / ref) : 0.0f;
        const float target  = 1.0f - amount * trigger;
        const float c       = coeff (target < gain ? attackMs : releaseMs);
        gain = target + c * (gain - target);
        return gain;
    }

private:
    float coeff (float ms) const { return std::exp (-1.0f / float (0.001 * ms * sampleRate)); }

    static constexpr float floorLevel = 0.01f; // -40 dB alti yok sayilir
    double sampleRate = 44100.0;
    float env = 0, ref = floorLevel, gain = 1;
    int hold = 0;
};
