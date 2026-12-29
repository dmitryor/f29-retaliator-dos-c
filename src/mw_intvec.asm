.286

; Reads and sets interrupt vectors (src/i_irq.h). Assembled twice, with near
; calls for the game (RETAL_SMALL_CODE) and with far ones for the tests.

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT

; MwInterruptHandler mw_dos_getvect(unsigned vector)
; In:  AL = vector
; Out: DX:AX = its handler
; Trashes ES. Must keep BX, CX, SI and DI, because the compiler has values in
; them across the call.
PUBLIC mw_dos_getvect_
IFDEF RETAL_SMALL_CODE
mw_dos_getvect_ PROC NEAR
ELSE
mw_dos_getvect_ PROC FAR
ENDIF
        push    bx
        push    cx
        push    si
        push    di
        mov     ah, 35h
        int     21h
        mov     ax, bx
        mov     dx, es
        pop     di
        pop     si
        pop     cx
        pop     bx
        ret
mw_dos_getvect_ ENDP

; void mw_dos_setvect(unsigned vector, MwInterruptHandler handler)
; In:  AL = vector, CX:BX = handler
; Trashes AH. Keeps all other registers.
PUBLIC mw_dos_setvect_
IFDEF RETAL_SMALL_CODE
mw_dos_setvect_ PROC NEAR
ELSE
mw_dos_setvect_ PROC FAR
ENDIF
        push    dx
        mov     dx, bx
        push    ds
        mov     ds, cx
        mov     ah, 25h
        int     21h
        pop     ds
        pop     dx
        ret
mw_dos_setvect_ ENDP

_TEXT ENDS
END
