#!/bin/bash
# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# regress3.sh -- regress.sh at depth 3 (slower)
DEPTH=3 exec "$(dirname "$0")/regress.sh"
