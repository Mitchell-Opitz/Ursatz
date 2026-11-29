#ifndef URSATZ_CLI_EXTRACT_H
#define URSATZ_CLI_EXTRACT_H

#include "commands.h"

/*
 * The `extract` subcommand (R-793, P73 B7): an accompaniment pattern read out of a passage of a MIDI or MusicXML file, over the workshop's tool extract
 * (the Analyzer's analyzer_extract_pattern). It prints the K11 entry `user.pattern.<name>`; with --keep it also adds the entry to the data folder
 * (the command knowledge.add). Returns the exit status:
 *   0  success
 *   1  usage, an input that cannot be read, bars or a part the file does not have, a meter the rows do not cover
 *   2  the data folder cannot be opened or written (--keep), or any other failure
 */
int run_extract(const CliArgs *args);

#endif
