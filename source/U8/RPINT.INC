; Included by INTERUPT.ASM (replay: W3, contract 3.3). Under retail it assembles nothing.
; Under REPLAY, RPASM.ASM's disableInterrupt, enableInterrupt and sendEoi (interupt.cpp's: a
; mask bit per IRQ, no PIC) take those names: this renames INTERUPT.ASM's own, which stay in
; the image, unused.
	IFDEF	REPLAY
disableInterrupt	EQU	<picDisableInterrupt>
enableInterrupt	EQU	<picEnableInterrupt>
sendEoi		EQU	<picSendEoi>
	ENDIF
