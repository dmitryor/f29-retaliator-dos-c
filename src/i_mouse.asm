.286

; What the BIOS calls when the PS/2 mouse has moved or a button has changed
; (InstallPs2Mouse in src/i_irq.c asks for it). It passes the three bytes of
; the packet on to HandlePs2MouseEvent, which is in C.
;
; The BIOS wants all registers back as they were. A C function cannot promise
; that, not even with __saveregs and __loadds, so this is in assembly
; (doc/port/ps2-mouse.md).

_DATA SEGMENT WORD PUBLIC USE16 'DATA'
_DATA ENDS
DGROUP GROUP _DATA

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT

IFDEF RETAL_SMALL_CODE
EXTRN HandlePs2MouseEvent_:NEAR
ELSE
EXTRN HandlePs2MouseEvent_:FAR
ENDIF

; asm: HandlePs2MouseEvent 296c..29b8
; In:  a far call from the BIOS, with four words on the stack: the status, the
;      movement in X, that in Y, and 0. They stay there; the BIOS removes them.
;      DS and SS can be anything, so HandlePs2MouseEvent must not take the
;      address of a local variable.
; Out: keeps all registers. (HandlePs2MouseEvent itself keeps SI, DI and BP.)
PUBLIC Ps2MouseEntry_
Ps2MouseEntry_ PROC FAR
        push    bp
        mov     bp, sp
        push    ax
        push    bx
        push    cx
        push    dx
        push    es
        push    ds
        mov     ax, DGROUP
        mov     ds, ax
        mov     al, byte ptr [bp + 0ch]         ; status
        mov     dl, byte ptr [bp + 0ah]         ; dx
        mov     bl, byte ptr [bp + 8]           ; dy
        call    HandlePs2MouseEvent_
        pop     ds
        pop     es
        pop     dx
        pop     cx
        pop     bx
        pop     ax
        pop     bp
        retf
Ps2MouseEntry_ ENDP

_TEXT ENDS
END
