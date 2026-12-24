/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */

#ifndef __EXPRESS8C_WAV
#define __EXPRESS8C_WAV

int write_wav_header(FILE * const f, uint16_t num_channels, uint32_t sample_rate, uint32_t sample_count);

int write_wav_file(const char * const dest, uint32_t sample_rate, uint16_t num_channels, float const ** const samples, uint32_t const * const sample_counts, FILE * const log);

#endif
