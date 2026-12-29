.286

; Reserves the memory of the regions, where the game keeps its pictures,
; models and objects (src/m_segments.h says what is where). They take no room
; in the program file. DOS provides the memory when it loads the program.
; There is no code here.
;
; The sizes are also in src/m_segments.h and tools/check_dos_arena.py, and some
; of them in src/f_menu.c (kMenuSegment4Capacity, kMenuSegment6Capacity) and
; src/resource.c (RESOURCE_THEATRE_MAP_LENGTH). Change them together.
;
; Every region has to start at offset 0 of its segment, but the linker puts two
; neighbours into one segment if they fit into 64 KiB together. So
; tools/dos_arena.lnk has the regions in an order in which no two neighbours
; fit, and tools/check_dos_arena.py checks that.

SEG2 SEGMENT PARA PUBLIC USE16 'FAR_DATA'
       DB 10000h DUP (?)
SEG2 ENDS

SEG3 SEGMENT PARA PUBLIC USE16 'FAR_DATA'
       DB 10000h DUP (?)
SEG3 ENDS

SEG4 SEGMENT PARA PUBLIC USE16 'FAR_DATA'
       DB 0F780h DUP (?)
SEG4 ENDS

SEG5 SEGMENT PARA PUBLIC USE16 'FAR_DATA'
       DB 02EE0h DUP (?)
SEG5 ENDS

SEG6 SEGMENT PARA PUBLIC USE16 'FAR_DATA'
       DB 09240h DUP (?)
SEG6 ENDS

SEG7 SEGMENT PARA PUBLIC USE16 'FAR_DATA'
       DB 08C80h DUP (?)
SEG7 ENDS

SEG8 SEGMENT PARA PUBLIC USE16 'FAR_DATA'
       DB 01EA0h DUP (?)
SEG8 ENDS

; The packed bytes of a file while it is loaded, and the pilot log while it is
; read. This has to be the last region, because the program's memory is taken
; to end behind it (DosReclaimProcessMemory) and packed bytes are kept there
; (ResourceCacheReset). The original does not declare it and uses the 64 KiB
; above its last region.
CSCRATCH SEGMENT PARA PUBLIC USE16 'FAR_DATA'
         DB 10000h DUP (?)
CSCRATCH ENDS

END
