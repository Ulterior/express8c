/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* fft_plans.h -- the fastest FFTW plans for the lengths in fft.c, found once with FFTW_PATIENT, in the text form
 * that FFTW calls wisdom. Searching takes FFTW from seconds to minutes; reading these takes a fraction of a millisecond.
 *
 * There is a list for processors with AVX, one for SSE2, and one for ARM, found on a Raspberry Pi 5. A routine or a length that does not
 * fit the processor makes FFTW ignore that plan without a word, so check with fftwf_print_plan after a change. For all other
 * processors, and for a length that is not here, FFTW makes a plan of its own. */
#ifndef FT8_FFT_PLANS_H
#define FT8_FFT_PLANS_H

/* a step of a plan: the routine, and for which problem; or which kind of loop, and for which problem */
#define PLAN_FLAGS " #x11048 #x11048 #x0 "
#define PLAN_STEP(routine, problem) "(fftwf_codelet_" routine " 0" PLAN_FLAGS problem ")\n"
#define PLAN_LOOP(kind, problem) "(fftwf_dft_vrank_geq1_register " kind PLAN_FLAGS problem ")\n"

#define FFT_PLANS_AVX \
    /* 1920, spectra: NH_SPEC */ \
    PLAN_LOOP("0", "#x7c7f8f6a #x17c7c4e8 #xff8cc19d #xc41591c1") \
    PLAN_STEP("n2fv_12_avx", "#xcf42e93c #x94a10d29 #xc33cd544 #xaa9ab0d2") \
    PLAN_STEP("t2fv_8_avx", "#x4c369812 #x5539c13d #x354e27e1 #x01c1554f") \
    PLAN_STEP("t2fv_20_avx", "#x3bcae30f #x7d02bc18 #x1cc7910c #x47b861b7") \
    /* 96000, the recording: DS_NFFT1/2 */ \
    PLAN_STEP("t2fv_20_avx", "#x5881badb #xd81bea41 #x5fb62c0c #x7b8a049b") \
    PLAN_STEP("n2fv_20_avx", "#x7763f8e2 #x1ca173e9 #xb308b84b #xcf7f633f") \
    PLAN_LOOP("0", "#xf54a4f2b #xa4416943 #xa986deb0 #xc2179532") \
    PLAN_LOOP("0", "#x85c41fd8 #xfd6b744b #x2d896262 #x4a6d8f1d") \
    PLAN_STEP("t1fv_12_avx", "#x4aba9563 #xe5d0041c #x60ffb228 #x3c8c00bb") \
    PLAN_STEP("t1fv_20_avx", "#xe414514d #xbe6457a7 #x2602783e #xe9d38f7e") \
    /* 3200, a candidate: NFFT_DS */ \
    PLAN_STEP("t2bv_10_avx", "#x5be332e2 #x7da50680 #x3580e7ad #xaaa7b217") \
    PLAN_STEP("n2bv_20_avx", "#x95b4e4c2 #x05f941b4 #xaa7d1766 #xf87b3887") \
    PLAN_STEP("t2bv_16_avx", "#x9b532b76 #x3bde0fb4 #x433c44cb #xced28a52") \
    PLAN_LOOP("0", "#x1e38e955 #x4a80cf4a #xfb20d5eb #x496fb068") \
    /* 45000, time refinement: TRIAL_NFFT */ \
    PLAN_LOOP("0", "#x2b4ba1b9 #x773a5650 #x6c0cd7d0 #x05a2fd44") \
    PLAN_STEP("t1fv_15_avx", "#x4bb7cd0e #xa431c27d #x43a0ca9f #x6d7ac4fc") \
    PLAN_STEP("n2fv_20_sse2", "#x77d7904a #x288cbaa5 #x5450c6c7 #x83381726") \
    PLAN_STEP("t1fv_10_avx", "#x31670394 #xa60501fb #x4465184d #x9f4daf97") \
    PLAN_STEP("t1fv_15_avx", "#x44536e56 #x8e57b26e #x39100bda #x5dc9cea9") \
    PLAN_LOOP("0", "#x8c744ec5 #xefaaf7af #x29a14634 #x16d0a2bc") \
    /* 12000, the corrected one: ZOOM_NFFT */ \
    PLAN_STEP("t2fv_5_avx", "#xe4786da7 #x04d79931 #xf1344eb8 #x20d42971") \
    PLAN_LOOP("0", "#x4293c4af #x80525710 #x362a7b0a #xbe6f4fc4") \
    PLAN_STEP("t2fv_10_avx", "#xf840ec0c #x215cc628 #x48451e3b #x98d37ea2") \
    PLAN_LOOP("0", "#x516a2779 #xb75ff788 #xf1026885 #x61c3e69c") \
    PLAN_STEP("t1fv_12_avx", "#x8689686a #x54d2b644 #x6f9fa6b3 #xc23b9f26") \
    PLAN_STEP("n2fv_20_avx", "#xe2d62df3 #xeff88d8f #x8a374f5e #x8abee639")

#define FFT_PLANS_SSE2 \
    /* 1920, spectra: NH_SPEC */ \
    PLAN_LOOP("0", "#x7c7f8f6a #x17c7c4e8 #xff8cc19d #xc41591c1") \
    PLAN_STEP("n2fv_12_sse2", "#xcf42e93c #x94a10d29 #xc33cd544 #xaa9ab0d2") \
    PLAN_STEP("t2fv_8_sse2", "#x4c369812 #x5539c13d #x354e27e1 #x01c1554f") \
    PLAN_STEP("t2fv_20_sse2", "#x3bcae30f #x7d02bc18 #x1cc7910c #x47b861b7") \
    /* 96000, the recording: DS_NFFT1/2 */ \
    PLAN_STEP("t2fv_20_sse2", "#x941721ea #xa9a8ced5 #x3ce66bb6 #xf524c6f5") \
    PLAN_STEP("n2fv_12_sse2", "#x5bf1ce20 #x63fecc6e #xc8887508 #x19b9e20b") \
    PLAN_LOOP("0", "#xf67bd5a2 #x4195ed0f #xc1eb7aa8 #xe2936dc9") \
    PLAN_STEP("t1fv_20_sse2", "#xe414514d #xbe6457a7 #x2602783e #xe9d38f7e") \
    PLAN_LOOP("0", "#x9c461d5a #x5f9a195a #x38544540 #x201b9f84") \
    PLAN_STEP("t2fv_20_sse2", "#x4aba9563 #xe5d0041c #x60ffb228 #x3c8c00bb") \
    /* 3200, a candidate: NFFT_DS */ \
    PLAN_STEP("t2bv_20_sse2", "#x9b532b76 #x3bde0fb4 #x433c44cb #xced28a52") \
    PLAN_STEP("t2bv_8_sse2", "#x94b7c5f8 #x0ca97ec2 #x396768b6 #x5ab930bf") \
    PLAN_LOOP("0", "#xbba7f25b #xff126542 #x30138b0b #xd1109054") \
    PLAN_STEP("n2bv_20_sse2", "#xe3edc774 #x7dd9162b #x4faf30b8 #x31e29e81") \
    /* 45000, time refinement: TRIAL_NFFT */ \
    PLAN_LOOP("0", "#xc0d78bfa #x14a95852 #xbb0fc3d2 #xbf19faf3") \
    PLAN_STEP("t1fv_15_sse2", "#x12aef5ca #x726bd428 #xee50a62c #x27fdb6dc") \
    PLAN_STEP("t1fv_20_sse2", "#x31670394 #xa60501fb #x4465184d #x9f4daf97") \
    PLAN_LOOP("0", "#xd187604e #xb32e3b5b #x3a4450eb #x9f9c4c54") \
    PLAN_STEP("n2fv_10_sse2", "#xb061d895 #x195831e9 #x128cd306 #x544b1d8e") \
    PLAN_STEP("t1fv_15_sse2", "#xda5076e2 #x934b5f53 #xcb6e9824 #xdc5a2473") \
    /* 12000, the corrected one: ZOOM_NFFT */ \
    PLAN_STEP("t2fv_20_sse2", "#x8689686a #x54d2b644 #x6f9fa6b3 #xc23b9f26") \
    PLAN_STEP("t2fv_10_sse2", "#x4a4a13b1 #x81904460 #x024f6654 #x90065b22") \
    PLAN_STEP("t2fv_5_sse2", "#x22b26bdf #xba8b44dc #x9dba9856 #x4c96142d") \
    PLAN_LOOP("0", "#x8488ab23 #x1dc56eb4 #x59d988c5 #xe3931563") \
    PLAN_STEP("n2fv_12_sse2", "#xfa515086 #x0b520d6f #xfbabb238 #x6965035b") \
    PLAN_LOOP("0", "#x84c5d371 #x063bf1ad #x65839e11 #xf5a75468")

#define FFT_PLANS_NEON \
    /* 1920, spectra: NH_SPEC */ \
    PLAN_STEP("n2fv_6_neon", "#xfd5a65cb #xf75984ea #xa8fcb271 #x0d149c01") \
    PLAN_STEP("t2fv_16_neon", "#xfdd8fcb4 #x594fc704 #x27fd452f #xc597280a") \
    PLAN_LOOP("0", "#x3637f7b5 #x0a4e3ed5 #xfc169931 #xcb932ea8") \
    PLAN_STEP("t2fv_20_neon", "#x952f8494 #x3a77aa53 #xe745720c #x6756ba7f") \
    /* 96000, the recording: DS_NFFT1/2 */ \
    PLAN_LOOP("0", "#x37208d65 #x97e4c772 #x2462e191 #xfd9d3c9f") \
    PLAN_STEP("t2fv_20_neon", "#x264decca #xd23aabb6 #x7be01242 #xe04f6578") \
    PLAN_LOOP("0", "#xaf91107d #x9798277a #x1e7866e3 #x8572bf34") \
    PLAN_STEP("n2fv_20_neon", "#x20f14ad4 #xcbbb2895 #xfb8aff52 #x31489c3f") \
    PLAN_STEP("t2fv_20_neon", "#x2070e8a1 #xbac4b3df #xa0725af5 #x6939f418") \
    PLAN_STEP("t1fv_12_neon", "#x98eb0422 #x1d79e699 #xf959f13b #xc0b57ccb") \
    /* 3200, a candidate: NFFT_DS */ \
    PLAN_LOOP("0", "#x26badd3c #x273203d5 #xcc545e2d #x4c19bb83") \
    PLAN_STEP("t2bv_20_neon", "#xeee0a659 #xc3915b83 #x73d12fd8 #x07e42f59") \
    PLAN_STEP("t2bv_8_neon", "#xd66caac0 #xbce1c143 #xdc818991 #xef5ecd58") \
    PLAN_STEP("n2bv_20_neon", "#x0e47f0ae #x978f8f2b #x5abf4ff0 #x5e6a792d") \
    /* 45000, time refinement: TRIAL_NFFT */ \
    PLAN_STEP("t1fv_15_neon", "#x24d77289 #xf5bf76cb #xcfad270b #xc6f1eb3e") \
    PLAN_LOOP("0", "#x94c3fb94 #x705ccf71 #x87866b69 #x1907b70b") \
    PLAN_LOOP("1", "#x95fda77a #x5a4ed657 #xd222b73e #x8fa4e963") \
    PLAN_STEP("t2fv_10_neon", "#x76d426ce #x3d1e46c5 #x08b47d82 #x203b4abe") \
    PLAN_STEP("t1fv_15_neon", "#xd63a0559 #x769bef66 #xfb319e09 #x65e4d08b") \
    PLAN_STEP("n1fv_20_neon", "#x169a2bda #xa2af56c3 #xd9ee051e #x2ef76d5d") \
    /* 12000, the corrected one: ZOOM_NFFT */ \
    PLAN_LOOP("0", "#xc15ab977 #x5a36fd6d #x25592ecb #xfe1b9b94") \
    PLAN_STEP("t2fv_10_neon", "#xe82325e5 #xc59fb074 #xaf7210f5 #x49ad351d") \
    PLAN_LOOP("0", "#x437dbd2a #xa18e1ed4 #x7f77be25 #x06042a0e") \
    PLAN_STEP("t2fv_10_neon", "#xbc254a0c #xe490ccc3 #xb58aa663 #x7275451d") \
    PLAN_STEP("n2fv_6_neon", "#xe5ec514f #xd5782d9d #xb284dadc #x36becc7a") \
    PLAN_STEP("t2fv_20_neon", "#x6441211c #x6a408fb6 #x5a67da6d #x539e61d5")
#endif
