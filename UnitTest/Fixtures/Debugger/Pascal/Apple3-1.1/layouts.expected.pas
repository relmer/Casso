PROGRAM LAYOUTS;
TYPE
  REC1 = PACKED RECORD
           R1F0A : 0..7;
           R1F0I : 0..3;
           R1F1 : INTEGER
         END;
  REC2 = PACKED RECORD
           R2F0A : 0..255;
           R2F0I : 0..15;
           R2F0M : BOOLEAN;
           R2F0N : 0..7
         END;
  STR5 = STRING[5];
  SET1 = SET OF 0..7;
  REC3 = PACKED RECORD
           R3F0A : 0..31;
           R3F0F : 0..7;
           R3F0I : SET1
         END;
  ARR1 = PACKED ARRAY[0..2] OF 0..7;
  REC4 = PACKED RECORD
           R4F0A : 0..7;
           R4F0D : 0..3;
           R4F0F : 0..2047
         END;
  REC5 = PACKED RECORD
           R5F0A : 0..7;
           R5F0D : 0..7;
           R5F0G : 0..7;
           R5F0J : 0..127
         END;
  REC6 = PACKED RECORD
           R6F0A : 0..7;
           R6F0D : BOOLEAN;
           R6F0E : 0..4095
         END;
  REC7 = PACKED RECORD
           R7F0A : 0..7;
           R7F0D : 0..8191
         END;
  REC8 = PACKED RECORD
           R8F0A : 0..7;
           R8F0D : BOOLEAN;
           R8F0E : 0..7;
           R8F0H : CHAR;
           R8F0P : 0..1
         END;
  ARR2 = ARRAY[1..2] OF INTEGER;
  ARR3 = ARRAY[1..2] OF STR5;
  REC9 = RECORD
           R9F0 : INTEGER;
           R9F1 : INTEGER;
           R9F2 : ARR3
         END;
  ARR4 = ARRAY[0..2] OF REC9;
  ARR5 = PACKED ARRAY[1..12] OF 0..7;
  ARR6 = ARRAY[0..3] OF 0..4095;
  SET2 = SET OF 0..4;
  ARR7 = PACKED ARRAY[0..6] OF SET2;
  ARR8 = PACKED ARRAY[0..19] OF BOOLEAN;
  ARR9 = ARRAY[1..3] OF ARR8;
  REC10 = PACKED RECORD
            R10F0A : 0..7;
            R10F0D : 0..3;
            R10F0F : 0..2047
          END;
  ARR10 = ARRAY[0..2] OF REC10;
  SET3 = SET OF 0..111;
  LONG8 = INTEGER[8];
  ARR11 = ARRAY[0..19] OF REAL;
  ARR12 = ARRAY[1..8] OF INTEGER;
  SET4 = SET OF 0..255;
  REC11 = PACKED RECORD
            R11F0A : 0..4095;
            R11F0M : 0..3;
            R11F0O : BOOLEAN;
            R11F0P : 0..1
          END;
  REC12 = PACKED RECORD
            R12F0A : 0..7;
            R12F0I : 0..3;
            R12F1 : REC11
          END;
  REC13 = PACKED RECORD
            R13F0A : 0..32767;
            R13F0P : BOOLEAN
          END;
  PTR1 = ^INTEGER;
  REC14 = PACKED RECORD
            R14F0A : SET1;
            R14F0I : 65..90;
            R14F1 : PTR1
          END;
  REC15 = PACKED RECORD
            R15F0A : BOOLEAN;
            R15F0B : 0..32767
          END;
  REC16 = PACKED RECORD
            R16F0A : 65..90;
            R16F0H : 65..90;
            R16F0O : BOOLEAN;
            R16F0P : 0..1
          END;
  REC17 = PACKED RECORD
            R17F0A : 0..127;
            R17F0H : BOOLEAN;
            R17F0I : CHAR
          END;
  ARR13 = PACKED ARRAY[1..4] OF 65..90;
  ARR14 = PACKED ARRAY[1..4] OF 0..127;
  ARR15 = PACKED ARRAY[0..4] OF 0..255;
  ARR16 = ARRAY[65..69] OF INTEGER;
  ARR17 = ARRAY[BOOLEAN] OF INTEGER;
  SET5 = SET OF 0..15;
VAR G3 : INTEGER;
    G4 : INTEGER;
    G5 : INTEGER;
    G6 : REC1;
    G8 : REC2;
    G9 : REAL;
    G11 : INTEGER;
    G12 : -3..3;
    G13 : 0..3;
    G14 : STR5;
    G17 : 0..4095;
    G18 : REC3;
    G19 : ARR1;
    G20 : REC4;
    G21 : REC5;
    G22 : REC6;
    G23 : INTEGER;
    G24 : REC7;
    G25 : REC8;
    G26 : ARR2;
    G28 : INTEGER;
    G29 : INTEGER;
    G30 : INTEGER;
    G31 : ARR4;
    G55 : ARR5;
    G58 : ARR6;
    G62 : ARR7;
    G65 : ARR9;
    G71 : ARR10;
    G74 : SET3;
    G81 : INTEGER[4];
    G83 : INTEGER[4];
    G85 : LONG8;
    G88 : INTEGER[12];
    G92 : INTEGER[36];
    G102 : ARR11;
    G142 : FILE;
    G692 : INTERACTIVE;
    G1243 : FILE OF ARR12;
    G1801 : SET4;
    G1817 : 0..7;
    G1818 : INTEGER;
    G1819 : REAL;
    G1821 : REC12;
    G1823 : INTEGER;
    G1824 : REC13;
    G1825 : REC14;
    G1827 : REC15;
    G1828 : REC16;
    G1829 : REC17;
    G1830 : ARR13;
    G1832 : ARR14;
    G1834 : ARR15;
    G1837 : ARR16;
    G1842 : ARR17;
    G1844 : INTEGER;

FUNCTION FUNC2 (P1 : INTEGER; P2 : INTEGER; P3 : REAL) : REAL;
VAR L7 : REAL;
    L9 : INTEGER;
BEGIN
  L9 := P1 - P2;
  L7 := L9 * P3;
  FUNC2 := L7
END;

PROCEDURE PROC3 (P1 : STR5; P2 : STR5; P3 : REC10; VAR P4 : STR5; VAR P5 :
    STR5; P6 : INTEGER; P7 : REAL; P8 : LONG8; P9 : SET5; P10 : INTEGER; P11
    : REC9; P12 : BOOLEAN; P13 : ARR1);
VAR L33 : INTEGER;
    L34 : INTEGER;
    L35 : STR5;
    L38 : 0..9;
BEGIN
  L34 := 101;
  L33 := 102;
  L35 := 'LOCAL';
  L38 := 7;
  P1[1] := 'X';
  P4 := P2;
  P5 := L35;
  P6 := P6 + 1;
  P3.R10F0D := 2;
  P11.R9F0 := 77;
  P13[1] := 6;
  P8 := P8 + 1;
  IF P12 AND (P10 = 67) AND (2 IN P9) THEN
    G1844 := P6;
  P7 := P7 * 2.0
END;

PROCEDURE PROC4 (P1 : INTEGER);
VAR L2 : INTEGER;
    L3 : INTEGER;

  FUNCTION FUNC5 (P1B : INTEGER) : INTEGER;
  VAR L4B : INTEGER;
  BEGIN
    L4B := P1B + L2;
    FUNC5 := L4B + P1 + G5
  END;

BEGIN
  L3 := 5;
  L2 := 6;
  G1844 := FUNC5 (7)
END;

PROCEDURE PROC6;
BEGIN
  G102[0] := 0.0;
  G102[1] := -1.5;
  G102[2] := 1.0E10;
  G102[3] := 1.25E-05;
  G102[4] := 123456.0;
  G102[5] := 99999.5;
  G102[6] := 100000.0;
  G102[7] := 999999.0;
  G102[8] := 0.1;
  G102[9] := 0.09;
  G102[10] := 3.1415927;
  G102[11] := -2.0E-20;
  G102[12] := 1.0;
  G102[13] := 40.0;
  G102[14] := 1234.5677;
  G102[15] := 1.0E37;
  G102[16] := 0.3333333;
  G102[17] := 9.999996;
  G102[18] := 1000000.0;
  G102[19] := -0.5
END;

PROCEDURE PROC7;
VAR L1 : INTEGER;
BEGIN
  FOR L1 := 0 TO 19 DO
    WRITELN (L1, '=', G102[L1], '.')
END;

PROCEDURE PROC8;
BEGIN
  G6.R1F0A := 5;
  G6.R1F0I := 2;
  G6.R1F1 := -1234;
  G8.R2F0A := 200;
  G8.R2F0I := 9;
  G8.R2F0M := TRUE;
  G9 := 0.5;
  G11 := 72;
  G12 := -2;
  G13 := 1;
  G14 := 'KAY';
  G17 := 4000;
  G18.R3F0A := 21;
  G18.R3F0I := [1, 4];
  G19[0] := 1;
  G19[1] := 2;
  G19[2] := 3;
  G20.R4F0A := 6;
  G20.R4F0D := 1;
  G21.R5F0D := 4;
  G21.R5F0A := 3;
  (*$R-*)
  G21.R5F0G := 3
END;

PROCEDURE PROC9;
VAR L1 : INTEGER;
BEGIN
  (*$R+*)
  G25.R8F0A := 3;
  G25.R8F0D := TRUE;
  G25.R8F0E := 5;
  G25.R8F0H := 'V';
  G22.R6F0A := 1;
  G22.R6F0D := FALSE;
  G23 := 4321;
  G24.R7F0A := 6;
  G28 := 11;
  G30 := 12;
  G29 := 13;
  G31[1].R9F1 := 21;
  G31[1].R9F0 := 22;
  G31[1].R9F2[1] := 'ONE';
  G31[1].R9F2[2] := 'TWO';
  FOR L1 := 1 TO 12 DO
    G55[L1] := L1 MOD 8;
  FOR L1 := 0 TO 3 DO
    G58[L1] := L1 * 1000;
  FOR L1 := 0 TO 6 DO
    G62[L1] := [1];
  G62[4] := [0, 4];
  FOR L1 := 0 TO 19 DO
    BEGIN
      G65[1, L1] := ODD (L1);
      G65[2, L1] := L1 > 9;
      G65[3, L1] := L1 = 17
    END;
  FOR L1 := 0 TO 2 DO
    BEGIN
      G71[L1].R10F0A := L1 + 1;
      G71[L1].R10F0D := L1
    END;
  G74 := [1, 50, 98..100];
  G1801 := [65..67, 90]
END;

PROCEDURE PROC10;
BEGIN
  G1817 := 5;
  G1818 := 2;
  G1819 := 3.5;
  G1821.R12F0A := 4;
  G1821.R12F0I := 3;
  G1821.R12F1.R11F0A := 1;
  G1821.R12F1.R11F0M := 2;
  G1821.R12F1.R11F0O := TRUE;
  G1823 := -7;
  G1824.R13F0A := 12345;
  G1824.R13F0P := TRUE;
  G1825.R14F0A := [4, 6];
  G1825.R14F0I := 81;
  NEW (G1825.R14F1);
  G1825.R14F1^ := 1970;
  G1827.R15F0A := TRUE;
  G1828.R16F0H := 89;
  G1828.R16F0A := 90;
  G1828.R16F0O := TRUE;
  G1829.R17F0A := 99;
  G1829.R17F0H := TRUE;
  G1829.R17F0I := 'F';
  G1830[1] := 67;
  G1830[2] := 65;
  G1830[3] := 80;
  G1830[4] := 83;
  G1832[1] := 77;
  G1832[2] := 78;
  G1834[0] := 200;
  G1834[1] := 201;
  G1834[4] := 204;
  G1837[67] := 303;
  G1842[TRUE] := 84
END;

PROCEDURE PROC11;
BEGIN
  G81 := 7;
  G83 := -1234;
  G85 := 12345;
  G88 := -987654321;
  G92 := 123456789012345678901234567890123456
END;

BEGIN
  G5 := 1;
  G4 := 2;
  G3 := 3;
  G1844 := 99;
  PROC6;
  PROC8;
  PROC9;
  PROC10;
  PROC11;
  G102[4] := FUNC2 (9, 4, 1.5);
  PROC3 ('FIRST', 'NEXT', G71[1], G31[1].R9F2[1], G31[1].R9F2[2], 40, 2.5,
      G85, [0, 2], 67, G31[1], TRUE, G19);
  PROC4 (8);
  PROC7;
  WRITELN ('LAST=', G1844, ' LONG=', G92);
  WRITELN ('LAYOUTS DONE')
END.

