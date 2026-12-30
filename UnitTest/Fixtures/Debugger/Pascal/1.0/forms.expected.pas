(*$G+*)
PROGRAM FORMS;
LABEL 1;
TYPE
  RNG1 = 'A'..'Z';
  STR20 = STRING[20];
  ARR1 = ARRAY[1..4] OF INTEGER;
  ARR2 = PACKED ARRAY[1..8] OF CHAR;
  ARR3 = PACKED ARRAY[0..15] OF BOOLEAN;
  PTR1 = ^REC1;
  REC1 = RECORD
           R1F0 : INTEGER;
           R1F1 : STR20;
           R1F12 : ARR1;
           R1F16 : ARR2;
           R1F20 : ARR3;
           R1F21 : PTR1
         END;
  ARR4 = ARRAY[0..2] OF REC1;
  PTR2 = ^INTEGER;
  ARR5 = ARRAY[0..2] OF PTR2;
  ARR6 = ARRAY[1..3] OF INTEGER;
  ARR7 = ARRAY[65..69] OF ARR6;
  ARR8 = ARRAY[1..3] OF ARR1;
VAR G3 : INTEGER;
    G4 : INTEGER;
    G5 : INTEGER;
    G6 : BOOLEAN;
    G7 : INTEGER;
    G8 : 0..9;
    G9 : CHAR;
    G10 : RNG1;
    G11 : ARR4;
    G77 : REC1;
    G99 : PTR1;
    G100 : ARR5;
    G103 : ARR7;
    G118 : ARR8;
    G130 : ARR2;
    G134 : REAL;

SEGMENT PROCEDURE OVERLAY (P1 : INTEGER);

  PROCEDURE S7P2;
  BEGIN
    G3 := G3 + P1
  END;

BEGIN
  S7P2;
  S7P2
END;

PROCEDURE PROC2 (P1 : INTEGER); FORWARD;

FUNCTION FUNC3 (P1 : INTEGER) : BOOLEAN; FORWARD;

PROCEDURE PROC4 (P1 : INTEGER);

  PROCEDURE PROC5;
  VAR L1B : INTEGER;

    PROCEDURE PROC6;
    BEGIN
      L1B := L1B + P1;
      IF L1B > 100 THEN
        EXIT (PROC4);
      PROC2 (0)
    END;

  BEGIN
    L1B := P1;
    PROC6
  END;

BEGIN
  IF P1 > 0 THEN
    PROC2 (P1 - 1);
  PROC5
END;

PROCEDURE PROC2;
BEGIN
  IF FUNC3 (P1) THEN
    PROC4 (P1)
END;

FUNCTION FUNC3;
BEGIN
  FUNC3 := P1 > 3
END;

FUNCTION FUNC7 (P1 : RNG1) : RNG1;
BEGIN
  IF P1 = 'Z' THEN
    FUNC7 := 'A'
  ELSE
    FUNC7 := CHR (ORD (P1) + 1)
END;

FUNCTION FUNC8 (P1 : PTR1; P2 : INTEGER) : PTR1;
BEGIN
  WHILE P1 <> NIL DO
    BEGIN
      IF P1^.R1F0 = P2 THEN
        BEGIN
          FUNC8 := P1;
          EXIT (FUNC8)
        END;
      P1 := P1^.R1F21
    END;
  FUNC8 := NIL
END;

FUNCTION FUNC9 (VAR P1 : ARR1) : REAL;
VAR L4 : INTEGER;
    L5 : INTEGER;
BEGIN
  L4 := 0;
  FOR L5 := 1 TO 4 DO
    L4 := L4 + P1[L5];
  FUNC9 := L4 / 4
END;

PROCEDURE PROC10 (VAR P1 : REC1; P2 : STR20; P3 : ARR1; P4 : INTEGER);
VAR L20 : INTEGER;
BEGIN
  P1.R1F1 := P2;
  P1.R1F0 := P4;
  P1.R1F12 := P3;
  P1.R1F16 := 'ABCDEFGH';
  P1.R1F16[3] := '-';
  FOR L20 := 15 DOWNTO 0 DO
    P1.R1F20[L20] := L20 MOD 3 = 0;
  P1.R1F21 := G99;
  IF P4 IN [0, 2] THEN
    P1.R1F12[P4 + 1] := 0;
  WRITELN (P1.R1F1, ' ', P1.R1F16, ' ', P1.R1F12[2])
END;

PROCEDURE PROC11 (P1 : INTEGER);
BEGIN
  IF P1 = 0 THEN
    G5 := 1
  ELSE IF P1 = 1 THEN
    G5 := 2
  ELSE
    G5 := 3;
  IF P1 > 1 THEN
    BEGIN
      IF P1 > 2 THEN
        G5 := 4
    END
  ELSE
    G5 := 5;
  IF P1 > 1 THEN
    IF P1 > 2 THEN
      G5 := 6
    ELSE
      G5 := 7;
  IF P1 = 3 THEN
  ELSE
    G5 := 8;
  IF P1 = 4 THEN;
  CASE P1 OF
    0 :;
    1 :
      IF G5 = 0 THEN
        G4 := 1
      ELSE
        G4 := 2;
    2, 5 :
      CASE G4 OF
        1 : G3 := 1;
        2 : G3 := 2
      END;
    -1 :
      BEGIN
        G4 := 3;
        EXIT (PROC11)
      END;
    9 : G4 := 4
  END;
  CASE G9 OF
    'A' : G4 := 5;
    'C', 'D' : G4 := 6
  END;
  CASE G7 OF
    0 : G4 := 7;
    2 : G4 := 8
  END;
  CASE ORD (P1 > 1) OF
    1 : G4 := 9
  END
END;

PROCEDURE PROC12 (P1 : INTEGER);
VAR L2 : INTEGER;
    L3 : INTEGER;
    L4 : INTEGER;
BEGIN
  REPEAT
    P1 := P1 - 1
  UNTIL P1 <= 0;
  WHILE P1 < 3 DO
    REPEAT
      P1 := P1 + 1;
      WHILE P1 = 7 DO
        P1 := 8
    UNTIL P1 > 2;
  FOR L2 := 65 TO 69 DO
    FOR L4 := 1 TO 3 DO
      G103[L2, L4] := L4;
  FOR L3 := 2 DOWNTO 0 DO
    BEGIN
      G100[L3] := NIL;
      IF L3 = 1 THEN
      ELSE
        P1 := P1 + 1
    END;
  FOR G5 := P1 TO P1 + 2 DO
    G4 := G5;
  WHILE TRUE DO
    BEGIN
      P1 := P1 + 1;
      IF P1 > 20 THEN
        EXIT (PROC12)
    END
END;

PROCEDURE PROC13;
VAR L1 : INTEGER;
BEGIN
  WITH G11[G5] DO
    BEGIN
      R1F0 := 5;
      FOR L1 := 1 TO 4 DO
        R1F12[L1] := L1 * R1F0;
      WITH R1F21^ DO
        R1F0 := 6;
      R1F16[1] := 'Z'
    END;
  G77.R1F0 := G77.R1F0 + 1;
  FOR L1 := 0 TO 2 DO
    WITH G11[L1] DO
      IF R1F0 > 0 THEN
        R1F0 := 0
      ELSE
        R1F0 := 1;
  G11[1] := G77;
  G11[G5].R1F12 := G118[2];
  G118[G5 + 1, 2] := G11[G5].R1F12[G5 + 2];
  G118[3] := G118[1]
END;

PROCEDURE PROC14;
BEGIN
  G8 := 3;
  G8 := G5;
  G8 := G8 + 1;
  G10 := 'B';
  G10 := FUNC7 (G10);
  G9 := G10;
  (*$R-*)
  G8 := G5;
  G118[G5 + 1, G8] := 4;
  G4 := G118[2, 3];
  G9 := G130[G5 + 1];
  G6 := G130 = 'ABCDEFGH';
  G6 := G130 < G77.R1F16;
  G130 := G77.R1F16;
  (*$R+*)
  G6 := G11[0].R1F20 = G77.R1F20
END;

BEGIN
  G3 := 0;
  G5 := 0;
  G4 := 0;
  G9 := 'C';
  G7 := 2;
  G99 := NIL;
  OVERLAY (4);
  PROC4 (5);
  FOR G5 := 1 TO 3 DO
    FOR G4 := 1 TO 4 DO
      G118[G5, G4] := G5 * G4;
  PROC10 (G77, 'SOMEBODY', G118[2], 2);
  PROC10 (G11[0], G77.R1F1, G77.R1F12, 0);
  PROC10 (G11[2], 'TWO', G118[1], 1);
  NEW (G99);
  G99^ := G77;
  G99^.R1F21 := NIL;
  G11[0].R1F21 := G99;
  G11[1].R1F21 := G99;
  G134 := FUNC9 (G11[2].R1F12) + FUNC9 (G118[3]);
  WRITELN ('AVERAGE ', G134);
  G99 := FUNC8 (G99, 2);
  IF G99 <> NIL THEN
    WRITELN (G99^.R1F1);
  FOR G5 := -1 TO 9 DO
    PROC11 (G5);
  PROC12 (3);
  G5 := 0;
  PROC13;
  G5 := 1;
  PROC14;
  G5 := 0;
1:
  G5 := G5 + 1;
  IF G5 = 5 THEN
  ELSE IF G5 < 10 THEN
    GOTO 1;
  WRITELN (G5, ' ', G4, ' ', G3, ' ', G9, G10, ' ', G7);
  WRITELN ('FORMS DONE');
  IF G5 > 100 THEN
    EXIT (PROGRAM);
  IF G5 > 100 THEN
    HALT
END.

