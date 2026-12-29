.286

; The DOS version (src/i_dos.h). Assembled twice, with near calls for the game
; (RETAL_SMALL_CODE) and with far ones for the tests.

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT

; uint16_t mw_dos_get_version(void)
; Out: AL = major version, AH = minor version (3 and 30 for DOS 3.30)
; Keeps all other registers.
PUBLIC mw_dos_get_version_
IFDEF RETAL_SMALL_CODE
mw_dos_get_version_ PROC NEAR
ELSE
mw_dos_get_version_ PROC FAR
ENDIF
        push    bx
        push    cx
        mov     ah, 30h
        int     21h
        pop     cx
        pop     bx
        ret
mw_dos_get_version_ ENDP

_TEXT ENDS
END
