(*$S+,L+*)
PROGRAM LAYOUTS;
TYPE BITS3 = 0..7;
     WIDE = 0..4095;
     DAYS = (MON, TUE, WED, THU, FRI);
     DAYSET = SET OF DAYS;
     TITLE = STRING[5];
     LONG = INTEGER[8];
     ROW = PACKED ARRAY[0..2] OF BITS3;
     PAIR = RECORD
              LEFT, RIGHT : INTEGER;
              NAMES : ARRAY[1..2] OF TITLE
            END;
     SHORTREC = PACKED RECORD
                  A : 0..7;
                  B : 0..3
                END;
     MIXED = PACKED RECORD
               A : 0..7;
               B : 0..3;
               C : INTEGER;
               D : 0..255;
               E : 0..15;
               F : BOOLEAN;
               G : REAL;
               H : CHAR;
               I : -3..3;
               J : 0..3;
               K : TITLE;
               L : 0..4095;
               M : 0..31;
               N : DAYSET;
               O : ROW;
               P : SHORTREC;
               Q, R : BITS3;
               S : DAYS
             END;
     VARIANT = PACKED RECORD
                 A : 0..7;
                 CASE TAG : BOOLEAN OF
                   TRUE : (B : 0..7; C : CHAR);
                   FALSE : (D : INTEGER; E : BITS3)
               END;
     UNTAGGED = RECORD
                  A : INTEGER;
                  CASE DAYS OF
                    MON, TUE : (B, C : INTEGER);
                    WED : (D : REAL);
                    THU, FRI : ()
                END;
     WIDETAG = PACKED RECORD
                 A : 0..7;
                 CASE T : INTEGER OF
                   1 : (B : 0..3);
                   2 : (C : REAL)
               END;
     LATETAG = PACKED RECORD
                 A : 0..7;
                 B : 0..3;
                 CASE T : WIDE OF
                   1 : (C : 0..3; D : BOOLEAN; E : INTEGER)
               END;
     EDGES = PACKED RECORD
               A : 0..32767;
               B : BOOLEAN;
               C : SET OF 3..7;
               D : 'A'..'Z';
               E : ^INTEGER;
               F : BOOLEAN
             END;
VAR ONE, TWO, THREE : INTEGER;
    MIX : MIXED;
    VAR1, VAR2 : VARIANT;
    BARE : UNTAGGED;
    PAIRS : ARRAY[MON..WED] OF PAIR;
    PACK3 : PACKED ARRAY[1..12] OF BITS3;
    PACK12 : PACKED ARRAY[0..3] OF 0..4095;
    PACKSET : PACKED ARRAY[0..6] OF DAYSET;
    PACKGRID : PACKED ARRAY[1..3, 0..19] OF BOOLEAN;
    PACKREC : PACKED ARRAY[0..2] OF SHORTREC;
    WIDESET : SET OF 0..100;
    LONG1 : INTEGER[1];
    LONG4 : INTEGER[4];
    LONG5 : INTEGER[5];
    LONG9 : INTEGER[9];
    LONG36 : INTEGER[36];
    REALS : ARRAY[0..19] OF REAL;
    RAW : FILE;
    KEYS : INTERACTIVE;
    PEOPLE : FILE OF PAIR;
    CHARS : SET OF CHAR;
    TAG1 : WIDETAG;
    TAG2 : LATETAG;
    EDGE : EDGES;
    CODES : PACKED RECORD
              A, B : 'A'..'Z';
              C : BOOLEAN;
              D : 0..127;
              E : BOOLEAN;
              F : CHAR
            END;
    CAPITALS : PACKED ARRAY[1..4] OF 'A'..'Z';
    SEVENS : PACKED ARRAY[1..4] OF 0..127;
    BYTES : PACKED ARRAY[0..4] OF 0..255;
    BYCHAR : ARRAY['A'..'E'] OF INTEGER;
    BYFLAG : ARRAY[BOOLEAN] OF CHAR;
    LAST : INTEGER;

FUNCTION SCALED (FIRST, SECOND : INTEGER; BY : REAL) : REAL;
VAR WORK : REAL;
    MORE : INTEGER;
BEGIN
  MORE := FIRST - SECOND;
  WORK := MORE * BY;
  SCALED := WORK
END;

PROCEDURE COPIES (S1, S2 : TITLE; M : SHORTREC; VAR V1, V2 : TITLE;
                  N : INTEGER; X : REAL; L : LONG; D : DAYSET;
                  C : CHAR; P : PAIR; B : BOOLEAN; W : ROW);
VAR K1, K2 : INTEGER;
    T : TITLE;
    H : 0..9;
BEGIN
  K1 := 101;
  K2 := 102;
  T := 'LOCAL';
  H := 7;
  S1[1] := 'X';
  V1 := S2;
  V2 := T;
  N := N + 1;
  M.B := 2;
  P.RIGHT := 77;
  W[1] := 6;
  L := L + 1;
  IF B AND (C = 'C') AND (WED IN D) THEN
    LAST := N;
  X := X * 2.0
END;

PROCEDURE NESTED (OUTERARG : INTEGER);
VAR A, B : INTEGER;

  FUNCTION DEEPER (INNERARG : INTEGER) : INTEGER;
  VAR A : INTEGER;
  BEGIN
    A := INNERARG + B;
    DEEPER := A + OUTERARG + ONE
  END;

BEGIN
  A := 5;
  B := 6;
  LAST := DEEPER (7)
END;

PROCEDURE FILLREALS;
BEGIN
  REALS[0] := 0.0;
  REALS[1] := -1.5;
  REALS[2] := 1.0E10;
  REALS[3] := 1.25E-5;
  REALS[4] := 123456.0;
  REALS[5] := 99999.5;
  REALS[6] := 100000.0;
  REALS[7] := 999999.0;
  REALS[8] := 0.1;
  REALS[9] := 0.09;
  REALS[10] := 3.14159265;
  REALS[11] := -2.0E-20;
  REALS[12] := 1.0;
  REALS[13] := 40.0;
  REALS[14] := 1234.5678;
  REALS[15] := 1.0E37;
  REALS[16] := 0.333333333;
  REALS[17] := 9.999996;
  REALS[18] := 1000000.0;
  REALS[19] := -0.5
END;

PROCEDURE SHOWREALS;
VAR I : INTEGER;
BEGIN
  FOR I := 0 TO 19 DO WRITELN (I, '=', REALS[I], '.')
END;

PROCEDURE FILLMIX;
BEGIN
  WITH MIX DO
    BEGIN
      A := 5;
      B := 2;
      C := -1234;
      D := 200;
      E := 9;
      F := TRUE;
      G := 0.5;
      H := 'H';
      I := -2;
      J := 1;
      K := 'KAY';
      L := 4000;
      M := 21;
      N := [TUE, FRI];
      O[0] := 1;
      O[1] := 2;
      O[2] := 3;
      P.A := 6;
      P.B := 1;
      Q := 4;
      R := 3;
      S := THU
    END
END;

PROCEDURE FILLREST;
VAR I : INTEGER;
BEGIN
  VAR1.A := 3;
  VAR1.TAG := TRUE;
  VAR1.B := 5;
  VAR1.C := 'V';
  VAR2.A := 1;
  VAR2.TAG := FALSE;
  VAR2.D := 4321;
  VAR2.E := 6;
  BARE.A := 11;
  BARE.B := 12;
  BARE.C := 13;
  PAIRS[TUE].LEFT := 21;
  PAIRS[TUE].RIGHT := 22;
  PAIRS[TUE].NAMES[1] := 'ONE';
  PAIRS[TUE].NAMES[2] := 'TWO';
  FOR I := 1 TO 12 DO PACK3[I] := I MOD 8;
  FOR I := 0 TO 3 DO PACK12[I] := I * 1000;
  FOR I := 0 TO 6 DO PACKSET[I] := [TUE];
  PACKSET[4] := [MON, FRI];
  FOR I := 0 TO 19 DO
    BEGIN
      PACKGRID[1, I] := ODD (I);
      PACKGRID[2, I] := I > 9;
      PACKGRID[3, I] := I = 17
    END;
  FOR I := 0 TO 2 DO
    BEGIN
      PACKREC[I].A := I + 1;
      PACKREC[I].B := I
    END;
  WIDESET := [1, 50, 98..100];
  CHARS := ['A'..'C', 'Z']
END;

PROCEDURE FILLEDGES;
BEGIN
  TAG1.A := 5;
  TAG1.T := 2;
  TAG1.C := 3.5;
  TAG2.A := 4;
  TAG2.B := 3;
  TAG2.T := 1;
  TAG2.C := 2;
  TAG2.D := TRUE;
  TAG2.E := -7;
  EDGE.A := 12345;
  EDGE.B := TRUE;
  EDGE.C := [4, 6];
  EDGE.D := 'Q';
  NEW (EDGE.E);
  EDGE.E^ := 1970;
  EDGE.F := TRUE;
  CODES.A := 'Y';
  CODES.B := 'Z';
  CODES.C := TRUE;
  CODES.D := 99;
  CODES.E := TRUE;
  CODES.F := 'F';
  CAPITALS[1] := 'C';
  CAPITALS[2] := 'A';
  CAPITALS[3] := 'P';
  CAPITALS[4] := 'S';
  SEVENS[1] := 77;
  SEVENS[2] := 78;
  BYTES[0] := 200;
  BYTES[1] := 201;
  BYTES[4] := 204;
  BYCHAR['C'] := 303;
  BYFLAG[TRUE] := 'T'
END;

PROCEDURE FILLLONGS;
BEGIN
  LONG1 := 7;
  LONG4 := -1234;
  LONG5 := 12345;
  LONG9 := -987654321;
  LONG36 := 123456789012345678901234567890123456
END;

BEGIN
  ONE := 1;
  TWO := 2;
  THREE := 3;
  LAST := 99;
  FILLREALS;
  FILLMIX;
  FILLREST;
  FILLEDGES;
  FILLLONGS;
  REALS[4] := SCALED (9, 4, 1.5);
  COPIES ('FIRST', 'NEXT', PACKREC[1], PAIRS[TUE].NAMES[1],
          PAIRS[TUE].NAMES[2], 40, 2.5, LONG5, [MON, WED], 'C',
          PAIRS[TUE], TRUE, MIX.O);
  NESTED (8);
  SHOWREALS;
  WRITELN ('LAST=', LAST, ' LONG=', LONG36);
  WRITELN ('LAYOUTS DONE')
END.
