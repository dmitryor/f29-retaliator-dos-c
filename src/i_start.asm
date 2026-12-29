.286

; Where the game starts. DOS jumps to RetalDosEntry, which sets up memory for
; the C code, calls main() and ends the program with what main returns.
;
; This replaces the startup code of the Open Watcom library, which would bring
; much that the game does not need. So there is no argc and argv, no stdio and
; no heap, and nothing runs before main. The tests and the profile images still
; use the library's startup code.
;
; tools/dos_entry.lnk names RetalDosEntry as the start. The END line at the
; bottom is not enough for that, because the library has a start of its own.

; The segments that the compiler puts data into. They are declared here, with
; nothing in them, to be collected into DGROUP below.

; Constants.
CONST SEGMENT WORD PUBLIC USE16 'DATA'
CONST ENDS
CONST2 SEGMENT WORD PUBLIC USE16 'DATA'
CONST2 ENDS

; Variables with a value from the start.
_DATA SEGMENT WORD PUBLIC USE16 'DATA'
_DATA ENDS

; Variables that start as 0. They are not in the program file, so
; RetalDosEntry clears them: from _edata, which the linker puts at their
; start, up to _end.
_BSS SEGMENT WORD PUBLIC USE16 'BSS'
PUBLIC _DosPspSegment
_DosPspSegment DW ?                     ; the PSP, for i_dos.c
_BSS ENDS

; The stack, 2 KiB. Nothing checks for an overflow in the game; it would run
; into the variables below it.
STACK_SIZE EQU 0800h
STACK SEGMENT PARA STACK USE16 'STACK'
        DB STACK_SIZE DUP (?)
StackTop LABEL BYTE
STACK ENDS

; All of these are one segment, so that DS and SS can be the same, as C
; expects.
DGROUP GROUP CONST, CONST2, _DATA, _BSS, STACK

EXTRN main_:NEAR
EXTRN _edata:BYTE
EXTRN _end:BYTE

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT, DS:DGROUP, ES:DGROUP, SS:DGROUP

; In:  DS = ES = the PSP, as DOS starts a program
; Out: does not return. The low byte of what main returns is the exit code.
PUBLIC RetalDosEntry
RetalDosEntry PROC NEAR
        mov     bx, ds                          ; the PSP

        ; An interrupt between the two loads of SS and SP would use a stack
        ; that is nowhere. C code needs the direction flag clear.
        mov     ax, DGROUP
        cli
        mov     ds, ax
        mov     es, ax
        mov     ss, ax
        mov     sp, OFFSET DGROUP:StackTop
        sti
        cld

        ; Clear the variables that start as 0.
        mov     di, OFFSET DGROUP:_edata
        mov     cx, OFFSET DGROUP:_end
        sub     cx, di
        xor     al, al
        rep     stosb

        ; Not earlier, because this is one of them.
        mov     _DosPspSegment, bx

        call    main_                           ; AL = exit code
        mov     ah, 4ch
        int     21h
RetalDosEntry ENDP

_TEXT ENDS
END RetalDosEntry
