.286

; Ends the program (src/i_dos.h). Assembled twice, with near calls
; for the game (RETAL_SMALL_CODE) and with far ones for the tests.

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT

; void mw_exit(uint8_t code)
; Ends the program. Does not return.
; In:  AL = exit code
PUBLIC mw_exit_
IFDEF RETAL_SMALL_CODE
mw_exit_ PROC NEAR
ELSE
mw_exit_ PROC FAR
ENDIF
        mov     ah, 4ch
        int     21h
mw_exit_ ENDP

_TEXT ENDS
END
