(*$S+,L+*)
PROGRAM BUILTINS;
CONST BLOCKSIZE = 512;
      MINUS = -300;
      SMALL = -3;
      ONEHALF = -0.5;
      GREETING = 'HELLO';
TYPE LETTERS = SET OF CHAR;
     WORDS = SET OF 0..40;
     BLOCK = PACKED ARRAY[0..511] OF CHAR;
     SHORT = STRING[10];
     POINT = RECORD
               X, Y : INTEGER
             END;
     POINTER = ^POINT;
VAR I, J, K : INTEGER;
    R, S : REAL;
    B, C : BOOLEAN;
    CH, DH : CHAR;
    A, D : STRING;
    N : SHORT;
    L, M : INTEGER[9];
    BUFFER : BLOCK;
    BYTES : PACKED ARRAY[0..9] OF 0..255;
    HEAP : ^INTEGER;
    P, Q : POINTER;
    U, V : POINT;
    E, F : LETTERS;
    W, X : WORDS;
    DATA : FILE OF INTEGER;
    NOTES : TEXT;
    RAW : FILE;

PROCEDURE STRINGS;
BEGIN
  A := GREETING;
  D := CONCAT (A, ', ', 'WORLD', A);
  I := LENGTH (D);
  I := POS ('L', D);
  J := POS (A, D);
  N := COPY (D, 1, 5);
  A := COPY (CONCAT (N, D), I, LENGTH (N));
  DELETE (D, 2, 3);
  INSERT ('XY', D, 2);
  INSERT (N, D, I + 1);
  STR (I, N);
  A[1] := 'Z';
  CH := A[1];
  A[2] := D[I];
  B := A = D;
  B := A <> 'ABC';
  C := (A < D) OR (A <= D) AND NOT (A > 'A') OR (A >= N);
  A := '';
  A := 'Q';
  A := CONCAT ('B', '''', N);
  WRITELN ('STRINGS ', D, ' ', N, ' ', A)
END;

PROCEDURE NUMBERS;
BEGIN
  I := MINUS;
  J := SMALL;
  K := -7;
  I := -J;
  I := J * MINUS + SMALL;
  I := ABS (I) + SQR (J) - 128 - 127 + 32767 - MAXINT;
  R := ONEHALF;
  S := -R;
  R := ABS (S) + SQR (R) - 1;
  R := I;
  R := I + S;
  R := S - I * J;
  R := I / J;
  R := S / (R + 1.0) * 2;
  I := TRUNC (R) + ROUND (S);
  J := (I DIV 3 + 1) * (I MOD 3 - (4 - I));
  B := ODD (I);
  C := NOT B;
  B := B = C;
  B := B <> C;
  B := B < C;
  B := (I = 3) AND (J <> 4) OR (I < 5) AND ((J > 6) OR (I <= 7)) AND (J >= 8);
  B := (R = S) OR (R <> 1.0) OR (R < S) OR (R > S) OR (R <= S) OR (R >= I);
  CH := 'A';
  DH := SUCC (CH);
  DH := PRED (CH);
  I := ORD (CH);
  CH := CHR (I + 1);
  B := CH = DH;
  B := CH <= 'Z';
  B := P = NIL;
  B := P <> Q;
  S := PWROFTEN (2) - I;
  WRITELN ('NUMBERS ', I, ' ', J:5, ' ', R:8:2, ' ', S:12, ' ', CH, ' ', DH:3)
END;

PROCEDURE LONGS;
BEGIN
  L := 100000;
  M := -L;
  M := L * 3 + M DIV 7 - 40000;
  I := TRUNC (M - L);
  B := L < M;
  B := L = 5;
  STR (L, A);
  M := I;
  L := M;
  WRITELN ('LONGS ', L, ' ', M:14, ' ', A, ' ', L + M)
END;

PROCEDURE SETS;
BEGIN
  E := ['A'..'Z', '0'];
  F := E - ['B'..'D', CH];
  F := E * F + [CH..'Z'];
  B := CH IN E;
  B := CH IN ['A', 'E', 'I', 'O', 'U'];
  B := I IN [1, 3, 5..9];
  B := E = F;
  B := E <= F;
  B := E >= [];
  B := E <> [CH];
  W := [];
  W := [I, J..K, 40];
  X := W - [3];
  B := I IN W;
  WRITELN ('SETS ', ORD (B))
END;

PROCEDURE STORAGE;
VAR MARKER : ^INTEGER;
BEGIN
  MARK (HEAP);
  NEW (P);
  NEW (Q);
  P^.X := 1;
  P^.Y := P^.X + 1;
  Q^ := P^;
  U := Q^;
  V := U;
  B := U = V;
  B := U <> P^;
  U.X := V.Y;
  WITH P^ DO
    BEGIN
      X := Y;
      WITH Q^ DO
        Y := X
    END;
  RELEASE (HEAP);
  MARKER := HEAP;
  I := MEMAVAIL;
  FILLCHAR (BUFFER, SIZEOF (BUFFER), ' ');
  FILLCHAR (BUFFER[10], 5, 'X');
  FILLCHAR (BUFFER[I MOD 8 + 9], 5, CHR (0));
  MOVELEFT (BUFFER[0], BUFFER[20], 10);
  MOVERIGHT (BUFFER, BUFFER[100], 100);
  MOVELEFT (A[1], BUFFER, LENGTH (A));
  I := SCAN (100, = 'X', BUFFER);
  I := SCAN (-50, <> CH, BUFFER[60]);
  WRITELN ('STORAGE ', I)
END;

PROCEDURE FILES;
BEGIN
  REWRITE (DATA, 'WORK.DATA');
  FOR I := 1 TO 5 DO
    BEGIN
      DATA^ := I * I;
      PUT (DATA)
    END;
  CLOSE (DATA, LOCK);
  RESET (DATA, 'WORK.DATA');
  I := 0;
  WHILE NOT EOF (DATA) DO
    BEGIN
      I := I + DATA^;
      GET (DATA)
    END;
  SEEK (DATA, 2);
  GET (DATA);
  J := DATA^;
  RESET (DATA);
  CLOSE (DATA, PURGE);
  REWRITE (NOTES, 'WORK.TEXT');
  WRITELN (NOTES, 'ONE ', I);
  WRITE (NOTES, '12 34.5 X');
  WRITE (NOTES, CHR (13));
  CLOSE (NOTES, LOCK);
  RESET (NOTES, 'WORK.TEXT');
  READLN (NOTES, A);
  READ (NOTES, I, R);
  READ (NOTES, CH, DH);
  READLN (NOTES);
  B := EOLN (NOTES);
  B := EOF (NOTES);
  CLOSE (NOTES, PURGE);
  (*$I-*)
  RESET (RAW, 'NONE.DATA');
  I := IORESULT;
  RESET (RAW, 'SYSTEM.LIBRARY');
  (*$I+*)
  J := BLOCKREAD (RAW, BUFFER, 1);
  J := BLOCKREAD (RAW, BUFFER, 1, 2);
  IF BLOCKWRITE (RAW, BUFFER, 0, 2) <> 0 THEN I := -1;
  CLOSE (RAW);
  WRITELN ('FILES ', I, ' ', J, ' ', A)
END;

PROCEDURE DEVICES;
BEGIN
  UNITCLEAR (1);
  UNITWRITE (1, BUFFER, 0);
  UNITWRITE (1, BUFFER[8], 0, 0, 1);
  UNITREAD (4, BUFFER, 512, 2);
  UNITREAD (4, BUFFER, BLOCKSIZE);
  B := UNITBUSY (1);
  UNITWAIT (1);
  GOTOXY (0, 10);
  PAGE (OUTPUT);
  TIME (I, J);
  WRITE (OUTPUT, 'DEVICES');
  WRITELN (OUTPUT, ' ', ORD (B))
END;

BEGIN
  STRINGS;
  NUMBERS;
  LONGS;
  SETS;
  STORAGE;
  FILES;
  DEVICES;
  WRITELN ('BUILTINS DONE')
END.
