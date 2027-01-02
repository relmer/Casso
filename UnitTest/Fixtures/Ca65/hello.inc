; Monitor routines, and a macro to print a string.

HOME     := $FC58
RDKEY    := $FD0C
COUT     := $FDED

HIGH_BIT = $80
CR       = $8D

.global print_text

.macro print address
        lda #<address
        ldx #>address
        jsr print_text
.endmacro
