// DereverbEngine.h
// Dependency-free spectral de-reverb (late-reverberation suppression).
//
// Method: STFT (2048 / 75% overlap, Hann) with a statistical late-reverb model
// in the spirit of Lebart et al. / Habets. For every bin we predict how much of
// the CURRENT frame's power is just the decaying tail of earlier sound:
//
//     tail[k,t] = exp(-2*Delta*earlyTime) * Track[k, t - Nd]
//     Delta     = 3*ln(10) / RT60
//
// where Track is a decaying peak-follower of the (frequency-smoothed) power
// spectrum. A Wiener-style gain then removes that predicted tail power and
// keeps onsets and direct sound. Gains are smoothed over frequency and time to
// limit "musical noise" artefacts.
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstring>

namespace dvb
{
struct Params
{
    float amount      = 0.6f;   // 0..1   how hard to subtract the predicted tail
    float rt60        = 0.8f;   // sec    estimated decay time of the room
    float earlyMs     = 40.0f;  // ms     direct/early vs late boundary
    float maxReduceDb = 15.0f;  // dB     floor on reduction (lower = safer)
    float smoothing   = 0.5f;   // 0..1   time smoothing of the gain (higher = smoother)
    float mix         = 1.0f;   // 0..1   dry/wet
    float outGainDb   = 0.0f;   // dB
    bool  removedOnly = false;  // listen to what is being removed
};

class FFT
{
public:
    explicit FFT (int n) : n_ (n), cosT_ (n / 2), sinT_ (n / 2), rev_ (n)
    {
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev_[(size_t) i] = r;
        }
        const double twoPi = 6.283185307179586476925286766559;
        for (int i = 0; i < n / 2; ++i)
        {
            cosT_[(size_t) i] = (float) std::cos (twoPi * i / n);
            sinT_[(size_t) i] = (float) -std::sin (twoPi * i / n);
        }
    }

    // In-place complex FFT. Inverse is UNSCALED.
    void transform (float* re, float* im, bool inverse) const
    {
        for (int i = 0; i < n_; ++i)
        {
            const int j = rev_[(size_t) i];
            if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }
        for (int len = 2; len <= n_; len <<= 1)
        {
            const int half = len >> 1, step = n_ / len;
            for (int i = 0; i < n_; i += len)
                for (int j = 0; j < half; ++j)
                {
                    const float wr = cosT_[(size_t) (j * step)];
                    const float wi = inverse ? -sinT_[(size_t) (j * step)] : sinT_[(size_t) (j * step)];
                    const int a = i + j, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi;
                    const float ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr;        im[a] += ti;
                }
        }
    }

private:
    int n_;
    std::vector<float> cosT_, sinT_;
    std::vector<int> rev_;
};

class Channel
{
public:
    static constexpr int N = 2048;
    static constexpr int H = 512;
    static constexpr int BINS = N / 2 + 1;
    static constexpr int MASK = N - 1;
    static constexpr int HIST = 64;
    static constexpr int latencySamples = N;   // reported to the host

    Channel() : fft_ (N)
    {
        win_.resize (N); re_.assign (N, 0.f); im_.assign (N, 0.f);
        inBuf_.assign (N, 0.f); acc_.assign (N, 0.f); outQ_.assign (H, 0.f);
        const double twoPi = 6.283185307179586476925286766559;
        for (int i = 0; i < N; ++i)
            win_[(size_t) i] = (float) (0.5 - 0.5 * std::cos (twoPi * i / N)); // periodic Hann
        double wsum = 0.0;                                                     // Hann^2 overlap-add gain
        for (int m = 0; m < N / H; ++m) wsum += std::pow ((double) win_[(size_t) (m * H)], 2.0);
        olaScale_ = (float) (1.0 / ((double) N * wsum));

        P_.assign (BINS, 0.f); Ps_.assign (BINS, 0.f); g_.assign (BINS, 1.f);
        gs_.assign (BINS, 1.f); gf_.assign (BINS, 1.f);
        track_.assign ((size_t) HIST * BINS, 0.f);
    }

    void prepare (double sampleRate) { sr_ = sampleRate; reset(); }

    void reset()
    {
        std::fill (inBuf_.begin(), inBuf_.end(), 0.f);
        std::fill (acc_.begin(), acc_.end(), 0.f);
        std::fill (outQ_.begin(), outQ_.end(), 0.f);
        std::fill (track_.begin(), track_.end(), 0.f);
        std::fill (gs_.begin(), gs_.end(), 1.f);
        wp_ = 0; rd_ = 0; cnt_ = 0; hpos_ = 0;
    }

    void setParams (const Params& p) { p_ = p; }

    float process (float x)
    {
        const float dry = inBuf_[(size_t) wp_];           // x[n - N], aligned with the wet path
        inBuf_[(size_t) wp_] = x;
        wp_ = (wp_ + 1) & MASK;

        const float wet = outQ_[(size_t) rd_++];
        if (++cnt_ == H) { cnt_ = 0; processFrame(); rd_ = 0; }

        const float gain = std::pow (10.0f, p_.outGainDb * 0.05f);
        if (p_.removedOnly) return (dry - wet) * gain;
        return (dry * (1.0f - p_.mix) + wet * p_.mix) * gain;
    }

private:
    void processFrame()
    {
        for (int i = 0; i < N; ++i)
        {
            re_[(size_t) i] = inBuf_[(size_t) ((wp_ + i) & MASK)] * win_[(size_t) i];
            im_[(size_t) i] = 0.f;
        }
        fft_.transform (re_.data(), im_.data(), false);

        for (int k = 0; k < BINS; ++k)
            P_[(size_t) k] = re_[(size_t) k] * re_[(size_t) k] + im_[(size_t) k] * im_[(size_t) k];

        // 5-bin smoothing of the power spectrum -> steadier tail/ratio estimates
        for (int k = 0; k < BINS; ++k)
        {
            float s = 0.f; int c = 0;
            for (int j = -2; j <= 2; ++j)
            {
                const int kk = k + j;
                if (kk >= 0 && kk < BINS) { s += P_[(size_t) kk]; ++c; }
            }
            Ps_[(size_t) k] = s / (float) c;
        }

        const float rt60 = std::max (0.1f, p_.rt60);
        const float d    = std::exp (-13.8155106f * (float) H / (rt60 * (float) sr_)); // per-hop power decay
        const int   Nd   = std::clamp ((int) std::lround (p_.earlyMs * 0.001 * sr_ / H), 1, HIST - 2);
        const float dNd  = std::pow (d, (float) Nd);
        const float beta = p_.amount * 3.0f;
        const float floorLin = std::pow (10.0f, -std::abs (p_.maxReduceDb) * 0.05f);
        const float floorSq  = floorLin * floorLin;

        const int prev = (hpos_ + HIST - 1) % HIST;
        const int cur  = hpos_;
        const int old  = (hpos_ + HIST - Nd) % HIST;
        float* tCur  = &track_[(size_t) cur  * BINS];
        float* tPrev = &track_[(size_t) prev * BINS];
        float* tOld  = &track_[(size_t) old  * BINS];

        for (int k = 0; k < BINS; ++k)
        {
            tCur[k] = std::max (Ps_[(size_t) k], d * tPrev[k]);       // decaying peak follower
            const float tail = dNd * tOld[k];                         // predicted late reverb power
            // Steep (cubic) dependence on tail/power: bins that merely sit at the predicted
            // tail level are attacked; sustained direct sound (power well above tail) is left alone.
            const float q = tail / (Ps_[(size_t) k] + 1e-12f);
            const float ratio = beta * q * q * q;
            g_[(size_t) k] = std::sqrt (std::max (1.0f - ratio, floorSq));
        }

        // smooth gains across frequency (3-tap), then in time (fast open, slow close)
        for (int k = 0; k < BINS; ++k)
        {
            const float a = g_[(size_t) std::max (k - 1, 0)];
            const float b = g_[(size_t) k];
            const float c = g_[(size_t) std::min (k + 1, BINS - 1)];
            gf_[(size_t) k] = 0.25f * a + 0.5f * b + 0.25f * c;
        }
        const float rel = 0.85f * p_.smoothing;
        for (int k = 0; k < BINS; ++k)
        {
            float& s = gs_[(size_t) k];
            const float g = gf_[(size_t) k];
            if (g > s) s += (g - s) * 0.7f; else s = s * rel + g * (1.0f - rel);
        }

        for (int k = 0; k < N; ++k)
        {
            const float g = gs_[(size_t) (k <= N / 2 ? k : N - k)];
            re_[(size_t) k] *= g; im_[(size_t) k] *= g;
        }
        fft_.transform (re_.data(), im_.data(), true);

        for (int i = 0; i < N; ++i)
            acc_[(size_t) i] += re_[(size_t) i] * win_[(size_t) i] * olaScale_;
        std::memcpy (outQ_.data(), acc_.data(), sizeof (float) * H);
        std::memmove (acc_.data(), acc_.data() + H, sizeof (float) * (N - H));
        std::fill (acc_.begin() + (N - H), acc_.end(), 0.f);

        hpos_ = (hpos_ + 1) % HIST;
    }

    FFT fft_;
    Params p_;
    double sr_ = 44100.0;
    std::vector<float> win_, re_, im_, inBuf_, acc_, outQ_, P_, Ps_, g_, gs_, gf_, track_;
    float olaScale_ = 1.f;
    int wp_ = 0, rd_ = 0, cnt_ = 0, hpos_ = 0;
};
} // namespace dvb
