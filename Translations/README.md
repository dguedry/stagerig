# Translating StageRig

One file per language: `fr.txt` (French), `de.txt` (German). Each line is the
English as StageRig shows it, then the translation:

    "Save As..." = "Enregistrer sous..."
    "Sound {from} is now {to}" = "Le son {from} devient le {to}"

- Keep the English side exactly as it is: it is how StageRig finds the line.
- Keep the `{places}` as they are, in the order your language wants them.
- A line that is missing stays in English, so a language can be finished bit by bit.
- `...` at the end of a button means it opens a window: keep it.

To try a translation: Options > StageRig > Language, then start StageRig again.
The tablet follows the computer's language.

`scripts/i18n-check` says how far each language is. `scripts/i18n-check fr`
lists the French lines still missing, ready to fill in. The *Test language* in
Options shows every word that can be translated as `[Ŝåvé ~]`: a word still in
plain English is not translatable yet, and one that is cut off needs more room.
