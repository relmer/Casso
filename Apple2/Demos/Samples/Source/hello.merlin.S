* HELLO -- the source of the PROGRAMS/HELLO binary
*
* Clears the screen and prints one line through the
* monitor's COUT.

         ORG $6000

HOME     EQU $FC58
COUT     EQU $FDED

START    JSR HOME
         LDX #0
LOOP     LDA MSG,X
         BEQ DONE
         ORA #$80
         JSR COUT
         INX
         BNE LOOP
DONE     RTS

MSG      ASC "HELLO FROM THE CASSO SAMPLE DISK"
         DFB $8D,0
