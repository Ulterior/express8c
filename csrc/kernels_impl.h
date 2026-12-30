/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* kernels_impl.h -- the kernels. Included twice by kernels.c, once per
 * instruction set; KFN/KIN carry the target attribute, KN() names the set. */

#ifndef FT8_SHUF
#define FT8_SHUF
#if defined(__clang__) || __GNUC__ >= 12
#define SHUF8(a,b,...) __builtin_shufflevector((a),(b),__VA_ARGS__)
#define SHUF4(a,b,...) __builtin_shufflevector((a),(b),__VA_ARGS__)
#else
#define SHUF8(a,b,...) __builtin_shuffle((a),(b),(v8i){__VA_ARGS__})
typedef int32_t v4i_ __attribute__((vector_size(16)));
#define SHUF4(a,b,...) __builtin_shuffle((a),(b),(v4i_){__VA_ARGS__})
#endif
typedef union { v8f v; v4f q[2]; float f[LANES]; } u8f;
#endif

/* 8 copies of x. Without AVX gcc would store x eight times and reload it. */
#if KAVX
#define SET8(x) ((v8f){(x),(x),(x),(x),(x),(x),(x),(x)})
#else
KIN v8f KN(set8)(float x) { u8f u; u.q[0] = u.q[1] = (v4f){x, x, x, x}; return u.v; }
#define SET8(x) KN(set8)(x)
#endif

/* a > b, lane by lane. Without AVX gcc would split an 8-lane comparison into 8
 * scalar ones, so it is done in halves there. */
KIN v8i KN(gt)(v8f a, v8f b) {
#if KAVX
    return (v8i)(a > b);
#else
    u8f x = {a}, y = {b}; union { v4f q[2]; v8i v; } m;
    m.q[0] = (v4f)(x.q[0] > y.q[0]); m.q[1] = (v4f)(x.q[1] > y.q[1]);
    return m.v;
#endif
}
#define GT8(a,b)   KN(gt)((a), (b))
#define MAX8(a,b)  KN(max8)((a), (b))
KIN v8f KN(max8)(v8f a, v8f b) { return SEL8(GT8(a, b), a, b); }

/* ---- folding 8 lanes ------------------------------------------------------ */
KIN float KN(hsum)(v8f v) {
    u8f u = {v}; v4f s = u.q[0] + u.q[1];
    s = s + SHUF4(s, s, 2, 3, 2, 3);
    return s[0] + s[1];
}
KIN float KN(hmax)(v8f v) {
    u8f u = {v}; float m = u.f[0];
    for (int i = 1; i < LANES; i++) if (u.f[i] > m) m = u.f[i];
    return m;
}
KIN v8f KN(hadd)(v8f a, v8f b) {
    return SHUF8(a, b, 0, 2, 8, 10, 4, 6, 12, 14) + SHUF8(a, b, 1, 3, 9, 11, 5, 7, 13, 15);
}

/* ==== spectra ============================================================== *
 * A real sequence of length 2M packed as z(n) = x(2n) + i x(2n+1) has
 *   X(k) = 1/2 [ Z(k) + Z*(M-k) ] - i/2 e^{-2 pi i k/2M} [ Z(k) - Z*(M-k) ],
 * so a half-size complex FFT and this recombination replace the real FFT. */
#if KAVX
#define VL LANES
typedef v8f KN(vf);
#define VLD LD8
#define VST ST8
#define VSET SET8
#define V_EVEN(a,b) SHUF8(a,b,0,2,4,6,8,10,12,14)
#define V_ODD(a,b)  SHUF8(a,b,1,3,5,7,9,11,13,15)
#define V_REV_EVEN(a,b) SHUF8(a,b,14,12,10,8,6,4,2,0)
#define V_REV_ODD(a,b)  SHUF8(a,b,15,13,11,9,7,5,3,1)
#else
#define VL (LANES/2)
typedef v4f KN(vf);
#define VLD LD4
#define VST ST4
#define VSET(x) ((v4f){(x),(x),(x),(x)})
#define V_EVEN(a,b) SHUF4(a,b,0,2,4,6)
#define V_ODD(a,b)  SHUF4(a,b,1,3,5,7)
#define V_REV_EVEN(a,b) SHUF4(a,b,6,4,2,0)
#define V_REV_ODD(a,b)  SHUF4(a,b,7,5,3,1)
#endif
#define VF KN(vf)

/* 2 X(k) for VL bins from k, with twiddles (wr, wi) */
KIN void KN(recombine)(const float *z, int m, int k, VF wr, VF wi, VF *xr, VF *xi) {
    VF a0 = VLD(z + 2*k), a1 = VLD(z + 2*k + VL);
    const float *q = z + 2*(m - k - VL + 1);
    VF b0 = VLD(q), b1 = VLD(q + VL);
    VF ar = V_EVEN(a0, a1), ai = V_ODD(a0, a1), br = V_REV_EVEN(b0, b1), bi = V_REV_ODD(b0, b1);
    VF er = ar + br, ei = ai - bi, dr = ai + bi, di = br - ar;
    *xr = er + (wr*dr - wi*di);
    *xi = ei + (wr*di + wi*dr);
}
KFN void KN(real_power)(const float *z, float *out, int n, float scale) {
    const float *twr = ft8_tab.tw3840r, *twi = ft8_tab.tw3840i;
    const VF sc = VSET(0.25f*scale);
    int k = 1;
    for (; k + VL - 1 <= n; k += VL) {
        VF xr, xi; KN(recombine)(z, NH_SPEC, k, VLD(twr + k), VLD(twi + k), &xr, &xi);
        VST(out + k - 1, (xr*xr + xi*xi)*sc);
    }
    for (; k <= n; k++) {
        const float *a = z + 2*k, *b = z + 2*(NH_SPEC - k);
        float er = a[0]+b[0], ei = a[1]-b[1], dr = a[1]+b[1], di = b[0]-a[0];
        float xr = er + (twr[k]*dr - twi[k]*di), xi = ei + (twr[k]*di + twi[k]*dr);
        out[k-1] = (xr*xr + xi*xi)*(0.25f*scale);
    }
}
KFN void KN(real_band)(const float *z, float *xr, float *xi, int k0, int k1) {   /* k0, k1: multiples of TW_FINE */
    const ft8_tables *T = &ft8_tab;
    const VF half = VSET(0.5f);
    for (int a = k0 >> TW_FINE_BITS; a < (k1 + TW_FINE-1) >> TW_FINE_BITS; a++) {
        VF ar = VSET(T->twAr[a]), ai = VSET(T->twAi[a]);
        for (int b = 0; b < TW_FINE; b += VL) {
            VF br = VLD(T->twBr + b), bi = VLD(T->twBi + b), vr, vi;
            int k = (a << TW_FINE_BITS) + b;
            KN(recombine)(z, DS_NFFT1/2, k, ar*br - ai*bi, ar*bi + ai*br, &vr, &vi);
            VST(xr + k, vr*half); VST(xi + k, vi*half);
        }
    }
}
KFN void KN(band_change)(const float *ar, const float *ai, const float *br, const float *bi, int nblk, double *energy, double *change) {
    for (int b = 0; b < nblk; b++) {
        v8f e = SET8(0.0f), d = SET8(0.0f);
        for (int t = 0; t < DS_BLK; t += LANES) {
            v8f r = LD8(ar + DS_BLK*b + t), i = LD8(ai + DS_BLK*b + t), dr = r - LD8(br + DS_BLK*b + t), di = i - LD8(bi + DS_BLK*b + t);
            e += r*r + i*i; d += dr*dr + di*di;
        }
        energy[b] = KN(hsum)(e); change[b] = KN(hsum)(d);
    }
}

/* ==== sync8: Costas correlation surface ==================================== *
 * s(m,i) is the power at time step m (4 per symbol) and bin i (2 per tone).
 * For each lag j the 21 sync tones are compared with the mean of the 7 tones of
 * their symbols. All bins of a block are done together, lag by lag, and only the
 * running maxima are kept, so there is no surface array to store and re-read. */
KFN void KN(sync_bins)(const float *s, int ld, int i0, int i1, float *red, int *jpeak, float *red2, int *jpeak2) {
    enum { W = SYNC_ROW, NV = SYNC_BLOCK/LANES };
    const ft8_tables *T = &ft8_tab;
    const v8f six = SET8((float)(NCOSTAS-1));
    ALIGNED_LOCAL(float, loc, (NHSYM+1)*W);
    ALIGNED_LOCAL(float, tone, (NHSYM+1)*SYNC_BLOCK);
    memset(loc + NHSYM*W, 0, sizeof(float)*W); memset(tone + NHSYM*SYNC_BLOCK, 0, sizeof(float)*SYNC_BLOCK);
    for (int ib = i0; ib < i1; ib += SYNC_BLOCK) {
        int nb = i1 - ib < SYNC_BLOCK ? i1 - ib : SYNC_BLOCK;
        for (int m = 0; m < NHSYM; m++) {                      /* s is 1-based in i and m */
            const float *src = s + (size_t)m*ld + ib - 1; float *d = loc + m*W;
            int have = ld - (ib - 1); if (have > W) have = W;
            if (have == W) { for (int t = 0; t < W; t += LANES) ST8(d + t, LD8(src + t)); }
            else for (int t = 0; t < W; t++) d[t] = t < have ? src[t] : 0.0f;
            for (int t = 0; t < SYNC_BLOCK; t += LANES) {
                v8f sm = SET8(0.0f); for (int p = 0; p < NCOSTAS; p++) sm = sm + LD8(d + t + 2*p);
                ST8(tone + m*SYNC_BLOCK + t, sm);
            }
        }
        v8f mx[NV], mx2[NV]; v8i jb[NV], jb2[NV];
        for (int j = -SYNC_LAG_MAX; j <= SYNC_LAG_MAX; j++) {
            const int32_t (*pt)[NCOSTAS] = T->sync_tone[j + SYNC_LAG_MAX], (*ps)[NCOSTAS] = T->sync_sum[j + SYNC_LAG_MAX];
            const v8i lag = SET8I(j);
            for (int i = 0; i*LANES < nb; i++) {
                v8f ta = SET8(0.0f), tb = ta, tc = ta, t0a = ta, t0b = ta, t0c = ta;
                for (int n = 0; n < NCOSTAS; n++) {
                    ta = ta + LD8(loc + pt[0][n] + i*LANES); t0a = t0a + LD8(tone + ps[0][n] + i*LANES);
                    tb = tb + LD8(loc + pt[1][n] + i*LANES); t0b = t0b + LD8(tone + ps[1][n] + i*LANES);
                    tc = tc + LD8(loc + pt[2][n] + i*LANES); t0c = t0c + LD8(tone + ps[2][n] + i*LANES);
                }
                v8f x = ta + tb + tc, x0 = t0a + t0b + t0c; x0 = (x0 - x)/six; v8f abc = x/x0;
                x = tb + tc; x0 = t0b + t0c; x0 = (x0 - x)/six; v8f bc = x/x0;
                v8f v = SEL8(GT8(abc, bc), abc, bc);
                if (j == -SYNC_LAG_MAX) { mx2[i] = v; jb2[i] = lag; }
                else { v8i g = GT8(v, mx2[i]); mx2[i] = SEL8(g, v, mx2[i]); jb2[i] = (g & lag) | (~g & jb2[i]); }
                if (j == -SYNC_LAG_NEAR) { mx[i] = v; jb[i] = lag; }
                else if (j > -SYNC_LAG_NEAR && j <= SYNC_LAG_NEAR) { v8i g = GT8(v, mx[i]); mx[i] = SEL8(g, v, mx[i]); jb[i] = (g & lag) | (~g & jb[i]); }
            }
        }
        for (int q = 0; q < nb; q++) {
            int i = ib + q, k = q/LANES, l = q%LANES;
            red[i] = mx[k][l]; jpeak[i] = jb[k][l]; red2[i] = mx2[k][l]; jpeak2[i] = jb2[k][l];
        }
    }
}

/* ==== demodulation at 200 S/s ============================================== */
KFN float KN(sync_power)(const float *re, const float *im, int i0, int f) {
    float s = 0.0f;
    for (int i = 0; i < NCOSTAS; i++) {
        const float *cr = ft8_tab.csr[f][i], *ci = ft8_tab.csi[f][i];
        for (int a = 0; a < NCOSTAS_ARRAYS; a++) {
            int i1 = i0 + (i + a*ICOS2)*NSPS2;
            if (i1 < 0 || i1 + NSPS2 > NP2) continue;
            v8f zr = SET8(0.0f), zi = zr;
            for (int k = 0; k < NSPS2; k += LANES) {
                v8f ar = LD8(re + i1 + k), ai = LD8(im + i1 + k), br = LD8(cr + k), bi = LD8(ci + k);
                zr += ar*br + ai*bi; zi += ai*br - ar*bi;
            }
            float r = KN(hsum)(zr), q = KN(hsum)(zi);
            s += r*r + q*q;
        }
    }
    return s;
}

/* bins 0..7 of a 32-point DFT: with n = a+4b, an 8-point FFT over b (4 values of
 * a side by side), then a twiddled sum over a */
KIN void KN(dft32)(const float *re, const float *im, float *xr, float *xi) {
    static const float tc[NTONES][4] __attribute__((aligned(16))) = DFT32_COS;
    static const float ts[NTONES][4] __attribute__((aligned(16))) = DFT32_SIN;
    const v4f c = {HALF_SQRT2, HALF_SQRT2, HALF_SQRT2, HALF_SQRT2};
    v4f r[8], q[8], yr[8], yi[8];
    for (int b = 0; b < 8; b++) { r[b] = LD4(re + 4*b); q[b] = LD4(im + 4*b); }
    v4f s0r=r[0]+r[4], s0i=q[0]+q[4], d0r=r[0]-r[4], d0i=q[0]-q[4], s1r=r[1]+r[5], s1i=q[1]+q[5], d1r=r[1]-r[5], d1i=q[1]-q[5];
    v4f s2r=r[2]+r[6], s2i=q[2]+q[6], d2r=r[2]-r[6], d2i=q[2]-q[6], s3r=r[3]+r[7], s3i=q[3]+q[7], d3r=r[3]-r[7], d3i=q[3]-q[7];
    v4f ar=s0r+s2r, ai=s0i+s2i, br=s1r+s3r, bi=s1i+s3i, cr=s0r-s2r, ci=s0i-s2i, dr=s1r-s3r, di=s1i-s3i;
    yr[0]=ar+br; yi[0]=ai+bi; yr[4]=ar-br; yi[4]=ai-bi;
    yr[2]=cr+di; yi[2]=ci-dr; yr[6]=cr-di; yi[6]=ci+dr;                       /* c -+ i d */
    v4f mr=(d1r-d3r)*c, mi=(d1i-d3i)*c, pr=(d1r+d3r)*c, pi=(d1i+d3i)*c;
    v4f er=d0r+d2i, ei=d0i-d2r, fr=mr+pi, fi=mi-pr;                           /* d0 - i d2;  m - i p */
    yr[1]=er+fr; yi[1]=ei+fi; yr[5]=er-fr; yi[5]=ei-fi;
    v4f gr=d0r-d2i, gi=d0i+d2r, hr=pi-mr, hi=-pr-mi;                          /* d0 + i d2; -m - i p */
    yr[3]=gr+hr; yi[3]=gi+hi; yr[7]=gr-hr; yi[7]=gi-hi;
    v4f zr[8], zi[8];
    for (int k = 0; k < 8; k++) {
        v4f wc = LD4(tc[k]), ws = LD4(ts[k]);
        zr[k] = yr[k]*wc - yi[k]*ws; zi[k] = yr[k]*ws + yi[k]*wc;
    }
    for (int h = 0; h < 8; h += 4) for (int p = 0; p < 2; p++) {              /* fold 4 vectors at once */
        v4f *z = p ? zi + h : zr + h;
        v4f u = SHUF4(z[0], z[1], 0, 4, 1, 5) + SHUF4(z[0], z[1], 2, 6, 3, 7);
        v4f w = SHUF4(z[2], z[3], 0, 4, 1, 5) + SHUF4(z[2], z[3], 2, 6, 3, 7);
        ST4((p ? xi : xr) + h, SHUF4(u, w, 0, 1, 4, 5) + SHUF4(u, w, 2, 3, 6, 7));
    }
}

/* strongest pattern with a bit set and with it clear, for the 3 bits of a tone
 * index, from the largest power for each value of that index */
KIN void KN(bit_metrics)(const float *m, float *bm, float *rel) {
    #define MX(a,b) ((a) > (b) ? (a) : (b))
    float a01=MX(m[0],m[1]), a23=MX(m[2],m[3]), a45=MX(m[4],m[5]), a67=MX(m[6],m[7]);
    float a02=MX(m[0],m[2]), a13=MX(m[1],m[3]), a46=MX(m[4],m[6]), a57=MX(m[5],m[7]);
    float t[NBITSYM] = {MX(a45,a67), MX(a23,a67), MX(a13,a57)}, f[NBITSYM] = {MX(a01,a23), MX(a01,a45), MX(a02,a46)};
    for (int b = 0; b < NBITSYM; b++) {
        float st = sqrtf(t[b]), sf = sqrtf(f[b]); bm[b] = st - sf;
        if (rel) { float den = MX(st, sf); rel[b] = den > 0.0f ? bm[b]/den : 0.0f; }
    }
    #undef MX
}
KIN void KN(normalize)(float *b) {                             /* b[0..N): scale by LLR_SCALE/sigma */
    for (int i = LDPC_N; i < NBIT_PAD; i++) b[i] = 0.0f;
    v8f a = SET8(0.0f), a2 = a;
    for (int i = 0; i < NBIT_PAD; i += LANES) { v8f v = LD8(b + i); a += v; a2 += v*v; }
    float av = KN(hsum)(a)/(float)LDPC_N, av2 = KN(hsum)(a2)/(float)LDPC_N, var = av2 - av*av;
    float sig = var > 0.0f ? sqrtf(var) : sqrtf(av2);
    v8f sf = SET8(LLR_SCALE), s = SET8(sig);
    for (int i = 0; i < NBIT_PAD; i += LANES) ST8(b + i, sf*(LD8(b + i)/s));
}
KFN void KN(tone_amplitudes)(const float *re, const float *im, int i0, float noise, float (*xr)[NTONES], float (*xi)[NTONES]) {
    for (int k = 0; k < NSYMBOLS; k++) {
        const int i1 = i0 + k*NSPS2; float p[NTONES], sum = 0.0f;
        if (i1 < 0 || i1 + NSPS2 > NP2) { for (int t = 0; t < NTONES; t++) xr[k][t] = xi[k][t] = 0.0f; continue; }
        KN(dft32)(re + i1, im + i1, xr[k], xi[k]);
        for (int t = 0; t < NTONES; t++) { p[t] = xr[k][t]*xr[k][t] + xi[k][t]*xi[k][t]; sum += p[t]; }
        for (int t = 0; t < NTONES; t++) {
            const float level = (sum - p[t])*(0.5f/(NTONES-1)) + 0.5f*noise, scale = level > 0.0f ? 1.0f/sqrtf(level) : 0.0f;
            xr[k][t] *= scale; xi[k][t] *= scale;
        }
    }
}
KFN void KN(demod)(const float *re, const float *im, int i0, demod_t *d) {
    static const int icos7[NCOSTAS] = COSTAS_ARRAY, gray[NTONES] = GRAY_MAP;
    float (*xr)[NTONES] = d->xr, (*xi)[NTONES] = d->xi;
    d->nsync = 0;
    for (int pass = 0; pass < 2; pass++) {                      /* sync symbols first: most candidates end there */
        for (int k = 0; k < NSYMBOLS; k++) {
            int c = k < NCOSTAS ? k : k >= ICOS3 ? k - ICOS3 : k - ICOS2, sync = c >= 0 && c < NCOSTAS;
            if (sync != (pass == 0)) continue;
            float tr[NTONES], ti[NTONES]; int i1 = i0 + k*NSPS2;
            if (i1 >= 0 && i1 + NSPS2 <= NP2) KN(dft32)(re + i1, im + i1, tr, ti);
            else for (int t = 0; t < NTONES; t++) tr[t] = ti[t] = 0.0f;
            for (int t = 0; t < NTONES; t++) d->s2[k][t] = tr[t]*tr[t] + ti[t]*ti[t];
            for (int t = 0; t < NTONES; t++) { xr[k][t] = tr[gray[t]]; xi[k][t] = ti[gray[t]]; }
            if (sync) {
                int best = 0; for (int t = 1; t < NTONES; t++) if (d->s2[k][t] > d->s2[k][best]) best = t;
                d->nsync += best == icos7[c];
            }
        }
        if (d->nsync <= NSYNC_REJECT) return;
    }
    /* Bit metrics: for groups of 1, 2 and 3 symbols, max |sum of tone amplitudes|
     * over all tone patterns with the bit set, minus the same with it clear. The
     * maxima of powers are kept per tone of each symbol, which serves all its
     * bits, and only those are square-rooted. A group that runs past the data
     * block borrows the next (sync) symbol, as in WSJT-X. */
    for (int half = 0; half < 2; half++) {
        int k0 = half ? ICOS2 + NCOSTAS : NCOSTAS, bit0 = half*(NDATA/2)*NBITSYM;
        for (int k = 0; k < NDATA/2; k++) {
            float p[NTONES]; const float *r = xr[k0+k], *q = xi[k0+k];
            for (int t = 0; t < NTONES; t++) p[t] = r[t]*r[t] + q[t]*q[t];
            KN(bit_metrics)(p, &d->llr[0][bit0 + NBITSYM*k], &d->llr[3][bit0 + NBITSYM*k]);
        }
        for (int k = 0; k < NDATA/2; k += 2) {
            const float *r1 = xr[k0+k], *q1 = xi[k0+k]; v8f r2 = LD8(xr[k0+k+1]), q2 = LD8(xi[k0+k+1]);
            v8f m2 = SET8(-1.0f); float m1[NTONES], bm[2*NBITSYM]; u8f u;
            for (int i = 0; i < NTONES; i++) {
                v8f a = SET8(r1[i]) + r2, b = SET8(q1[i]) + q2, p = a*a + b*b;
                m2 = MAX8(p, m2); m1[i] = KN(hmax)(p);
            }
            u.v = m2;
            KN(bit_metrics)(m1, bm, 0); KN(bit_metrics)(u.f, bm + NBITSYM, 0);
            for (int b = 0; b < 2*NBITSYM; b++) if (bit0 + NBITSYM*k + b < LDPC_N) d->llr[1][bit0 + NBITSYM*k + b] = bm[b];
        }
        for (int k = 0; k < NDATA/2; k += 3) {
            const float *r1 = xr[k0+k], *q1 = xi[k0+k], *r2 = xr[k0+k+1], *q2 = xi[k0+k+1];
            v8f r3 = LD8(xr[k0+k+2]), q3 = LD8(xi[k0+k+2]);
            v8f by2[NTONES], m3 = SET8(-1.0f); float m1[NTONES], m2[NTONES], bm[3*NBITSYM]; u8f u;
            for (int j = 0; j < NTONES; j++) by2[j] = SET8(-1.0f);
            for (int i = 0; i < NTONES; i++) {
                v8f by1 = SET8(-1.0f);
                for (int j = 0; j < NTONES; j++) {
                    v8f a = SET8(r1[i] + r2[j]) + r3, b = SET8(q1[i] + q2[j]) + q3, p = a*a + b*b;
                    by1 = MAX8(p, by1); by2[j] = MAX8(p, by2[j]);
                }
                m1[i] = KN(hmax)(by1); m3 = MAX8(by1, m3);
            }
            for (int j = 0; j < NTONES; j++) m2[j] = KN(hmax)(by2[j]);
            u.v = m3;
            KN(bit_metrics)(m1, bm, 0); KN(bit_metrics)(m2, bm + NBITSYM, 0); KN(bit_metrics)(u.f, bm + 2*NBITSYM, 0);
            for (int b = 0; b < 3*NBITSYM; b++) if (bit0 + NBITSYM*k + b < LDPC_N) d->llr[2][bit0 + NBITSYM*k + b] = bm[b];
        }
    }
    for (int p = 0; p < NLLR; p++) KN(normalize)(d->llr[p]);
}

/* t[i[0]], ..., t[i[7]] */
KIN v8f KN(look8)(const float *t, const int32_t *i) {
#if KAVX
    return (v8f)_mm256_i32gather_ps(t, _mm256_loadu_si256((const __m256i *)i), 4);
#else
    return (v8f){t[i[0]], t[i[1]], t[i[2]], t[i[3]], t[i[4]], t[i[5]], t[i[6]], t[i[7]]};
#endif
}

/* ==== belief propagation =================================================== */
KIN v8f KN(tanh8)(v8f x) {                                     /* rational fit, error < 1e-6 */
    const v8f lim = SET8(TANH_LIMIT);
    x = SEL8(GT8(x, lim), lim, x); x = SEL8(GT8(-lim, x), -lim, x);
    v8f y = x*x;
    v8f p = SET8(TANH_P13)*y + SET8(TANH_P11);
    p = p*y + SET8(TANH_P9); p = p*y + SET8(TANH_P7); p = p*y + SET8(TANH_P5);
    p = p*y + SET8(TANH_P3); p = (p*y + SET8(TANH_P1))*x;
    v8f q = SET8(TANH_Q6)*y + SET8(TANH_Q4);
    q = q*y + SET8(TANH_Q2); q = q*y + SET8(TANH_Q0);
    return p/q;
}
KIN v8f KN(atanh2)(v8f x) {                                    /* 2 platanh(x): the piecewise-linear atanh of WSJT-X */
    const v8i sgn = SET8I((int)FLOAT_SIGN_BIT);
    v8f z = (v8f)((v8i)x & ~sgn);
    v8f off = SET8(0.0f), den = SET8(ATANH_SLOPE_1);
    v8i g = GT8(z, SET8(ATANH_LIMIT_1)); off = SEL8(g, SET8(ATANH_OFFSET_2), off); den = SEL8(g, SET8(ATANH_SLOPE_2), den);
    g = GT8(z, SET8(ATANH_LIMIT_2));     off = SEL8(g, SET8(ATANH_OFFSET_3), off); den = SEL8(g, SET8(ATANH_SLOPE_3), den);
    g = GT8(z, SET8(ATANH_LIMIT_3));     off = SEL8(g, SET8(ATANH_OFFSET_4), off); den = SEL8(g, SET8(ATANH_SLOPE_4), den);
    v8f y = (z - off)/den;
    y = SEL8(GT8(z, SET8(ATANH_LIMIT_4)), SET8(ATANH_MAX), y);
    y = y + y;
    return (v8f)((v8i)y | ((v8i)x & sgn));
}
KFN int KN(bp)(const float *llr_in, const signed char *ap, int nsave, float zsave[][NBIT_PAD], signed char *cw, float *learnt, int *fewest) {
    enum { NE = NSLOT*NCHK_PAD };
    const ft8_tables *T = &ft8_tab;
    ALIGNED_LOCAL(float, llr, NBIT_PAD); ALIGNED_LOCAL(float, z, NBIT_PAD); ALIGNED_LOCAL(float, zsum, NBIT_PAD);
    ALIGNED_LOCAL(float, tov, NE + LANES); ALIGNED_LOCAL(float, ve, NE);
    int any_ap = 0, ncnt = 0, nclast = 0;
    *fewest = LDPC_M;
    for (int i = 0; i < LDPC_N; i++) { llr[i] = llr_in[i]; any_ap |= ap[i]; }
    for (int i = LDPC_N; i < NBIT_PAD; i++) llr[i] = 0.0f;
    memset(tov, 0, sizeof(float)*(NE + LANES)); memset(zsum, 0, sizeof(float)*NBIT_PAD);
    for (int iter = 0; iter <= BP_MAX_ITER; iter++) {
        const int32_t *e0 = T->bit_edge[0], *e1 = T->bit_edge[1], *e2 = T->bit_edge[2];
        if (iter == 0) memcpy(z, llr, sizeof(float)*NBIT_PAD);
        else for (int i = 0; i < NBIT_PAD; i += LANES)
            ST8(z + i, LD8(llr + i) + KN(look8)(tov, e0 + i) + KN(look8)(tov, e1 + i) + KN(look8)(tov, e2 + i));
        if (any_ap) for (int i = 0; i < LDPC_N; i++) if (ap[i]) z[i] = llr[i];
        for (int i = 0; i < NBIT_PAD; i += LANES) ST8(zsum + i, LD8(zsum + i) + LD8(z + i));
        if (learnt && iter == BP_LEARNT) memcpy(learnt, z, sizeof(float)*NBIT_PAD);
        if (iter > 0 && iter <= nsave) memcpy(zsave[iter-1], zsum, sizeof(float)*NBIT_PAD);
        for (int t = 0; t < NSLOT; t++) for (int m = 0; m < NCHK_PAD; m += LANES) ST8(ve + t*NCHK_PAD + m, KN(look8)(z, T->chk_bit[t] + m));
        int ncheck = 0;
        for (int m = 0; m < NCHK_PAD; m += LANES) {
            v8i par = SET8I(0); for (int t = 0; t < NSLOT; t++) par ^= GT8(LD8(ve + t*NCHK_PAD + m), SET8(0.0f));
            for (int q = 0; q < LANES; q++) ncheck -= par[q];
        }
        if (ncheck < *fewest) *fewest = ncheck;
        if (ncheck == 0) {
            uint32_t crc = 0;
            for (int i = 0; i < LDPC_N; i++) cw[i] = z[i] > 0.0f;
            for (int i = 0; i < LDPC_K; i++) if (cw[i]) crc ^= T->crc_bit[i];
            if (crc == 0) return 1;
        }
        if (iter > 0) {
            if (ncheck < nclast) ncnt = 0; else ncnt++;
            if (ncnt >= BP_STALL && iter >= BP_MIN_ITER && ncheck > BP_MIN_CHECKS) break;
        }
        nclast = ncheck;
        if (iter == BP_MAX_ITER) break;                              /* messages after the last test are never used */
        for (int m = 0; m < NCHK_PAD; m += LANES) {
            v8f x[NSLOT], right[NSLOT], left = SET8(1.0f);
            for (int t = 0; t < NSLOT; t++) {
                v8f v = LD8(ve + t*NCHK_PAD + m) - LD8(tov + t*NCHK_PAD + m);
                x[t] = SEL8(*(const v8i *)&T->chk_has[t][m], KN(tanh8)(v*SET8(-0.5f)), SET8(1.0f));
            }
            right[NSLOT-1] = SET8(1.0f);
            for (int t = NSLOT-2; t >= 0; t--) right[t] = right[t+1]*x[t+1];
            for (int t = 0; t < NSLOT; t++) {                  /* product over the other bits of the check */
                ST8(tov + t*NCHK_PAD + m, KN(atanh2)(-(left*right[t])));
                left = left*x[t];
            }
        }
    }
    return 0;
}

/* ==== ordered-statistics decoding, order 3 ================================= *
 * Re-encodes from the 91 most reliable independent bits and tries every pattern
 * of 1 or 2 flipped bits that leaves few errors in the next 40 bits, and every
 * pattern of 3 whose first 14 parity errors number at most 1. Those triples are
 * found by hashing the 14-bit parity patterns of all pairs. The pairs are added
 * as the outer bit advances, so each triple turns up once (WSJT-X finds it
 * from each of its three bits). The result is the codeword with the smallest
 * weighted distance, the same as in WSJT-X. */
KIN int KN(pc)(uint64_t x) {
#if KAVX
    return __builtin_popcountll(x);
#else
    x = x - ((x >> 1) & BITS_ALTERNATE);
    x = (x & BITS_PAIRS) + ((x >> 2) & BITS_PAIRS);
    x = (x + (x >> 4)) & BITS_NIBBLES;
    return (int)((x * BITS_BYTES) >> (CODE_WORD_BITS-BYTE_BITS));
#endif
}
/* start + sum of w[i] over the set bits in ascending order; gives up once it
 * reaches lim (the terms are not negative, so it could only end higher) */
KIN float KN(wdist)(const uint64_t *e, const float *w, float lead, float lim) {
    float s = 0.0f;
    for (int c = 0; c < CODE_WORDS; c++) for (uint64_t x = e[c]; x; x &= x - 1) {
        s = s + w[CODE_WORD_BITS*c + __builtin_ctzll(x)];
        if (lead + s >= lim) return lim;
    }
    return lead + s;
}
KIN void KN(transpose64)(uint64_t *a) {                        /* bit j of a[i] <-> bit i of a[j] */
    uint64_t m = BITS_LOW_HALF;
    for (int j = CODE_WORD_BITS/2; j; j >>= 1, m ^= m << j)
        for (int k = 0; k < CODE_WORD_BITS; k = (k + j + 1) & ~j) {
            uint64_t t = ((a[k] >> j) ^ a[k + j]) & m;
            a[k] ^= t << j; a[k + j] ^= t;
        }
}
KFN void KN(osd)(const float *llr, const signed char *ap, signed char *cw, int *nhard, float *dmin) {
    enum { NR = LDPC_K + 1, NPAIR = LDPC_K*(LDPC_K-1)/2 };
    const ft8_tables *T = &ft8_tab;
    float absllr[LDPC_N], w[LDPC_N]; int order[LDPC_N+1], idx[LDPC_N];
    ALIGNED_LOCAL(uint64_t, g, CODE_WORDS*NR);                          /* g[c*NR+r]: word c of generator row r */
    uint64_t h[CODE_WORDS] = {0,0,0}, apm[CODE_WORDS] = {0,0,0};
    int regular = 1;                                           /* the reduced matrix is systematic */
    for (int i = 0; i < LDPC_N; i++) {
        absllr[i] = fabsf(llr[i]);
        if (!(absllr[i] <= LLR_LIMIT)) { *nhard = -1; *dmin = 0.0f; return; }
    }
    rank_floats(absllr, LDPC_N, order);
    /* The generator with its columns in decreasing reliability, kept by columns: word k of column c, 32 of its 91 bits, is col[k*NC+c].
     * To add the pivot row to the others then means to add one mask to all columns that have its bit. */
    enum { NC = (LDPC_N + LANES-1)/LANES*LANES, HW = CODE_WORD_BITS/2 };
    ALIGNED_LOCAL(uint32_t, col, 3*NC);
    memset(col, 0, sizeof(uint32_t)*3*NC);
    for (int i = 0; i < LDPC_N; i++) {
        idx[i] = order[LDPC_N-1-i] - 1; const uint64_t *q = T->gcol[idx[i]];
        col[i] = (uint32_t)q[0]; col[NC+i] = (uint32_t)(q[0] >> HW); col[2*NC+i] = (uint32_t)q[1];
    }
    /* reduce to systematic form; a row's pivot is searched up to OSD_PIVOT_EXTRA columns
     * past the information bits */
    for (int id = 0; id < LDPC_K; id++) {
        const int wd = id/HW, sh = id % HW; uint32_t *has_row = col + wd*NC; int c = id;
        while (c < LDPC_K + OSD_PIVOT_EXTRA && !(has_row[c] >> sh & 1)) c++;
        if (c == LDPC_K + OSD_PIVOT_EXTRA) { regular = 0; continue; }
        uint32_t m[3];
        for (int k = 0; k < 3; k++) { m[k] = col[k*NC+c]; col[k*NC+c] = col[k*NC+id]; col[k*NC+id] = m[k]; }
        int s = idx[id]; idx[id] = idx[c]; idx[c] = s;
        m[wd] ^= 1u << sh;
        if (!(m[0] | m[1] | m[2])) continue;                   /* an information bit: nothing to add */
        const v8i m0 = SET8I((int)m[0]), m1 = SET8I((int)m[1]), m2 = SET8I((int)m[2]);
        for (int i = regular ? id/LANES*LANES : 0; i < NC; i += LANES) {     /* the columns before have a single 1 */
            v8i has = (*(v8i *)(has_row + i) << (HW-1 - sh)) >> (HW-1);
            *(v8i *)(col + i) ^= m0 & has; *(v8i *)(col + NC + i) ^= m1 & has; *(v8i *)(col + 2*NC + i) ^= m2 & has;
        }
    }
    for (int c = 0; c < CODE_WORDS; c++) {                      /* and now by rows */
        uint64_t lo[CODE_WORD_BITS], hi[CODE_WORD_BITS];
        for (int b = 0; b < CODE_WORD_BITS; b++) {
            int i = CODE_WORD_BITS*c + b;
            lo[b] = i < LDPC_N ? col[i] | (uint64_t)col[NC+i] << HW : 0; hi[b] = i < LDPC_N ? col[2*NC+i] : 0;
        }
        KN(transpose64)(lo); KN(transpose64)(hi);
        for (int r = 0; r < CODE_WORD_BITS; r++) g[c*NR + r] = lo[r];
        for (int r = CODE_WORD_BITS; r < LDPC_K; r++) g[c*NR + r] = hi[r-CODE_WORD_BITS];
        g[c*NR + LDPC_K] = 0;
    }
    for (int i = 0; i < LDPC_N; i++) {
        w[i] = absllr[idx[i]];
        if (llr[idx[i]] >= 0.0f) h[i>>CODE_WORD_SHIFT] |= 1ULL << (i & CODE_WORD_MASK);
        if (ap[idx[i]]) apm[i>>CODE_WORD_SHIFT] |= 1ULL << (i & CODE_WORD_MASK);
    }
    #define ISAP(r) ((apm[(r)>>CODE_WORD_SHIFT] >> ((r)&CODE_WORD_MASK)) & 1)
    #define PAR(e)  (((e)[1] >> (LDPC_K-CODE_WORD_BITS)) | ((e)[2] << (2*CODE_WORD_BITS-LDPC_K)))   /* parity bits, first one lowest */
    /* order 0: e0 = discrepancy between the re-encoded word and the hard decisions */
    uint64_t e0[CODE_WORDS] = {h[0], h[1], h[2]}, best[CODE_WORDS];
    for (int r = 0; r < LDPC_K; r++) if ((h[r>>CODE_WORD_SHIFT] >> (r&CODE_WORD_MASK)) & 1) for (int c = 0; c < CODE_WORDS; c++) e0[c] ^= g[c*NR + r];
    memcpy(best, e0, sizeof best);
    float d = 0.0f;
    for (int c = 0; c < CODE_WORDS; c++) for (uint64_t x = e0[c]; x; x &= x - 1) d = d + w[CODE_WORD_BITS*c + __builtin_ctzll(x)];

    const uint64_t m40 = (1ULL << OSD_NT) - 1, mpar1 = ~0ULL << (LDPC_K-CODE_WORD_BITS);
    uint64_t p40[NR];
    for (int r = 0; r < LDPC_K; r++) { uint64_t e[CODE_WORDS] = {0, g[NR+r], g[2*NR+r]}; p40[r] = (PAR(e) & m40) | (ISAP(r) ? ~m40 : 0); }
    /* one and two flipped bits (known AP bits are never flipped: their p40 has
     * 24 extra ones, which fails the test) */
    for (int a = LDPC_K-1; a >= 0; a--) {
        if (ISAP(a)) continue;
        uint64_t ea[CODE_WORDS] = {e0[0]^g[a], e0[1]^g[NR+a], e0[2]^g[2*NR+a]}, xa = PAR(ea) & m40;
        if (KN(pc)(xa) + 1 <= OSD_THETA) {
            uint64_t e[CODE_WORDS] = {0, ea[1] & mpar1, ea[2]};
            float dd = regular ? KN(wdist)(e, w, w[a], d) : KN(wdist)(ea, w, 0.0f, d);
            if (dd < d) { d = dd; memcpy(best, ea, sizeof best); }
        }
        for (int b = a-1; b >= 0; b--) if (KN(pc)(xa ^ p40[b]) + 2 <= OSD_THETA) {
            uint64_t f[CODE_WORDS] = {ea[0]^g[b], ea[1]^g[NR+b], ea[2]^g[2*NR+b]}, e[CODE_WORDS] = {0, f[1] & mpar1, f[2]};
            float lead = w[a] + ((f[b>>CODE_WORD_SHIFT] >> (b&CODE_WORD_MASK)) & 1 ? w[b] : 0.0f*w[b]);
            float dd = regular ? KN(wdist)(e, w, lead, d) : KN(wdist)(f, w, 0.0f, d);
            if (dd < d) { d = dd; memcpy(best, f, sizeof best); }
        }
    }
    /* three flipped bits a > b > c */
    /* head is kept, because clearing it takes longer than most calls use it: entries up to old are from earlier calls */
    static __thread uint16_t head[1 << OSD_TAU]; static __thread unsigned used;
    uint16_t next[NPAIR+1], pair[NPAIR+1];
    if (used + NPAIR > UINT16_MAX) { memset(head, 0, sizeof head); used = 0; }
    const int old = (int)used; used += NPAIR;
    const unsigned mt = (1u << OSD_TAU) - 1; int np = 0;
    /* weight of any 8 parity bits, to reject a triple with 11 look-ups. The exact
     * sum, in the order that gives the reference rounding, is only formed for
     * those that come within that rounding of the best */
    float wt[PARITY_BYTES][BYTE_VALUES];
    for (int t = 0; t < PARITY_BYTES; t++) {
        wt[t][0] = 0.0f;
        for (int b = 0; b < BYTE_BITS; b++) { float v = LDPC_K + BYTE_BITS*t + b < LDPC_N ? w[LDPC_K + BYTE_BITS*t + b] : 0.0f;
            for (int k = 0; k < 1 << b; k++) wt[t][(1 << b) + k] = wt[t][k] + v; }
    }
    uint8_t row[LDPC_K]; uint16_t pat14[LDPC_K]; int nr = 0;             /* the bits that may be flipped */
    for (int r = 0; r < LDPC_K; r++) if (!ISAP(r)) { row[nr] = (uint8_t)r; pat14[nr++] = (uint16_t)(p40[r] & mt); }
    for (int ia = 2; ia < nr; ia++) {
        for (int ic = ia-2; ic >= 0; ic--) {                   /* add the pairs whose larger bit is the previous one */
            unsigned p = pat14[ia-1] ^ pat14[ic];
            np++; pair[np] = (uint16_t)(row[ia-1] << BYTE_BITS | row[ic]); next[np] = head[p]; head[p] = (uint16_t)(old + np);
        }
        int a = row[ia];
        uint64_t ea[CODE_WORDS] = {e0[0]^g[a], e0[1]^g[NR+a], e0[2]^g[2*NR+a]};
        unsigned pat = (unsigned)PAR(ea) & mt;
        int hit[OSD_TAU+1], nhit = 0;                              /* without branches: most slots are empty */
        for (int i = 0; i <= OSD_TAU; i++) { int q = head[pat ^ ((1u << i) >> 1)]; hit[nhit] = q; nhit += q > old; }
        for (int i = 0; i < nhit; i++) for (int q = hit[i] - old; q > 0; q = next[q] - old) {
            int b = pair[q] >> BYTE_BITS, c = pair[q] & BYTE_MASK; uint64_t e[CODE_WORDS];
            for (int k = regular; k < CODE_WORDS; k++) e[k] = ea[k] ^ g[k*NR + b] ^ g[k*NR + c];
            if (regular) {
                uint64_t lo = PAR(e), hi = e[2] >> (LDPC_K - CODE_WORD_BITS);
                #define LOOK(t, x, k) wt[t][(x) >> (k)*BYTE_BITS & BYTE_MASK]
                float q1 = LOOK(0, lo, 0) + LOOK(1, lo, 1), q2 = LOOK(2, lo, 2) + LOOK(3, lo, 3);
                float q3 = LOOK(4, lo, 4) + LOOK(5, lo, 5), q4 = LOOK(6, lo, 6) + LOOK(7, lo, 7);
                float q5 = LOOK(8, hi, 0) + LOOK(9, hi, 1) + LOOK(10, hi, 2);
                #undef LOOK
                float about = ((q1 + q2) + (q3 + q4)) + q5 + (w[a] + w[b] + w[c]);
                if (about > d*OSD_ROUNDING) continue;
                e[0] = ea[0] ^ g[b] ^ g[c];
            }
            float dd = KN(wdist)(e, w, 0.0f, d);
            if (dd < d) { d = dd; memcpy(best, e, sizeof best); }
        }
    }
    int nh = 0; uint32_t crc = 0;
    for (int c = 0; c < CODE_WORDS; c++) nh += KN(pc)(best[c]);
    for (int i = 0; i < LDPC_N; i++) cw[idx[i]] = (signed char)(((best[i>>CODE_WORD_SHIFT] ^ h[i>>CODE_WORD_SHIFT]) >> (i&CODE_WORD_MASK)) & 1);
    for (int i = 0; i < LDPC_K; i++) if (cw[i]) crc ^= T->crc_bit[i];
    *nhard = crc ? -nh : nh; *dmin = d;
    #undef ISAP
    #undef PAR
}

/* ==== signal subtraction =================================================== */
KIN void KN(sincos8)(v8f x, v8f *s, v8f *c) {                  /* 0 <= x < 200 */
    v8i n = __builtin_convertvector(x*SET8(TWO_OVER_PI) + SET8(0.5f), v8i);
    v8f k = __builtin_convertvector(n, v8f);
    x = ((x - k*SET8(HALF_PI_A)) - k*SET8(HALF_PI_B)) - k*SET8(HALF_PI_C);
    v8f y = x*x;
    v8f sp = x + x*y*(SET8(SIN_X3) + y*(SET8(SIN_X5) + y*SET8(SIN_X7)));
    v8f cp = SET8(1.0f) + y*SET8(COS_X2) + y*y*(SET8(COS_X4) + y*(SET8(COS_X6) + y*SET8(COS_X8)));
    v8i sw = -(n & 1);
    v8f sn = SEL8(sw, cp, sp), cs = SEL8(sw, sp, cp);
    *s = (v8f)((v8i)sn ^ ((n & 2) << SIGN_SHIFT));
    *c = (v8f)((v8i)cs ^ (((n + 1) & 2) << SIGN_SHIFT));
}
KFN void KN(tx_symbol)(double ph0, double w0, int tprev, int tcur, int tnext, float *cr, float *ci) {
    const ft8_tables *T = &ft8_tab;
    static const float ramp8[PHB] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
    const v8f w = SET8((float)w0), tp = SET8((float)tprev), tc = SET8((float)tcur), tn = SET8((float)tnext);
    for (int b = 0; b < NSPS/PHB; b++) {
        /* phase at the block start in double, then small float increments */
        double p = ph0 + w0*(b*PHB) + tprev*T->ph_cum[2][b] + tcur*T->ph_cum[1][b] + tnext*T->ph_cum[0][b];
        p -= TWO_PI*(double)(long long)(p*ONE_OVER_TWO_PI);
        const v8f base = SET8((float)p);
        for (int t = 0; t < PHB; t += LANES) {
            int u = b*PHB + t; v8f s, c;
            v8f x = base + (w*LD8(ramp8 + t) + (tp*LD8(T->ph_dev[2] + u) + tc*LD8(T->ph_dev[1] + u) + tn*LD8(T->ph_dev[0] + u)));
            KN(sincos8)(x, &s, &c);
            ST8(cr + u, c); ST8(ci + u, s);
        }
    }
}
KFN void KN(sub_sums)(const float *x, const float *cr, const float *ci, const sub_filter *F, subsum_t *o) {
    const v8f c0 = LD8(F->c), c1 = LD8(F->c + LANES), s0 = LD8(F->s), s1 = LD8(F->s + LANES);
    for (int b = 0; b < NSPS/SUBD; b++) {
        int i = b*SUBD;
        v8f d0 = LD8(x + i), d1 = LD8(x + i + LANES);
        v8f r0 = d0*LD8(cr + i), r1 = d1*LD8(cr + i + LANES), q0 = -d0*LD8(ci + i), q1 = -d1*LD8(ci + i + LANES);
        v8f h1 = KN(hadd)(r0 + r1, q0 + q1), h2 = KN(hadd)(r0*c0 + r1*c1, q0*c0 + q1*c1), h3 = KN(hadd)(r0*s0 + r1*s1, q0*s0 + q1*s1);
        u8f a, z; a.v = KN(hadd)(h1, h1); z.v = KN(hadd)(h2, h3);
        ST4(o->b[b], a.q[0] + a.q[1]); ST4(o->b[b] + 4, z.q[0] + z.q[1]);
    }
}
KFN void KN(sub_amplitude)(const subsum_t *sums, const sub_filter *F, float *ar, float *ai) {
    enum { NB = NSPS/SUBD }; const int N = F->blocks, H = N/2, RING = N + 1;
    typedef double v4d __attribute__((vector_size(32))); typedef double v4du __attribute__((vector_size(32), aligned(8), may_alias));
    typedef double v2d __attribute__((vector_size(16)));
    typedef union { v4d v; v2d h[2]; double d[4]; } u4d;
    double ring[SUBROT_MAX+1][LANES];                          /* the running totals at the last RING edges */
    v4d r0 = {0,0,0,0}, r1 = r0;                               /* sum y, sum y;  sum y cos, sum y sin */
    int slot = 0, rot = 0, orot = N - H;                       /* e mod RING, e mod N, (e-H) mod N */
    for (int e = 0; e <= SUBBLK + H; e++) {                    /* the totals now cover blocks 0..e-1 */
        *(v4du *)ring[slot] = r0; *(v4du *)(ring[slot] + 4) = r1;
        int q = e - H;                                         /* the output at edge q takes blocks q-H .. q+H-1 */
        if (q >= 0) {
            u4d w0 = {r0}, w1 = {r1};
            if (q >= H) { int o = slot + 1 == RING ? 0 : slot + 1; w0.v -= *(v4du *)ring[o]; w1.v -= *(v4du *)(ring[o] + 4); }
            double c = F->rot_c[orot], s = F->rot_s[orot], g = 0.5/F->sum;
            if (q <= H) g *= F->end[0][q];
            if (SUBBLK - q <= H) g *= F->end[1][SUBBLK - q];
            u4d y; y.h[0] = (v2d){g, g}*(w0.h[0] + (v2d){c, c}*w1.h[0] + (v2d){s, s}*w1.h[1]);
            ar[q] = (float)y.d[0]; ai[q] = (float)y.d[1];
        }
        if (e < SUBBLK) {
            const float *b = sums[e/NB].b[e % NB]; double c = F->rot_c[rot], s = F->rot_s[rot];
            v4d b1 = {b[4], b[5], b[6], b[7]}, turned = {-(double)b[6], -(double)b[7], b[4], b[5]};
            r0 += (v4d){b[0], b[1], 0.0, 0.0};
            r1 += (v4d){c, c, c, c}*b1 + (v4d){s, s, s, s}*turned;
        }
        if (++slot == RING) slot = 0;
        if (++rot == N) rot = 0;
        if (++orot == N) orot = 0;
    }
}
KFN void KN(sub_apply)(const float *x, float *y, const float *cr, const float *ci, const float *ar, const float *ai) {
    static const float f16[SUBD] = {0,.0625f,.125f,.1875f,.25f,.3125f,.375f,.4375f,.5f,.5625f,.625f,.6875f,.75f,.8125f,.875f,.9375f};
    const v8f two = SET8(2.0f);
    for (int b = 0; b < NSPS/SUBD; b++) {
        v8f r0 = SET8(ar[b]), dr = SET8(ar[b+1] - ar[b]), q0 = SET8(ai[b]), dq = SET8(ai[b+1] - ai[b]);
        for (int t = 0; t < SUBD; t += LANES) {
            int i = b*SUBD + t; v8f f = LD8(f16 + t);
            v8f zr = (r0 + dr*f)*LD8(cr + i) - (q0 + dq*f)*LD8(ci + i);
            ST8(y + i, LD8(x + i) - two*zr);
        }
    }
}

KFN void KN(zoom)(const float *x, const float *taps, float *out, int n) {
    v4f one = {0,0,0,0}, two = one;                            /* what the next two outputs (real, imaginary) have so far */
    for (int b = 0; b < n; b++, x += ZOOM) {
        const v8f x0 = LD8(x), x1 = LD8(x + LANES); v8f re[ZOOM_ORDER], im[ZOOM_ORDER];
        for (int k = 0; k < ZOOM_ORDER; k++) {
            const float *r = taps + k*ZOOM_ROW, *i = r + ZOOM_ORDER*ZOOM_ROW;
            re[k] = x0*LD8(r) + x1*LD8(r + LANES); im[k] = x0*LD8(i) + x1*LD8(i + LANES);
        }
        u8f a, c;                                              /* the parts for this output and the next one, and for the one after */
        a.v = KN(hadd)(KN(hadd)(re[0], im[0]), KN(hadd)(re[1], im[1])); c.v = KN(hadd)(KN(hadd)(re[2], im[2]), SET8(0.0f));
        const v4f now = a.q[0] + a.q[1], after = c.q[0] + c.q[1], done = one + now;
        out[2*b] = done[0]; out[2*b+1] = done[1];
        one = two + SHUF4(now, now, 2, 3, 2, 3); two = after;
    }
    out[2*n] = one[0]; out[2*n+1] = one[1]; out[2*n+2] = two[0]; out[2*n+3] = two[1];
}

#include "track_impl.h"

static const ft8_kernels KN(kernels) = {
    KN(real_power), KN(real_band), KN(band_change), KN(sync_bins), KN(sync_power), KN(demod), KN(tone_amplitudes),
    KN(bp), KN(osd), KN(tx_symbol), KN(sub_sums), KN(sub_amplitude), KN(sub_apply), KN(zoom),
    KN(track_quick), KN(track_prepare), KN(track)
};

#undef VL
#undef VF
#undef VLD
#undef VST
#undef VSET
#undef V_EVEN
#undef V_ODD
#undef V_REV_EVEN
#undef V_REV_ODD
#undef GT8
#undef SET8
#undef MAX8
