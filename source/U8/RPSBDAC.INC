; Included by SBDAC.ASM (replay: W3, contract 6a). Under retail it assembles nothing.
; Under REPLAY, RPASM.ASM's DAC_update, DAC_Init, DAC_Deinit and DAC_Output (sbdac.cpp's) take
; those names: this renames SBDAC.ASM's own (they stay in the image, unused, except DAC_Output,
; which RPASM.ASM's calls), and makes public, under new names, the data RPASM.ASM shares.
	IFDEF	REPLAY
_DAC_update	EQU	<sbdacOrig_update>
_DAC_Init	EQU	<sbdacOrig_Init>
_DAC_Deinit	EQU	<sbdacOrig_Deinit>
_DAC_Output	EQU	<sbdacOrig_Output>
dmaStarted	EQU	<sbdacDmaStarted>
bufOffset	EQU	<sbdacBufOffset>
bufSelector	EQU	<sbdacBufSelector>
bufSegment	EQU	<sbdacBufSegment>
dmaChannel	EQU	<sbdacDmaChannel>
	PUBLIC	sbdacDmaStarted, sbdacBufOffset, sbdacBufSelector, sbdacBufSegment, sbdacDmaChannel
	ENDIF
