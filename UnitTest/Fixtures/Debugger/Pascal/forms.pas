(*$S+,L+,G+*)
PROGRAM FORMS;
LABEL 1, 2;
TYPE COLOR = (RED, GREEN, BLUE);
     DIGIT = 0..9;
     LETTER = 'A'..'Z';
     ROW = ARRAY[1..4] OF INTEGER;
     WORD8 = PACKED ARRAY[1..8] OF CHAR;
     TITLE = STRING[20];
     ITEM = RECORD
              ID : INTEGER;
              WHO : TITLE;
              SCORES : ROW;
              CODE : WORD8;
              FLAGS : PACKED ARRAY[0..15] OF BOOLEAN;
              NEXT : ^ITEM
            END;
     LINK = ^ITEM;
VAR I, J, K : INTEGER;
    B : BOOLEAN;
    HUE : COLOR;
    D : DIGIT;
    CH : CHAR;
    LET : LETTER;
    ITEMS : ARRAY[0..2] OF ITEM;
    ONE : ITEM;
    HEAD : LINK;
    LINKS : ARRAY[COLOR] OF LINK;
    COUNTS : ARRAY['A'..'E', 1..3] OF INTEGER;
    ROWS : ARRAY[1..3] OF ROW;
    NAME8 : WORD8;
    X : REAL;

SEGMENT PROCEDURE OVERLAY (WHAT : INTEGER);

  PROCEDURE INSIDE;
  BEGIN
    K := K + WHAT
  END;

BEGIN
  INSIDE;
  INSIDE
END;

PROCEDURE LATER (N : INTEGER); FORWARD;

FUNCTION ISBIG (N : INTEGER) : BOOLEAN; FORWARD;

PROCEDURE EARLY (N : INTEGER);

  PROCEDURE NESTED;
  VAR N2 : INTEGER;

    PROCEDURE DEEPEST;
    BEGIN
      N2 := N2 + N;
      IF N2 > 100 THEN EXIT (EARLY);
      LATER (0)
    END;

  BEGIN
    N2 := N;
    DEEPEST
  END;

BEGIN
  IF N > 0 THEN LATER (N - 1);
  NESTED
END;

PROCEDURE LATER;
BEGIN
  IF ISBIG (N) THEN EARLY (N)
END;

FUNCTION ISBIG;
BEGIN
  ISBIG := N > 3
END;

FUNCTION NEXTLET (C : LETTER) : LETTER;
BEGIN
  IF C = 'Z' THEN NEXTLET := 'A' ELSE NEXTLET := SUCC (C)
END;

FUNCTION FIND (P : LINK; ID : INTEGER) : LINK;
BEGIN
  WHILE P <> NIL DO
    BEGIN
      IF P^.ID = ID THEN
        BEGIN
          FIND := P;
          EXIT (FIND)
        END;
      P := P^.NEXT
    END;
  FIND := NIL
END;

FUNCTION AVERAGE (VAR R : ROW) : REAL;
VAR I, SUM : INTEGER;
BEGIN
  SUM := 0;
  FOR I := 1 TO 4 DO SUM := SUM + R[I];
  AVERAGE := SUM / 4
END;

PROCEDURE FILL (VAR ONE : ITEM; WHO : TITLE; SCORES : ROW; H : COLOR);
VAR I : INTEGER;
BEGIN
  ONE.WHO := WHO;
  ONE.ID := ORD (H);
  ONE.SCORES := SCORES;
  ONE.CODE := 'ABCDEFGH';
  ONE.CODE[3] := '-';
  FOR I := 15 DOWNTO 0 DO ONE.FLAGS[I] := I MOD 3 = 0;
  ONE.NEXT := HEAD;
  IF H IN [RED, BLUE] THEN ONE.SCORES[ORD (H) + 1] := 0;
  WRITELN (ONE.WHO, ' ', ONE.CODE, ' ', ONE.SCORES[2])
END;

PROCEDURE BRANCHES (N : INTEGER);
BEGIN
  IF N = 0 THEN
    I := 1
  ELSE IF N = 1 THEN
    I := 2
  ELSE
    I := 3;
  IF N > 1 THEN
    BEGIN
      IF N > 2 THEN I := 4
    END
  ELSE
    I := 5;
  IF N > 1 THEN
    IF N > 2 THEN I := 6 ELSE I := 7;
  IF N = 3 THEN BEGIN END ELSE I := 8;
  IF N = 4 THEN;
  CASE N OF
    0 : ;
    1 : IF I = 0 THEN J := 1 ELSE J := 2;
    2, 5 : CASE J OF
             1 : K := 1;
             2 : K := 2
           END;
    -1 : BEGIN
           J := 3;
           EXIT (BRANCHES)
         END;
    9 : J := 4
  END;
  CASE CH OF
    'A' : J := 5;
    'C', 'D' : J := 6
  END;
  CASE HUE OF
    RED : J := 7;
    BLUE : J := 8
  END;
  CASE N > 1 OF
    TRUE : J := 9
  END
END;

PROCEDURE REPEATS (N : INTEGER);
LABEL 5;
VAR C : CHAR;
    H : COLOR;
    M : INTEGER;
BEGIN
  REPEAT
    N := N - 1
  UNTIL N <= 0;
  WHILE N < 3 DO
    REPEAT
      N := N + 1;
      WHILE N = 7 DO N := 8
    UNTIL N > 2;
  FOR C := 'A' TO 'E' DO
    FOR M := 1 TO 3 DO
      COUNTS[C, M] := M;
  FOR H := BLUE DOWNTO RED DO
    BEGIN
      LINKS[H] := NIL;
      IF H = GREEN THEN GOTO 5;
      N := N + 1;
    5:
    END;
  FOR I := N TO N + 2 DO J := I;
  WHILE TRUE DO
    BEGIN
      N := N + 1;
      IF N > 20 THEN EXIT (REPEATS)
    END
END;

PROCEDURE WITHS;
VAR N : INTEGER;
BEGIN
  WITH ITEMS[I] DO
    BEGIN
      ID := 5;
      FOR N := 1 TO 4 DO SCORES[N] := N * ID;
      WITH NEXT^ DO
        ID := 6;
      CODE[1] := 'Z'
    END;
  WITH ONE DO
    ID := ID + 1;
  FOR N := 0 TO 2 DO
    WITH ITEMS[N] DO
      IF ID > 0 THEN ID := 0 ELSE ID := 1;
  ITEMS[1] := ONE;
  ITEMS[I].SCORES := ROWS[2];
  ROWS[I + 1, 2] := ITEMS[I].SCORES[I + 2];
  ROWS[3] := ROWS[1]
END;

PROCEDURE RANGES;
BEGIN
  D := 3;
  D := I;
  D := D + 1;
  LET := 'B';
  LET := NEXTLET (LET);
  CH := LET;
  (*$R-*)
  D := I;
  ROWS[I + 1, D] := 4;
  J := ROWS[2, 3];
  CH := NAME8[I + 1];
  (*$R+*)
  B := NAME8 = 'ABCDEFGH';
  B := NAME8 < ONE.CODE;
  NAME8 := ONE.CODE;
  B := ITEMS[0].FLAGS = ONE.FLAGS
END;

BEGIN
  K := 0; I := 0; J := 0; CH := 'C'; HUE := BLUE; HEAD := NIL;
  OVERLAY (4);
  EARLY (5);
  FOR I := 1 TO 3 DO
    FOR J := 1 TO 4 DO
      ROWS[I, J] := I * J;
  FILL (ONE, 'SOMEBODY', ROWS[2], BLUE);
  FILL (ITEMS[0], ONE.WHO, ONE.SCORES, RED);
  FILL (ITEMS[2], 'TWO', ROWS[1], GREEN);
  NEW (HEAD);
  HEAD^ := ONE;
  HEAD^.NEXT := NIL;
  ITEMS[0].NEXT := HEAD;
  ITEMS[1].NEXT := HEAD;
  X := AVERAGE (ITEMS[2].SCORES) + AVERAGE (ROWS[3]);
  WRITELN ('AVERAGE ', X);
  HEAD := FIND (HEAD, 2);
  IF HEAD <> NIL THEN WRITELN (HEAD^.WHO);
  FOR I := -1 TO 9 DO BRANCHES (I);
  REPEATS (3);
  I := 0;
  WITHS;
  I := 1;
  RANGES;
  I := 0;
1:
  I := I + 1;
  IF I = 5 THEN GOTO 2;
  IF I < 10 THEN GOTO 1;
2:
  WRITELN (I, ' ', J, ' ', K, ' ', CH, LET, ' ', ORD (HUE));
  WRITELN ('FORMS DONE');
  IF I > 100 THEN EXIT (PROGRAM);
  IF I > 100 THEN HALT
END.
