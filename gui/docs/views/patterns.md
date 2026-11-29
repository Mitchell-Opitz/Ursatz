# The Patterns page

The Patterns page (R-793) is the tool where the accompaniment patterns of the knowledge are listed, heard, and added to from a piece of the Library. It is `views/patterns-view.js` over `models/patterns-model.js`, a tool after the Harmony Lab in the shell. It holds no music: the list, the figures and the sound are the workshop's and the Composer's. Back to the [docs index](../README.md).

- **The list** is the query `knowledge.patterns`: each accompaniment pattern with its layer (`bass`, `chords`, `arpeggio`, `pad`), its character words and whether it is hers (`user.` ids are marked *mine*, the rest *built in*). A filter by layer narrows it; the radio beside a row selects it. The list reloads when an item changes.
- **Hear** sends `composer.progression` with the selected pattern as `accompaniment.pattern`, a progression typed as Roman numerals (`I vi IV V` by default, one chord a bar, 1 to 8 chords) in the key chosen (the tonic; the material and meter are the Harmony Lab's defaults), and mounts the answer's MusicXML and playback in the score workspace, as the Harmony Lab does. Nothing is saved.
- **Extract** reads a pattern out of a library piece: the piece (`library.list`), the part and staff of the file, the bars (`2-5`), the name and optionally the layer go to `knowledge.extract` ([workshop](../../../workshop/docs/knowledge.md#knowledge-extract), [how it is read](../../../analyzer/docs/extract.md)). The page checks each field before it sends and shows the entry's id, grid, layer and steps (`root@0 third@1 rest`: the role and the octave above the figure's lowest note).
- **Keep** sends the command `knowledge.add` with the extracted entry; the list then holds it as *mine* and Hear can use it. An id the knowledge already has is refused with the workshop's message.

Editing a pattern's steps by hand is not on the page. Its tests are `patterns-model.test.js` and `patterns-view.test.js`.
