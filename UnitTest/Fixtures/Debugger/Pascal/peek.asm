; FUNCTION PEEK (ADDRESS : INTEGER) : INTEGER;
; PROCEDURE POKE (ADDRESS, DATA : INTEGER);

RETURN  .EQU 0
POINTER .EQU 2

        .MACRO POP
        PLA
        STA %1
        PLA
        STA %1+1
        .ENDM

        .MACRO PUSH
        LDA %1+1
        PHA
        LDA %1
        PHA
        .ENDM

        .FUNC PEEK,1
        POP RETURN
        PLA
        PLA
        PLA
        PLA
        POP POINTER
        LDA #0
        PHA
        LDY #0
        LDA @POINTER,Y
        PHA
        PUSH RETURN
        RTS

        .PROC POKE,2
        POP RETURN
        PLA
        TAX
        PLA
        POP POINTER
        TXA
        LDY #0
        STA @POINTER,Y
        PUSH RETURN
        RTS

        .END
