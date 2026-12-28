/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* track_impl.h -- the channel tracker: soft bits that use all 79 symbols together.
 *
 * The other soft bits compare tones within groups of 1, 2 or 3 symbols, and know nothing of
 * the phase from one group to the next. But the phase of a transmission is continuous, and
 * it only drifts slowly on its way, so what the other symbols say about the phase helps to
 * tell the tones of this one apart. The 21 sync symbols, whose tones are known, help most.
 *
 * The channel multiplies the signal by a complex gain: one of TRK_LEVELS amplitudes and
 * TRK_PHASES phases, which wander from symbol to symbol. The forward-backward algorithm gives
 * the probability of every tone of every symbol, given all the others. How fast the gain
 * wanders is not known, nor the last bit of frequency offset, so TRK_MODELS combinations are
 * run and averaged, each with the probability that it explains the recording. That
 * probability against noise alone also tells if there is a signal at all.
 *
 * Included by kernels.c, once for each target. */
KIN v8f KN(exp8)(v8f x) {                                      /* e^x for x <= 0, relative error < 1e-4 */
    x = MAX8(x, SET8(EXP_MIN));
    v8i n = __builtin_convertvector(x*SET8(ONE_OVER_LN2) - SET8(0.5f), v8i);
    v8f k = __builtin_convertvector(n, v8f), f = (x - k*SET8(LN2_A)) - k*SET8(LN2_B);
    v8f p = SET8(EXP_X4)*f + SET8(EXP_X3); p = p*f + SET8(0.5f); p = p*f + SET8(1.0f); p = p*f + SET8(1.0f);
    return (v8f)((v8i)p + (n << FLOAT_EXP_SHIFT));
}
/* Natural logarithm, relative error < 1e-9. Those of the C libraries differ in the last digit, and so would the decodes. */
KIN double KN(ln)(double x) {
    union { double d; uint64_t u; } v = {x};
    int e = (int)(v.u >> DOUBLE_EXP_SHIFT) - DOUBLE_EXP_BIAS;
    v.u = (v.u & DOUBLE_FRACTION) | DOUBLE_ONE; if (v.d > SQRT2) { v.d *= 0.5; e++; }
    double s = (v.d - 1.0)/(v.d + 1.0), q = s*s;               /* ln x = 2 artanh((x-1)/(x+1)) */
    return e*LN2 + 2.0*s*(1.0 + q*(1.0/3 + q*(1.0/5 + q*(1.0/7 + q*(1.0/9 + q*(1.0/11))))));
}
static inline int KN(sync_symbol)(int k) {                     /* its number in the Costas array, or -1 */
    int c = k < NCOSTAS ? k : k >= ICOS3 ? k - ICOS3 : k - ICOS2;
    return c >= 0 && c < NCOSTAS ? c : -1;
}
#define DATA_SYMBOL(k) ((k) - NCOSTAS - ((k) > ICOS2 ? NCOSTAS : 0))
#define ERASED(p) ((p)[0] + (p)[1] == 0.0f)                    /* outside the recording */

/* Power of the noise in a tone and of the signal, from the sync symbols. Symbols with far more noise than
 * most, from a pulse, do not count. */
KFN void KN(track_levels)(const demod_t *d, float *noise, float *power) {
    static const int icos7[NCOSTAS] = COSTAS_ARRAY;
    float on[NCOSTAS_ARRAYS*NCOSTAS], off[NCOSTAS_ARRAYS*NCOSTAS], sorted[NCOSTAS_ARRAYS*NCOSTAS]; int n = 0;
    for (int a = 0; a < NCOSTAS_ARRAYS; a++) for (int i = 0; i < NCOSTAS; i++) {
        const float *p = d->s2[a*ICOS2 + i]; if (ERASED(p)) continue;
        on[n] = p[icos7[i]]; off[n] = KN(hsum)(LD8(p)) - on[n];
        int j = n; for (; j > 0 && sorted[j-1] > off[n]; j--) sorted[j] = sorted[j-1];
        sorted[j] = off[n++];
    }
    float sn = 0.0f, ss = 0.0f; int m = 0;
    for (int i = 0; i < n; i++) if (off[i] <= TRK_PULSE*sorted[n/2]) { sn += off[i]; ss += on[i]; m++; }
    if (m == 0) m = 1;
    sn = sn/(float)((NTONES-1)*m); ss = ss/(float)m - sn;
    if (ss < TRK_SNR_MIN*sn) ss = TRK_SNR_MIN*sn;
    if (sn < ss/TRK_SNR_MAX) sn = ss/TRK_SNR_MAX;              /* no need to tell strong signals apart */
    *noise = sn > 0.0f ? sn : 1.0f; *power = ss;
}
/* noise of symbol k: more than usual only if it is far more, which is a pulse */
KIN float KN(symbol_noise)(const float *p, float noise) {
    float r = (KN(hsum)(LD8(p)) - KN(hmax)(LD8(p)))/(TRK_WEAK_TONES*noise);
    return r < TRK_PULSE ? noise : r*noise;
}

/* A quick test for a signal: the log of its probability against noise alone, from the powers of the tones, as
 * if the gain changed completely from symbol to symbol. */
KFN float KN(track_quick)(const demod_t *d) {
    static const int icos7[NCOSTAS] = COSTAS_ARRAY; float noise, power, sum = 0.0f; double prod = 1.0;
    KN(track_levels)(d, &noise, &power);
    for (int k = 0; k < NSYMBOLS; k++) {
        const float *p = d->s2[k]; int c = KN(sync_symbol)(k); if (ERASED(p)) continue;
        float n = KN(symbol_noise)(p, noise), snr = power/n, g = snr/(1.0f + snr)/n, top = KN(hmax)(LD8(p));
        v8f e = KN(exp8)((LD8(p) - SET8(top))*SET8(g));
        prod *= (c >= 0 ? e[icos7[c]] : KN(hsum)(e)/(float)NTONES)/(1.0f + snr); sum += top*g;
        if (prod < TRK_TINY) { sum += (float)KN(ln)(prod); prod = 1.0; }
    }
    return sum + (float)KN(ln)(prod);
}

/* Likelihood of each symbol for each tone and gain. tone: the tones, if a message is known; the noise is then measured
 * on all the others, for each tone by itself. If not, there may be other stations in the way: uneven is the noise of each
 * tone relative to the mean, or NULL; with hit, a small share of the tones may have far more noise than usual. A tone much
 * stronger than the signal can be then says little, instead of being strong evidence. */
KFN void KN(track_prepare)(const demod_t *d, const int *tone, const float *uneven, int hit, track_t *T) {
    static const int gray[NTONES] = GRAY_MAP; float noise, power, nt[NTONES];
    KN(track_levels)(d, &noise, &power);
    memset(T->use, 1, sizeof T->use);
    if (tone) {
        float all = 0.0f, on = 0.0f; int na = 0, m = 0;
        for (int t = 0; t < NTONES; t++) {
            float s = 0.0f; int c = 0;
            for (int k = 0; k < NSYMBOLS; k++) if (tone[k] != t && !ERASED(d->s2[k])) { s += d->s2[k][t]; c++; }
            nt[t] = c ? s/(float)c : noise; all += s; na += c;
        }
        noise = na ? all/(float)na : noise;
        for (int t = 0; t < NTONES; t++) if (nt[t] < TRK_TONE_NOISE_MIN*noise) nt[t] = TRK_TONE_NOISE_MIN*noise;
        for (int k = 0; k < NSYMBOLS; k++) if (!ERASED(d->s2[k])) { on += d->s2[k][tone[k]] - nt[tone[k]]; m++; }
        power = m ? on/(float)m : 0.0f;
        if (power < TRK_SNR_MIN*noise) power = TRK_SNR_MIN*noise;
        float low = power/(TRK_SNR_MAX*noise);
        if (low > 1.0f) for (int t = 0; t < NTONES; t++) nt[t] *= low;
    } else for (int t = 0; t < NTONES; t++) nt[t] = uneven ? noise*uneven[t] : noise;
    for (int k = 0; k < NSYMBOLS; k++) {
        const float *p = d->s2[k]; float f = 1.0f;
        if (ERASED(p)) {
            for (int l = 0; l <= TRK_LEVELS; l++) for (int t = 0; t < NTONES; t++) for (int q = 0; q < TRK_PHASES; q++) T->like[k][l][t][q] = 1.0f;
            T->top[0][k] = T->top[1][k] = 0.0f; continue;
        }
        if (tone) { float r = 0.0f; for (int t = 0; t < NTONES; t++) if (t != tone[k]) r += p[t]/nt[t]; r /= (float)(NTONES-1); if (r >= TRK_PULSE) f = r; }
        else f = KN(symbol_noise)(p, noise)/noise;
        float less[NTONES] = {0};                              /* log of the likelihood of noise alone, against the usual noise */
        if (hit) for (int t = 0; t < NTONES; t++) {
            float x = p[t]/(nt[t]*f)*(1.0f - 1.0f/TRK_HIT_NOISE);
            less[t] = -x - (float)KN(ln)((1.0f - TRK_HIT)*KN(exp8)(SET8(-x))[0] + TRK_HIT/TRK_HIT_NOISE);
        }
        for (int fading = 0; fading < 2; fading++) {           /* one amplitude; and TRK_LEVELS of them */
            int l0 = fading, l1 = fading ? TRK_LEVELS+1 : 1; float amp[TRK_LEVELS+1], top = NEGH;
            for (int l = l0; l < l1; l++) {
                amp[l] = sqrtf(power)*ft8_tab.trk_level[l];
                for (int t = 0; t < NTONES; t++) { float n = nt[t]*f, e = (2.0f*amp[l]*sqrtf(p[t]) - amp[l]*amp[l])/n + less[t]; if (e > top) top = e; }
            }
            T->top[fading][k] = top;
            for (int l = l0; l < l1; l++) for (int t = 0; t < NTONES; t++) {
                float n = nt[gray[t]]*f, u = 2.0f*amp[l]/n; v8f z = SET8(-amp[l]*amp[l]/n - top + less[gray[t]]);
                v8f x = SET8(u*d->xr[k][t])*LD8(ft8_tab.trk_cos) + SET8(u*d->xi[k][t])*LD8(ft8_tab.trk_sin);
                ST8(T->like[k][l][t], KN(exp8)(z + x)); ST8(T->like[k][l][t] + LANES, KN(exp8)(z - x));       /* half a turn further */
            }
        }
    }
}

KIN v8f KN(permute)(v8f v, v8i lane) {
#if KAVX
    return (v8f)_mm256_permutevar8x32_ps((__m256)v, (__m256i)lane);
#else
    return (v8f){v[lane[0]], v[lane[1]], v[lane[2]], v[lane[3]], v[lane[4]], v[lane[5]], v[lane[6]], v[lane[7]]};
#endif
}
typedef struct { v8f v[TRK_LEVELS][2]; } KN(gain_t);           /* probability of each gain */
KIN float KN(total)(const KN(gain_t) *g, int levels) {
    v8f s = g->v[0][0] + g->v[0][1]; for (int l = 1; l < levels; l++) s += g->v[l][0] + g->v[l][1];
    return KN(hsum)(s);
}
/* one symbol further, or back; what is less than TRK_GAIN_MIN becomes 0 */
KIN void KN(wander)(KN(gain_t) *g, float scale, const track_model *M, const float *taps, int lo, int hi) {
    KN(gain_t) o; const int levels = M->levels; const v8f least = SET8(TRK_GAIN_MIN);
#define ABOVE(x) SEL8((x) > least, x, SET8(0.0f))
    if (M->nearly_even) {
        const v8f c = LD8(ft8_tab.trk_cos), s = LD8(ft8_tab.trk_sin), mean = SET8(M->mean), wave = SET8(M->wave), gap = SET8(M->gap);
        for (int l = 0; l < levels; l++) {
            const v8f a = g->v[l][0], b = g->v[l][1], dif = a - b, even = mean*SET8(KN(hsum)(a + b));
            const v8f w = wave*(SET8(KN(hsum)(dif*c))*c + SET8(KN(hsum)(dif*s))*s);
            o.v[l][0] = even + w - gap*b; o.v[l][1] = even - w - gap*a;
        }
        lo = 1; hi = 0;                                        /* no single turns */
    } else for (int l = 0; l < levels; l++) o.v[l][0] = o.v[l][1] = SET8(0.0f);
    for (int h = lo; h <= hi; h++) {                           /* turned by h phases: phase q gets what was at q - h */
        const v8i from = (v8i){0,1,2,3,4,5,6,7} - h, other = -((from >> 3) & 1);
        const v8f w = SET8(taps[h + TRK_PHASES/2]);
        for (int l = 0; l < levels; l++) {
            v8f a = KN(permute)(g->v[l][0], from & 7), b = KN(permute)(g->v[l][1], from & 7);
            o.v[l][0] += w*SEL8(other, b, a); o.v[l][1] += w*SEL8(other, a, b);
        }
    }
    for (int l = 0; l < levels; l++) for (int i = 0; i < 2; i++) o.v[l][i] *= SET8(scale);
    if (levels == 1) { g->v[0][0] = ABOVE(o.v[0][0]); g->v[0][1] = ABOVE(o.v[0][1]); return; }
    for (int i = 0; i < 2; i++) {
        v8f s = SET8(0.0f); for (int l = 0; l < levels; l++) s += o.v[l][i];
        s = s*SET8((1.0f - M->stay)/(float)levels);
        for (int l = 0; l < levels; l++) { v8f x = SET8(M->stay)*o.v[l][i] + s; g->v[l][i] = ABOVE(x); }
    }
#undef ABOVE
}

/* Runs models first ... last-1. tone: the tones are these; if not, prior (or NULL) has the log-likelihood ratios of the bits
 * that are known from elsewhere. Only models are run that were likely enough every time since track_prepare. llr: gets those of the data bits without prior, or NULL. Returns the log of the probability of
 * the recording against noise alone. */
KFN float KN(track)(track_t *T, int first, int last, const int *tone, const float *prior, float *llr) {
    static const int icos7[NCOSTAS] = COSTAS_ARRAY, gray[NTONES] = GRAY_MAP;
    int back[NTONES]; for (int t = 0; t < NTONES; t++) back[gray[t]] = t;
    float pt[NSYMBOLS][NTONES], base[2] = {0.0f, 0.0f};
    for (int k = 0; k < NSYMBOLS; k++) {
        int c = KN(sync_symbol)(k), is = c >= 0 ? back[icos7[c]] : tone ? back[tone[k]] : -1;
        base[0] += T->top[0][k]; base[1] += T->top[1][k];
        for (int t = 0; t < NTONES; t++) pt[k][t] = is < 0 ? 1.0f/NTONES : t == is;
        if (is < 0 && prior) {
            const float *q = prior + NBITSYM*DATA_SYMBOL(k); float x[NTONES];
            for (int t = 0; t < NTONES; t++) x[t] = 0.5f*((t & 4 ? q[0] : -q[0]) + (t & 2 ? q[1] : -q[1]) + (t & 1 ? q[2] : -q[2]));
            v8f p = KN(exp8)(LD8(x) - SET8(KN(hmax)(LD8(x)))); ST8(pt[k], p/SET8(KN(hsum)(p)));
        }
        for (int l = last > TRK_STEADY ? 0 : 1; l <= (first < TRK_STEADY ? TRK_LEVELS : 0); l++) {
            v8f a = SET8(0.0f), b = a;
            for (int t = 0; t < NTONES; t++) if (pt[k][t] > 0.0f) { v8f w = SET8(pt[k][t]); a += w*LD8(T->like[k][l][t]); b += w*LD8(T->like[k][l][t] + LANES); }
            ST8(T->sum[k][l], a*SET8(TRK_SCALE)); ST8(T->sum[k][l] + LANES, b*SET8(TRK_SCALE));
        }
    }
    float ev[TRK_MODELS], most = NEGH;
    for (int m = first; m < last; m++) {                       /* forward */
        if (!T->use[m]) { ev[m] = NEGH; continue; }
        const track_model *M = &ft8_tab.trk_model[m]; const int l0 = M->levels > 1, n = M->levels; KN(gain_t) g; double prod = 1.0, lg = M->odds + base[l0];
        for (int l = 0; l < n; l++) g.v[l][0] = g.v[l][1] = SET8(1.0f/(float)(n*TRK_PHASES));
        for (int k = 0; k < NSYMBOLS; k++) {
            for (int l = 0; l < n; l++) for (int i = 0; i < 2; i++) { ST8(T->fwd[m][k][l] + i*LANES, g.v[l][i]); g.v[l][i] = g.v[l][i]*LD8(T->sum[k][l0 + l] + i*LANES); }
            float s = KN(total)(&g, n); if (!(s > 0.0f)) s = FLOAT_TINY;
            prod *= s/(double)TRK_SCALE; if (prod < TRK_TINY) { lg += KN(ln)(prod); prod = 1.0; }
            KN(wander)(&g, 1.0f/s, M, M->ahead, M->lo, M->hi);
        }
        ev[m] = (float)(lg + KN(ln)(prod)); if (ev[m] > most) most = ev[m];
    }
    float sum = 0.0f; for (int m = first; m < last; m++) { if (ev[m] < most - TRK_UNLIKELY) T->use[m] = 0; else sum += KN(exp8)(SET8(ev[m] - most))[0]; }
    const float result = most + (float)KN(ln)(sum);
    if (!llr) return result;
    float post[NDATA][NTONES]; memset(post, 0, sizeof post);
    for (int m = first; m < last; m++) {                       /* backward */
        if (!T->use[m]) continue;
        const track_model *M = &ft8_tab.trk_model[m]; const int l0 = M->levels > 1, n = M->levels; KN(gain_t) g; const float w = KN(exp8)(SET8(ev[m] - most))[0];
        for (int l = 0; l < n; l++) g.v[l][0] = g.v[l][1] = SET8(1.0f);
        for (int k = NSYMBOLS-1; k >= NCOSTAS; k--) {
            if (KN(sync_symbol)(k) < 0) {
                float q[NTONES], *o = post[DATA_SYMBOL(k)]; v8f f[TRK_LEVELS][2];
                for (int l = 0; l < n; l++) for (int i = 0; i < 2; i++) f[l][i] = LD8(T->fwd[m][k][l] + i*LANES)*g.v[l][i];
                for (int t = 0; t < NTONES; t++) { v8f s = SET8(0.0f); for (int l = 0; l < n; l++) for (int i = 0; i < 2; i++) s += f[l][i]*LD8(T->like[k][l0 + l][t] + i*LANES); q[t] = KN(hsum)(s)*pt[k][t]; }
                float s = KN(hsum)(LD8(q)); s = s > 0.0f ? w/s : 0.0f;
                for (int t = 0; t < NTONES; t++) o[t] += s*q[t];
            }
            for (int l = 0; l < n; l++) for (int i = 0; i < 2; i++) g.v[l][i] = g.v[l][i]*LD8(T->sum[k][l0 + l] + i*LANES);
            float s = KN(total)(&g, n); KN(wander)(&g, s > 0.0f ? 1.0f/s : 1.0f, M, M->behind, -M->hi, -M->lo);
        }
    }
    for (int k = 0; k < NDATA; k++) for (int b = 0; b < NBITSYM; b++) {
        float on = FLOAT_TINY, off = FLOAT_TINY; for (int t = 0; t < NTONES; t++) if (t >> (NBITSYM-1-b) & 1) on += post[k][t]; else off += post[k][t];
        llr[NBITSYM*k + b] = (float)KN(ln)(on/off) - (prior ? prior[NBITSYM*k + b] : 0.0f);
    }
    for (int i = LDPC_N; i < NBIT_PAD; i++) llr[i] = 0.0f;
    return result;
}
#undef DATA_SYMBOL
#undef ERASED
