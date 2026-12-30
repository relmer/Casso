PROGRAM TYPES;
CONST NEG5 = -5;
TYPE
  SET1 = SET OF 0..15;
  SET2 = SET OF 0..255;
  ARR1 = ARRAY[1..5] OF INTEGER;
  ARR2 = ARRAY[1..4] OF INTEGER;
  ARR3 = ARRAY[0..2] OF ARR2;
  ARR4 = PACKED ARRAY[0..7] OF CHAR;
  ARR5 = PACKED ARRAY[0..15] OF BOOLEAN;
  REC1 = PACKED RECORD
           R1F0A : 0..12;
           R1F0E : 0..31;
           R1F0J : 0..100
         END;
  PTR1 = ^REC2;
  REC2 = RECORD
           R2F0 : INTEGER;
           R2F1 : PTR1
         END;
VAR G3 : INTEGER;
    G4 : INTEGER[12];
    G8 : REAL;
    G10 : BOOLEAN;
    G11 : INTEGER;
    G12 : STRING[12];
    G19 : INTEGER;
    G20 : 0..15;
    G21 : SET1;
    G22 : SET2;
    G38 : ARR1;
    G43 : ARR3;
    G55 : ARR4;
    G59 : ARR5;
    G60 : STRING[12];
    G67 : INTEGER;
    G68 : INTEGER;
    G69 : INTEGER;
    G70 : REC1;
    G71 : PTR1;
    G72 : FILE OF INTEGER;
    G373 : TEXT;

PROCEDURE PROC2 (VAR P1 : INTEGER; VAR P2 : INTEGER);
VAR L3 : INTEGER;
BEGIN
  L3 := P1;
  P1 := P2;
  P2 := L3
END;

FUNCTION FUNC3 (P1 : INTEGER) : INTEGER;
BEGIN
  IF P1 <= 1 THEN
    FUNC3 := 1
  ELSE
    FUNC3 := P1 * FUNC3 (P1 - 1)
END;

PROCEDURE PROC4 (P1 : INTEGER);
VAR L2 : INTEGER;
    L3 : STRING[12];

  PROCEDURE PROC5 (P1B : INTEGER);
  VAR L2B : INTEGER;
  BEGIN
    L2B := L2 + P1B;
    L2 := L2B * 2;
    G3 := G3 + L2B;
    IF P1B > 0 THEN
      PROC5 (P1B - 1)
  END;

BEGIN
  L2 := P1;
  L3 := 'OUTER';
  PROC5 (2);
  WRITELN (L3, ' ', L2)
END;

PROCEDURE PROC6 (P1 : INTEGER);
VAR L2 : INTEGER;
    L3 : PTR1;
BEGIN
  G71 := NIL;
  FOR L2 := 1 TO P1 DO
    BEGIN
      NEW (L3);
      L3^.R2F0 := L2 * L2;
      L3^.R2F1 := G71;
      G71 := L3
    END
END;

PROCEDURE PROC7;
VAR L1 : PTR1;
BEGIN
  L1 := G71;
  WHILE L1 <> NIL DO
    WITH L1^ DO
      BEGIN
        WRITE (R2F0, ' ');
        L1 := R2F1
      END;
  WRITELN
END;

PROCEDURE PROC8;
VAR L1 : INTEGER;
    L2 : INTEGER;
BEGIN
  FOR L2 := 1 TO 5 DO
    G38[L2] := L2 * 10;
  FOR L2 := 0 TO 2 DO
    FOR L1 := 1 TO 4 DO
      G43[L2, L1] := L2 * 10 + L1;
  G55 := 'PASCAL  ';
  G55[7] := '!';
  FOR L2 := 0 TO 15 DO
    G59[L2] := ODD (L2)
END;

BEGIN
  G3 := NEG5;
  G4 := 123456789012;
  G4 := G4 + 1;
  G8 := 3.25;
  G8 := G8 * 2.0 + G3;
  G10 := TRUE;
  G11 := 81;
  G12 := 'CASSO';
  G12 := CONCAT (G12, ' ', 'II');
  G19 := 2;
  G20 := 9;
  G21 := [0, 2];
  IF G19 IN G21 THEN
    G21 := G21 + [3];
  G22 := [48..57];
  G10 := G11 IN G22;
  PROC8;
  G60 := 'BOX';
  G67 := 1;
  G69 := 30;
  G68 := 40;
  G70.R1F0A := 12;
  G70.R1F0E := 30;
  G70.R1F0J := 82;
  PROC2 (G38[1], G38[5]);
  G3 := G3 + FUNC3 (5);
  PROC4 (3);
  PROC6 (4);
  PROC7;
  REWRITE (G373, 'CONSOLE:');
  WRITELN (G373, G12, ' ', G8);
  CLOSE (G373);
  WRITELN (G3, ' ', G4, ' ', G19, ' ', G20);
  WRITELN (G70.R1F0A, '/', G70.R1F0E, '/', G70.R1F0J);
  WRITELN (G60, ' ', G69 * G68);
  WRITELN ('TYPES DONE')
END.

