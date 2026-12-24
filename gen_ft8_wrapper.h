/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#ifndef __EXPRESS8C_GEN_FT8_WRAPPER
#define __EXPRESS8C_GEN_FT8_WRAPPER

int gen_ft8(char * message, size_t msglen, int * itone_out, void *ctx);
int gen_ft8wave(int * itone, int sample_rate, float baseband_freq_hz, float ** const samples, void *ctx);

#endif
