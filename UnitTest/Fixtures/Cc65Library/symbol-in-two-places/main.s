; An error: the module that has "first" also has a symbol of this program.
        .export second
        .import first

        jsr     first
second: rts
