# Project

The Project page (R-850). [Docs index](../README.md).

The Project tool, after Work, shows the picked project's tracks (its themes and pieces) and the motifs they share (`views/project-view.js` over `models/project-model.js`). The project is the sidebar picker's; with All projects the page says "Pick a project" and sends nothing. The page reads only: it edits nothing.

## Query

It asks `project.motifs` with `project_id` ([variants](../../../workshop/docs/variants.md)): the `tracks` and, for the root of each motif the project holds or a track uses, the family cut to the project's members. The page redraws when the picker changes or the project's items do.

## Tracks

A list of the tracks: the name (opens the theme or piece in its tool), its type and its version.

## Motifs

A table: a row for each family (the root's name, opens the motif page) and a column for each track. A cell holds the places the track uses the family's members (`how.where` joined by commas, as the Family tab names them), with the member's name in brackets when it is not the root; a track that does not use the family has a blank cell. A cell's title is how the track uses the member (the Family tab's text, such as `uses v1 in basic`) and, for a composed theme, a line for each development: its idea, development and fidelity.
