.286

; Calls to the video BIOS (src/i_video.h). Assembled twice, with near calls for
; the game (RETAL_SMALL_CODE) and with far ones for the tests.

_TEXT SEGMENT BYTE PUBLIC USE16 'CODE'
ASSUME CS:_TEXT

; void mw_bios_set_video_mode(uint8_t mode)
; In:  AL = mode
; Trashes AX.
PUBLIC mw_bios_set_video_mode_
IFDEF RETAL_SMALL_CODE
mw_bios_set_video_mode_ PROC NEAR
ELSE
mw_bios_set_video_mode_ PROC FAR
ENDIF
        push    bx
        push    cx
        push    dx
        xor     ah, ah
        int     10h
        pop     dx
        pop     cx
        pop     bx
        ret
mw_bios_set_video_mode_ ENDP

; uint32_t mw_bios_get_display_combination_code(void)
; Asks a VGA which displays there are.
; Out: AL = 1Ah if there is a VGA
;      DL, DH = the codes of the active display and of the other one (the BL
;      and BH of the BIOS)
; Trashes AH. Keeps all other registers.
PUBLIC mw_bios_get_display_combination_code_
IFDEF RETAL_SMALL_CODE
mw_bios_get_display_combination_code_ PROC NEAR
ELSE
mw_bios_get_display_combination_code_ PROC FAR
ENDIF
        push    bx
        push    cx
        mov     ax, 1a00h
        int     10h
        mov     dx, bx
        pop     cx
        pop     bx
        ret
mw_bios_get_display_combination_code_ ENDP

; uint32_t mw_bios_get_ega_info(void)
; Asks an EGA for its settings.
; Out: AL = 10h if there is no EGA (the BL of the BIOS)
;      DL = the setting of the switches on the card (its CL)
; Trashes AH and DH, which get its BH and CH. Keeps all other registers.
PUBLIC mw_bios_get_ega_info_
IFDEF RETAL_SMALL_CODE
mw_bios_get_ega_info_ PROC NEAR
ELSE
mw_bios_get_ega_info_ PROC FAR
ENDIF
        push    bx
        push    cx
        mov     ah, 12h
        mov     bl, 10h
        int     10h
        mov     ax, bx
        mov     dx, cx
        pop     cx
        pop     bx
        ret
mw_bios_get_ega_info_ ENDP

_TEXT ENDS
END
