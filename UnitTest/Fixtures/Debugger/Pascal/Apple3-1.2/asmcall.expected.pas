PROGRAM ASMCALL;
VAR G3 : INTEGER;
    G4 : INTEGER;

FUNCTION FUNC2 (P1 : INTEGER) : INTEGER;
EXTERNAL;
(*
  0000  68        PLA
  0001  85 00     STA $00
  0003  68        PLA
  0004  85 01     STA $01
  0006  68        PLA
  0007  68        PLA
  0008  68        PLA
  0009  68        PLA
  000A  68        PLA
  000B  85 02     STA $02
  000D  68        PLA
  000E  85 03     STA $03
  0010  A9 00     LDA #$00
  0012  48        PHA
  0013  A0 00     LDY #$00
  0015  B1 02     LDA ($02),Y
  0017  48        PHA
  0018  A5 01     LDA $01
  001A  48        PHA
  001B  A5 00     LDA $00
  001D  48        PHA
  001E  60        RTS
  001F  00        BRK
  0020  00        BRK
  0021  00        BRK
  0022  00        BRK
  0023  00        BRK
  0024  00        BRK
  0025  00        BRK
  0026  00        BRK
  0027  00        BRK
*)

PROCEDURE PROC3 (P1 : INTEGER; P2 : INTEGER);
EXTERNAL;
(*
  0000  68        PLA
  0001  85 00     STA $00
  0003  68        PLA
  0004  85 01     STA $01
  0006  68        PLA
  0007  AA        TAX
  0008  68        PLA
  0009  68        PLA
  000A  85 02     STA $02
  000C  68        PLA
  000D  85 03     STA $03
  000F  8A        TXA
  0010  A0 00     LDY #$00
  0012  91 02     STA ($02),Y
  0014  A5 01     LDA $01
  0016  48        PHA
  0017  A5 00     LDA $00
  0019  48        PHA
  001A  60        RTS
  001B  00        BRK
  001C  00        BRK
  001D  00        BRK
  001E  00        BRK
  001F  00        BRK
  0020  00        BRK
  0021  00        BRK
  0022  00        BRK
  0023  00        BRK
*)

BEGIN
  G3 := 0;
  PROC3 (768, 65);
  G4 := FUNC2 (768);
  WHILE G4 < 70 DO
    BEGIN
      G4 := G4 + 1;
      PROC3 (768, G4);
      G3 := G3 + 1
    END;
  WRITELN ('PEEK ', FUNC2 (768), ' COUNT ', G3);
  WRITELN ('ASMCALL DONE')
END.

