# Contributing

Reports of faults and pull requests are welcome.

- **Never attach files of the game**, nor pictures or sounds made from them, to
  an issue or a pull request. Do not post links to copies of the game.
- **For a fault**, first compare the hashes of your `RETAL.00` and `RETAL.01`
  with those in [`README.md`](README.md#game-files). Then give the version, the
  computer or the emulator, and what you did, and the hashes only if they differ.
  Say how the original behaves, if you know.
- **The original's defects are kept.** A change to the game's rules has to follow
  what the original program does.
- **Space is scarce.** The game's code and its near data have to fit in one
  segment each. See [`doc/port/design.md`](doc/port/design.md).
- **Run `python3 tools/format.py`** before you send a change of the C source.
  [`doc/port/c_style.md`](doc/port/c_style.md) has the rest of the style.

The work is done in a private repository, and each release is one commit here.
A pull request is therefore not merged with GitHub's button. Its change is made
in the private repository, comes back with the next release, and is credited in
the release notes.

Before a pull request:

```bash
wmake
wmake check
wmake smoke
RETAL_ORIGINAL=DIRECTORY wmake smoke-original
```

`DIRECTORY` holds your own `RETAL.00` and `RETAL.01`.
