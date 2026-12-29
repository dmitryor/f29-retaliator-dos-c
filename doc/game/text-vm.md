# Text script VM

All text on the screen, from the menus to the cockpit, is drawn by the text script VM. A script is a
byte stream of characters and of commands that move the pen or set the colours. The original is
`texteng.inc`.

`src/m_script.h` lists the byte codes.

## Constraints

- **There is one text state, and it carries over.** The pen, the margin, the colours, the font and
  the line height are kept in registers and patched code. A script that sets no colour draws in the
  last one used, and some rely on it: the theatre menu uses the main menu's.
- **A chunk ends at a byte with bit 7 set, and that byte is still executed.** Without it the
  interpreter continues into the data that follows.
- **The current font is a routine that can be replaced,** and a caller may put its own in its place
  to catch the characters. Such a caller must restore the font.

## Lists of texts

Each script's bytes are right behind the call that runs it. Lists of texts are chunks one behind
another: mission names, base names, medals, the war news. `TextVmSkipChunks` (`SkipTextChunks`,
`5cee`) finds the one with a given number. Three lists are reached through a table of distances
(`CampaignNamesPool`, `WeaponAbbrevOffsets`, `OutcomeChunkOffsetTable`).

The last two stock phrases are not fixed. They are head to head's status line and the opponent's
last message ([`head-to-head.md`](head-to-head.md)).

## Fonts

| Routine | Letters | Pen moves |
|---|---|---|
| `TextVmBlitGlyphBig` | 8 pixels wide | 8 |
| `TextVmBlitGlyph` | 4 x 5, the small font of the HUD and the MFDs | 4 |
| `TextVmBlitGlyphProportional` | up to 8 wide, in two colours, the font of the text pages | by `FontGlyphWidths`; 4 for a space |

Resource `0bh` followed directly by `0ch` holds the big and the proportional font
(`LoadMenuFontResource`, `main.inc` `0113..0122`). The small one is part of the program. There are
only capital letters.

Three callers catch the characters: the numbers below, the loadout page's weight
(`SkipLeadingDigit`), and the caption of the base page (`SkipGlyphsThroughColon`).

## Numbers

`TextVmDrawTwoDigits`, `TextVmDrawFourDigits`, `TextVmDrawFiveDigits` and `TextVmDrawSixDigits`
always draw that many digits. Two digits of a number above 99 do not wrap: the first runs on through
the characters after `9`. `TextVmDrawNumberNoLeadingZeros` puts in a font that drops zeros until the
first other digit; zero itself is one `0`. `TextVmDrawHexByte` uses the small font.

## In this port

`src/v_text.c` has the interpreter, the three fonts and the routines for numbers. The text state is
`g_text`, and the current font a function pointer, `TextGlyphProc`.

**Scripts in C.** The port has a named array next to the function that draws a text.
`src/m_script.h` has the names for writing a script: `TEXT_VM_*` spell the commands, and
`TEXT_VM_END_*` the same commands as the last of a chunk. A last letter or phrase with bit 7 set is
written as its byte, for example `"OK\xa1"` for "OK!".

**The scripts hold the original's bytes.** They were copied from the assembly by a tool and compared
byte for byte. Compare again in the same way after editing one by hand.

**Lists and phrases.** The three lists with a table of distances have a table of offsets here.
`TextVmBindLiveChunks` says where the two phrases of head to head are; until then they are empty.

**`FormatUnsignedDecimal`** belongs to the port, for the lines that the profile images print.

### Tests

`tests/text_test.c` checks the starting position, the colours, the end of a chunk and the order in
which a letter's two layers are drawn. With a font that only records, it checks the zero filter, the
command that runs a caller's chunk, and a phrase within a phrase.
