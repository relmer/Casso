(*$G+*)
PROGRAM LOOPS;
LABEL 1;
VAR G3 : INTEGER;
    G4 : INTEGER;
    G5 : INTEGER;
    G6 : INTEGER;
    G7 : BOOLEAN;

PROCEDURE PROC2 (P1 : INTEGER);
VAR L2 : INTEGER;
    L3 : INTEGER;
BEGIN
  L2 := 0;
  FOR L3 := 1 TO P1 DO
    L2 := L2 + L3 * 3 - L3 DIV 2;
  G4 := G4 + L2 MOD 1000
END;

PROCEDURE PROC3 (P1 : INTEGER);
VAR L2 : INTEGER;
    L3 : INTEGER;
BEGIN
  L2 := 0;
  FOR L3 := 1 TO P1 * 8 DO
    L2 := L2 + L3 * 3 - L3 DIV 2;
  G4 := G4 + L2 MOD 1000
END;

PROCEDURE PROC4 (P1 : INTEGER);
BEGIN
  IF P1 < 0 THEN
    EXIT (PROC4);
  CASE P1 OF
    0 : WRITELN ('ZERO');
    1, 2, 3 : WRITELN ('SMALL');
    7 :
      BEGIN
        G3 := G3 + 1;
        WRITELN ('SEVEN')
      END
  END;
  IF (P1 > 3) AND (P1 <> 7) THEN
    WRITELN ('OTHER')
  ELSE
    G3 := G3 + 1
END;

FUNCTION FUNC5 (P1 : INTEGER; P2 : INTEGER) : INTEGER;
VAR L5 : INTEGER;
BEGIN
  L5 := 1;
  WHILE P2 > 0 DO
    BEGIN
      IF ODD (P2) THEN
        L5 := L5 * P1;
      P2 := P2 DIV 2;
      IF P2 > 0 THEN
        P1 := P1 * P1
    END;
  FUNC5 := L5
END;

BEGIN
  G4 := 0;
  G3 := 0;
  G7 := FALSE;
  PROC2 (10);
  PROC3 (10);
  FOR G6 := 8 DOWNTO -1 DO
    PROC4 (G6);
  G6 := 0;
  REPEAT
    G6 := G6 + 1;
    G7 := (G6 >= 10) OR (FUNC5 (2, G6) > 500)
  UNTIL G7;
  FOR G6 := 1 TO 10 DO
    FOR G5 := 1 TO 10 DO
      IF G6 * G5 = 42 THEN
        GOTO 1;
1:
  WRITELN ('I=', G6, ' J=', G5);
  WRITELN ('SUM IS ', G4, ' AND COUNT IS ', G3);
  WRITELN ('LOOPS DONE')
END.

