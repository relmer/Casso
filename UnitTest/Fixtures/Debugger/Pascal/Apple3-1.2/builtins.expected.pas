PROGRAM BUILTINS;
CONST REAL2 = -0.5;
      NEG3 = -3;
TYPE
  ARR1 = PACKED ARRAY[0..511] OF CHAR;
  ARR2 = ARRAY[1..5] OF INTEGER;
  PTR1 = ^INTEGER;
  PTR2 = ^REC1;
  REC1 = RECORD
           R1F0 : INTEGER;
           R1F1 : INTEGER
         END;
  SET1 = SET OF CHAR;
  SET2 = SET OF 0..47;
VAR G3 : INTEGER;
    G4 : INTEGER;
    G5 : INTEGER;
    G6 : REAL;
    G8 : REAL;
    G10 : BOOLEAN;
    G11 : BOOLEAN;
    G12 : CHAR;
    G13 : CHAR;
    G14 : STRING;
    G55 : STRING;
    G96 : STRING[10];
    G102 : INTEGER[12];
    G106 : INTEGER[12];
    G110 : ARR1;
    G366 : ARR2;
    G371 : PTR1;
    G372 : PTR2;
    G373 : PTR2;
    G374 : REC1;
    G376 : REC1;
    G378 : SET1;
    G394 : SET1;
    G410 : SET2;
    G413 : SET2;
    G416 : FILE OF INTEGER;
    G967 : TEXT;
    G1518 : FILE;

PROCEDURE PROC2;
BEGIN
  G55 := 'HELLO';
  G14 := CONCAT (G55, ', ', 'WORLD', G55);
  G5 := LENGTH (G14);
  G5 := POS ('L', G14);
  G4 := POS (G55, G14);
  G96 := COPY (G14, 1, 5);
  G55 := COPY (CONCAT (G96, G14), G5, LENGTH (G96));
  DELETE (G14, 2, 3);
  INSERT ('XY', G14, 2);
  INSERT (G96, G14, G5 + 1);
  STR (G5, G96);
  G55[1] := 'Z';
  G13 := G55[1];
  G55[2] := G14[G5];
  G11 := G55 = G14;
  G11 := G55 <> 'ABC';
  G10 := (G55 < G14) OR (G55 <= G14) AND NOT (G55 > 'A') OR (G55 >= G96);
  G55 := '';
  G55 := 'Q';
  G55 := CONCAT ('B', '''', G96);
  WRITELN ('STRINGS ', G14, ' ', G96, ' ', G55)
END;

PROCEDURE PROC3;
BEGIN
  G5 := -300;
  G4 := NEG3;
  G3 := -7;
  G5 := -G4;
  G5 := G4 * (-300) + NEG3;
  G5 := ABS (G5) + SQR (G4) - 128 - 127 + 32767 - 32767;
  G8 := REAL2;
  G6 := -G8;
  G8 := ABS (G6) + SQR (G8) - 1;
  G8 := G5;
  G8 := G5 + G6;
  G8 := G6 - G5 * G4;
  G8 := G5 / G4;
  G8 := G6 / (G8 + 1.0) * 2;
  G5 := TRUNC (G8) + ROUND (G6);
  G4 := (G5 DIV 3 + 1) * (G5 MOD 3 - (4 - G5));
  G11 := ODD (G5);
  G10 := NOT G11;
  G11 := G11 = G10;
  G11 := G11 <> G10;
  G11 := G11 < G10;
  G11 := (G5 = 3) AND (G4 <> 4) OR (G5 < 5) AND ((G4 > 6) OR (G5 <= 7)) AND
      (G4 >= 8);
  G11 := (G8 = G6) OR (G8 <> 1.0) OR (G8 < G6) OR (G8 > G6) OR (G8 <= G6) OR
      (G8 >= G5);
  G13 := 'A';
  G12 := CHR (ORD (G13) + 1);
  G12 := CHR (ORD (G13) - 1);
  G5 := ORD (G13);
  G13 := CHR (G5 + 1);
  G11 := G13 = G12;
  G11 := G13 <= 'Z';
  G11 := G373 = NIL;
  G11 := G373 <> G372;
  G6 := PWROFTEN (2) - G5;
  WRITELN ('NUMBERS ', G5, ' ', G4:5, ' ', G8:8:2, ' ', G6:12, ' ', G13, ' ',
      G12:3)
END;

PROCEDURE PROC4;
BEGIN
  G106 := 100000;
  G102 := -G106;
  G102 := G106 * 3 + G102 DIV 7 - 40000;
  G5 := TRUNC (G102 - G106);
  G11 := G106 < G102;
  G11 := G106 = 5;
  STR (G106, G55);
  G102 := G5;
  G106 := G102;
  WRITELN ('LONGS ', G106, ' ', G102:14, ' ', G55, ' ', G106 + G102)
END;

PROCEDURE PROC5;
BEGIN
  G394 := ['0', 'A'..'Z'];
  G378 := G394 - [G13, 'B'..'D'];
  G378 := G394 * G378 + [G13..'Z'];
  G11 := G13 IN G394;
  G11 := G13 IN ['A', 'E', 'I', 'O', 'U'];
  G11 := G5 IN [1, 3, 5..9];
  G11 := G394 = G378;
  G11 := G394 <= G378;
  G11 := G394 >= [];
  G11 := G394 <> [G13];
  G413 := [];
  G413 := [G5, G4..G3, 40];
  G410 := G413 - [3];
  G11 := G5 IN G413;
  WRITELN ('SETS ', ORD (G11))
END;

PROCEDURE PROC6;
VAR L1 : PTR1;
BEGIN
  MARK (G371);
  NEW (G373);
  NEW (G372);
  G373^.R1F1 := 1;
  G373^.R1F0 := G373^.R1F1 + 1;
  G372^ := G373^;
  G376 := G372^;
  G374 := G376;
  G11 := G376 = G374;
  G11 := G376 <> G373^;
  G376.R1F1 := G374.R1F0;
  WITH G373^ DO
    BEGIN
      R1F1 := R1F0;
      WITH G372^ DO
        R1F0 := R1F1
    END;
  RELEASE (G371);
  L1 := G371;
  G5 := MEMAVAIL;
  FILLCHAR (G110, 512, ' ');
  FILLCHAR (G110[10], 5, 'X');
  FILLCHAR (G110[G5 MOD 8 + 9], 5, CHR (0));
  MOVELEFT (G110[0], G110[20], 10);
  MOVERIGHT (G110, G110[100], 100);
  MOVELEFT (G55[1], G110, LENGTH (G55));
  G5 := SCAN (100, = 'X', G110);
  G5 := SCAN (-50, <> G13, G110[60]);
  WRITELN ('STORAGE ', G5)
END;

PROCEDURE PROC7;
BEGIN
  REWRITE (G416, 'WORK.DATA');
  FOR G5 := 1 TO 5 DO
    BEGIN
      G416^ := G5 * G5;
      PUT (G416)
    END;
  CLOSE (G416, LOCK);
  RESET (G416, 'WORK.DATA');
  G5 := 0;
  WHILE NOT EOF (G416) DO
    BEGIN
      G5 := G5 + G416^;
      GET (G416)
    END;
  SEEK (G416, 2);
  GET (G416);
  G4 := G416^;
  RESET (G416);
  CLOSE (G416, PURGE);
  REWRITE (G967, 'WORK.TEXT');
  WRITELN (G967, 'ONE ', G5);
  WRITE (G967, '12 34.5 X', CHR (13));
  CLOSE (G967, LOCK);
  RESET (G967, 'WORK.TEXT');
  READLN (G967, G55);
  READLN (G967, G5, G8, G13, G12);
  G11 := EOLN (G967);
  G11 := EOF (G967);
  CLOSE (G967, PURGE);
  (*$I-*)
  RESET (G1518, 'NONE.DATA');
  G5 := IORESULT;
  RESET (G1518, 'SYSTEM.LIBRARY');
  (*$I+*)
  G4 := BLOCKREAD (G1518, G110, 1);
  G4 := BLOCKREAD (G1518, G110, 1, 2);
  IF BLOCKWRITE (G1518, G110, 0, 2) <> 0 THEN
    G5 := -1;
  CLOSE (G1518);
  WRITELN ('FILES ', G5, ' ', G4, ' ', G55)
END;

PROCEDURE PROC8;
BEGIN
  UNITCLEAR (1);
  UNITWRITE (1, G110, 0);
  UNITWRITE (1, G110[8], 0, 0, 1);
  UNITREAD (4, G110, 512, 2);
  UNITREAD (4, G110, 512);
  G11 := UNITBUSY (1);
  UNITWAIT (1);
  GOTOXY (0, 10);
  PAGE (OUTPUT);
  TIME (G5, G4);
  WRITELN ('DEVICES', ' ', ORD (G11))
END;

BEGIN
  PROC2;
  PROC3;
  PROC4;
  PROC5;
  PROC6;
  PROC7;
  PROC8;
  WRITELN ('BUILTINS DONE')
END.

