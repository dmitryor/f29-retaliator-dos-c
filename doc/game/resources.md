# Resource loading

The game's pictures, models, maps, fonts and sound driver are packed into two files, `RETAL.00` and
`RETAL.01`. One routine finds a resource, reads it, unpacks it, and prepares it for the planar
screen. The original is `system.inc` (`d20f..d53c`) and the catalogues of `catalogues.inc`. The
catalogues in `src/resource.c` list the resources, and `src/resource.h` says what each selector is.

## Constraints

- **A load cannot fail back to its caller.** A file that cannot be opened, or a short read, goes to
  the current error handler (`Smc_ResourceErrorHandler`). The handler either ends the program or
  returns, and then the read is tried again. It must be set before the first load.
- **Nothing in the data is checked.** A selector, a length and a run are trusted, so a wrong
  selector or destination overwrites memory.
- **Sprites expand by a quarter during loading, and their position changes.** See "Sprites" before
  loading one anywhere but at offset 0.
- **Every load reads through one buffer,** which is filled so that the data ends at its end
  ([`memory.md`](memory.md), "Buffer for packed data"). The menu reads the pilot's log file through
  it too.

## Resource lookup

A selector has the file in bits 9 and up and the number in the catalogue in bits 0 to 8: `0000h` is
the first in `RETAL.00`, `0200h` the first in `RETAL.01`. The files have 16 and 19 resources.

A catalogue entry is four bytes: the place in the file in the low three, then the type, whose low
four bits pick the decoder. The stored length is not written anywhere. It is the next entry's place
minus this one's, in 16 bits, so each catalogue ends in one more entry that only marks the end. The
subtraction is in `SetupResourceBuffers`, and it works on the registers that the DOS seek returned.

A file stays open for the next load until the other one is needed, a load fails, or the program
ends.

## Run-length decoding

Runs of a byte are packed, with `26h` as the mark (`d409..d439`):

| Bytes | Meaning |
|---|---|
| `26h`, 0 | one `26h` |
| `26h`, n from 1 to `7fh`, b | b, n + 2 times; b is remembered |
| `26h`, n from `80h` | the remembered byte, (n & `7fh`) + 2 times; it is 0 at the start |
| anything else | itself |

The 2 comes from two `STOSB` around the `REP STOSB`, at `d42b` and `d430`.

## Decoders

The type then picks a routine that works on the unpacked bytes in place:

| Type | On an EGA or VGA |
|---:|---|
| 0, 2, 3 | nothing |
| 1 | reverses bytes 4 to 7 of every eight, which is the order that `Blit` wants |
| 5 | puts a mask in front of every four bytes |
| 4 | the same as 5, then reverses the last four bytes of every ten |
| 6 | a theatre's map: type 1 over the first `2000h` bytes and over `0800h` more after the sector map |

Each type has another half for CGA and Tandy.

### Sprites

The mask of types 4 and 5 is `~(b0 & b1) | b2 | b3`: colour 3 is transparent.

Because each four bytes become five, the data is expanded from its end. The end's place is counted
from the **start of the segment** and not of the image: it is multiplied by 5/4 (`d4fd..d50e`). So a
sprite sheet loaded at `X` ends up at `X * 5/4`. This lets every sprite's offset be scaled by the
same 5/4 when it is drawn (`display.inc` `66b9`), whichever sheet of the segment it is in. It is
also why the loader takes the segment and the offset apart.

Seg6 depends on it. Resource `0dh` is loaded at 0 and `0eh` at `3ea8h` (`main.inc` `0125..0137`);
`0dh` grows to `4e52h`, which is `3ea8h * 5/4`, so the two fit together exactly.

## Cache

While `Smc_ShouldCache` has bit 0 set, a load also keeps the packed bytes in the memory above the
read buffer, and a later load of the same resource takes them from there (`d20f..d2c8`,
`d3e4..d409`). The entries form a chain. Each starts on a paragraph with the segment of the next
entry and the selector, and the chain ends at an entry whose next segment is 0. Entries are never
evicted. A resource that would not fit is not kept.

`ResourceCacheReset` empties the chain and turns caching on, at the original's three points: at the
start (`d596`), after the first picture of the title (`main.inc` `00d5`), and once the pilot log is
read (`01e8`), after which it stays on. It is off for the sound driver and that first picture
(`007e`), for the art that the title's first round loads, and for the last two title pages (`01b3`).

Without memory above the read buffer the program ends (`d56f`).

## In this port

`ReadResourceFromRetalFile` in `src/resource.c` loads a resource. The program holds only the
catalogues. The files stay the user's own, unchanged.

- **Files.** `src/i_dos.c` opens `RETAL.00` or `RETAL.01` in the current directory, or in the one
  given on the command line (`ResourceIoSetRoot`).
- **Errors.** The handler is `g_resource_error_handler` (D019 in [`design.md`](../port/design.md)).
- **Read buffer.** It is the region CSCRATCH, and the port fills it from its start.
- **Adapters.** The halves of the decoders for CGA and Tandy are left out (D018).
- **Cache.** `g_resource_should_cache` turns it on. Without memory above the read buffer the port
  runs without a cache (`gap d56f`). [`memory-model.md`](../port/memory-model.md) says where the
  cache is and which programs have none.
- **Credits.** The original loads them, resource 3, once into memory of its own (`0105..0147`). The
  port loads them in every round of the title, from the cache.

### Tests and evidence

`tests/resource_test.c` takes its expected values from `system.inc`: the packing, the byte order of
type 1, the place of an expanded sprite, the two catalogues, and the length of a map.

The catalogues and the routines were checked against the reconstructed assembly and the original
image. Unpacked pictures have not been compared with memory captured from the running original.
Earlier hashes of whole pictures were removed: they came from the port itself and had changed with
its fixes.
