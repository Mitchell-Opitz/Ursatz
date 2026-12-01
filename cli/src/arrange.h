#ifndef URSATZ_CLI_ARRANGE_H
#define URSATZ_CLI_ARRANGE_H

#include "commands.h"

/*
 * "ursatz arrange <plan.json | item:<id>> (--ensemble <id> | --arrangement <file>)" (R-824): gives the lines of a plan to parts. A plan file is written
 * as a MIDI file and MusicXML (--midi, --musicxml) and as the arranged plan (--out), and the parts are printed one a line. An item gets its next version,
 * composed again at the seed of the old one. Exit status: 0 success, 1 usage or a refusal of the request, 2 both or neither of --ensemble and --arrangement
 * or any other failure, 3 an output file could not be written.
 */
int run_arrange(const CliArgs *args);

#endif
