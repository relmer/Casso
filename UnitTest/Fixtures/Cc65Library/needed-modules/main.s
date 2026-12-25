; One module of the library is needed by this program, and one by that module.
        .import first

        .org    $0803
        .reloc

        jsr     first
        rts
