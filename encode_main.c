/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* encode_main.c — command-line FT8 encoder.
 *
 *   express8c_encode ft8       [options] <out.wav> <message>
 *   express8c_encode multift8  [options] <out.wav> <messages.txt>
 *
 * Note the asymmetry: ft8 takes the message on the command line, multift8 takes
 * a FILE of messages (one per line, "-" for stdin) and lays them out across the
 * band. Both accept --help. Argument parsing is in
 * encode_ft8_cli / encode_multift8_cli.
 *
 * The encoder refuses to overwrite an existing output file, by design -- delete
 * it first, or write to a new name. "-" writes to standard output.
 */
#include <stdio.h>
#include <string.h>

#include "encode_ft8.h"
#include "ft8_constants.h"

static void usage(const char *prog) {
    fprintf(stderr,
        "usage: %s ft8       [options] <out.wav> <message>\n"
        "       %s multift8  [options] <out.wav> <messages.txt>\n"
        "\n"
        "  ft8        one message, given on the command line\n"
        "  multift8   many messages, one per line in a file (- for stdin),\n"
        "             spread across the band\n"
        "\n"
        "  --help on either sub-command for the full option list\n"
        "  (an existing output file is never overwritten -- remove it first)\n"
        "\n"
        "examples:\n"
        "  %s ft8 -r 12000 -b 1500 out.wav \"CQ G0ABC IO91\"\n"
        "  printf '%%s\\n' \"CQ G0ABC IO91\" \"K1ABC W9XYZ -05\" > msgs.txt\n"
        "  %s multift8 -r 12000 out.wav msgs.txt\n",
        prog, prog, prog, prog);
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(argv[0]); return EXIT_USAGE; }

    /* cmdpos is the index of the first argument belonging to the sub-command. */
    if (!strcmp(argv[1], CMD_FT8))      return encode_ft8_cli(argc, argv, 2);
    if (!strcmp(argv[1], CMD_MULTIFT8)) return encode_multift8_cli(argc, argv, 2);

    if (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--" OPT_HELP)) { usage(argv[0]); return EXIT_OK; }

    fprintf(stderr, "%s: unknown sub-command '%s'\n\n", argv[0], argv[1]);
    usage(argv[0]);
    return EXIT_USAGE;
}
