#include "Pch.h"

#include "Machines/Apple3/Apple3Symbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  s_kpszApple3Symbols
//
//  The I/O space is decoded in blocks of 16 (Service Reference Manual 2.30).
//  Each display, A/D and I/O control switch has an even address that clears
//  it and an odd one that sets it. The VIA registers follow the 6522's
//  order; the environment register is the D VIA's port A without handshake
//  and the bank register is the E VIA's.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char * s_kpszApple3Symbols =
    "; Apple /// I/O space\n"
    "KBD=$C000\n"       "KBDMOD=$C008\n"    "KBDSTRB=$C010\n"   "DESELC8=$C020\n"
    "SPKR=$C030\n"      "BEEP=$C040\n"
    "BWON=$C050\n"      "COLORON=$C051\n"   "COL40=$C052\n"     "COL80=$C053\n"
    "PAGE1=$C054\n"     "PAGE2=$C055\n"     "TEXTON=$C056\n"    "GRAPHON=$C057\n"
    "AD0OFF=$C058\n"    "AD0ON=$C059\n"     "AD2OFF=$C05A\n"    "AD2ON=$C05B\n"
    "ADRAMP=$C05C\n"    "ADSTART=$C05D\n"   "AD1OFF=$C05E\n"    "AD1ON=$C05F\n"
    "SWB1=$C060\n"      "SWA0=$C061\n"      "SWB0=$C062\n"      "SWA1=$C063\n"
    "SLOT2=$C064\n"     "SLOT1=$C065\n"     "ADTIMEOUT=$C066\n" "CLOCK=$C070\n"
    "EXT2OFF=$C0D0\n"   "EXT2ON=$C0D1\n"    "EXT1OFF=$C0D2\n"   "EXT1ON=$C0D3\n"
    "INTON=$C0D4\n"     "INTOFF=$C0D5\n"    "SCROLLOFF=$C0D8\n" "SCROLLON=$C0D9\n"
    "CHRDLOFF=$C0DA\n"  "CHRDLON=$C0DB\n"   "ENSELOFF=$C0DC\n"  "ENSELON=$C0DD\n"
    "ENSIOIN=$C0DE\n"   "ENSIOOUT=$C0DF\n"
    "PHASE0OFF=$C0E0\n" "PHASE0ON=$C0E1\n"  "PHASE1OFF=$C0E2\n" "PHASE1ON=$C0E3\n"
    "PHASE2OFF=$C0E4\n" "PHASE2ON=$C0E5\n"  "PHASE3OFF=$C0E6\n" "PHASE3ON=$C0E7\n"
    "MOTOROFF=$C0E8\n"  "MOTORON=$C0E9\n"   "DRVINT=$C0EA\n"    "DRVEXT=$C0EB\n"
    "Q6L=$C0EC\n"       "Q6H=$C0ED\n"       "Q7L=$C0EE\n"       "Q7H=$C0EF\n"
    "ACIADATA=$C0F0\n"  "ACIASTAT=$C0F1\n"  "ACIACMD=$C0F2\n"   "ACIACTL=$C0F3\n"
    "; Apple /// D VIA\n"
    "ZPREG=$FFD0\n"     "DORA=$FFD1\n"      "DDDRB=$FFD2\n"     "DDDRA=$FFD3\n"
    "DT1CL=$FFD4\n"     "DT1CH=$FFD5\n"     "DT1LL=$FFD6\n"     "DT1LH=$FFD7\n"
    "DT2CL=$FFD8\n"     "DT2CH=$FFD9\n"     "DSR=$FFDA\n"       "DACR=$FFDB\n"
    "DPCR=$FFDC\n"      "DIFR=$FFDD\n"      "DIER=$FFDE\n"      "ENVREG=$FFDF\n"
    "; Apple /// E VIA\n"
    "SOUND=$FFE0\n"     "EORA=$FFE1\n"      "EDDRB=$FFE2\n"     "EDDRA=$FFE3\n"
    "ET1CL=$FFE4\n"     "ET1CH=$FFE5\n"     "ET1LL=$FFE6\n"     "ET1LH=$FFE7\n"
    "ET2CL=$FFE8\n"     "ET2CH=$FFE9\n"     "ESR=$FFEA\n"       "EACR=$FFEB\n"
    "EPCR=$FFEC\n"      "EIFR=$FFED\n"      "EIER=$FFEE\n"      "BANKREG=$FFEF\n"
    "; 6502 vectors\n"
    "NMIVECT=$FFFA\n"   "RESETVECT=$FFFC\n" "IRQVECT=$FFFE\n";





////////////////////////////////////////////////////////////////////////////////
//
//  s_kpszApple3RomSymbols
//
//  The labels of Apple's boot ROM source listing (David T. Craig's document
//  085, "Apple III Boot ROM Listing"), from the symbol table at the end of
//  each of its parts. The listing's addresses are those of the ROM Casso
//  uses. Two parts have a label ERROR, and the Monitor's is the one here. COL40
//  and COL80 are left out, since those are the switches at $C052 and $C053.
//  The vectors at $FFFA are in the table above.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char * s_kpszApple3RomSymbols =
    "; Apple /// ROM: disk routines\n"
    "REGRWTS=$F000\n"   "DRIVSEL=$F035\n"   "DRVWAIT=$F041\n"   "OK=$F048\n"
    "MOTOF=$F052\n"     "CONWAIT=$F054\n"   "NODRIVER=$F064\n"  "TRYTRK=$F069\n"
    "TRYTRK2=$F07F\n"   "TRYADR=$F083\n"    "TRYADR2=$F08A\n"   "GOCAL1=$F0A6\n"
    "GOCAL=$F0A7\n"     "RDRIGHT=$F0AC\n"   "RTTRK=$F0C0\n"     "CORRECTV=$F0C4\n"
    "ALLDONE=$F0E3\n"   "DRVERR=$F0E8\n"    "HNDLERR=$F0EA\n"   "ALDONE1=$F0EB\n"
    "WRIT=$F0F9\n"      "MYSEEK=$F104\n"    "SEEK1=$F105\n"     "GOSEEK=$F115\n"
    "ALLOFF=$F118\n"    "NXOFF=$F11A\n"     "SETTRK=$F125\n"    "CHKDRV=$F12B\n"
    "CHKDRV1=$F12D\n"   "CKDRTS=$F13D\n"    "DRVINDX=$F13E\n"   "READ16=$F148\n"
    "RSYNC=$F14A\n"     "RD1=$F14D\n"       "RSYNC1=$F152\n"    "RD2=$F157\n"
    "RD3=$F163\n"       "RD4=$F16E\n"       "RD5=$F180\n"       "RD5A=$F181\n"
    "RD6=$F195\n"       "RDCKSUM=$F1A0\n"   "CHKINT=$F1AA\n"    "GOSERV=$F1B4\n"
    "RDERR=$F1B7\n"     "RDADR16=$F1B9\n"   "RDASYN=$F1BD\n"    "RDA1=$F1C4\n"
    "RDASN1=$F1C9\n"    "RDA2=$F1CE\n"      "RDA3=$F1D9\n"      "RDAFLD=$F1E5\n"
    "RDA4=$F1E7\n"      "RDA5=$F1EF\n"      "RDA6=$F201\n"      "RDA7=$F20B\n"
    "RDEXIT=$F214\n"    "WEXIT=$F215\n"     "WRITE16=$F216\n"   "WRIT1=$F220\n"
    "WSYNC=$F22D\n"     "WINTRPT=$F24B\n"   "VRYFRST=$F253\n"   "WRTFRST=$F255\n"
    "WNTRPT1=$F264\n"   "WMIDLE=$F267\n"    "WDATA2=$F26E\n"    "WDATA3=$F27E\n"
    "WRCKSUM=$F292\n"   "WRBITSLM=$F297\n"  "NOWRITE=$F2A3\n"   "SERVICE=$F2AA\n"
    "WNIBL9=$F2BA\n"    "WNIBL7=$F2BB\n"    "WNIBL=$F2BD\n"     "PRENIB16=$F2C4\n"
    "PRENIB1=$F2C8\n"   "PRENIB3=$F2E2\n"   "PRENIB2=$F2E5\n"   "PRENIB4=$F2F6\n"
    "DNIBL=$F300\n"     "POSTNIB1=$F30F\n"  "PNIBL1=$F314\n"    "PNIBL2=$F323\n"
    "POST1=$F336\n"     "POST2=$F338\n"     "SET1MEG=$F34C\n"   "POSTERR=$F34C\n"
    "SEV=$F354\n"       "NIBL=$F355\n"      "BITSLIPM=$F3C0\n"  "SEEK=$F400\n"
    "SEEK2=$F40A\n"     "OUT=$F41B\n"       "MINTST=$F41F\n"    "MAXTST=$F425\n"
    "STEP=$F429\n"      "STEP2=$F42B\n"     "SEEKEND=$F444\n"   "SETPHASE=$F448\n"
    "CLRPHASE=$F44A\n"  "SEEKRTS=$F455\n"   "MSWAIT=$F456\n"    "MSW1=$F458\n"
    "MSW2=$F461\n"      "ONTABLE=$F467\n"   "OFFTABLE=$F470\n"  "BLOCKIO=$F479\n"
    "TRKSEC=$F47E\n"    "QUIT=$F49D\n"      "SECTABL=$F4A0\n"   "ANALOG=$F4A8\n"
    "ANLOG1=$F4AB\n"    "GOODTIME=$F4C4\n"
    "; Apple /// ROM: power-on tests and boot\n"
    "RAMTBL=$F4C5\n"    "CHPG=$F4CD\n"      "DIAGN=$F4EE\n"     "DISK1=$F513\n"
    "NXBYT=$F524\n"     "NXBIT=$F526\n"     "NOGOOD=$F52A\n"    "CNTWR=$F532\n"
    "PULBT=$F53A\n"     "NOMEM=$F548\n"     "NMEM1=$F54F\n"     "NMEM2=$F562\n"
    "ERRLP=$F575\n"     "ERRLP1=$F593\n"    "RAMWT1=$F5A1\n"    "RAMWT2=$F5A5\n"
    "RAMWT4=$F5AD\n"    "ZP1=$F5BE\n"       "ZP2=$F5D4\n"       "ZP3=$F5E2\n"
    "ROMTST=$F5E7\n"    "ROMTST1=$F5F2\n"   "ROMTST2=$F5FE\n"   "VIATST=$F60D\n"
    "ACIA=$F63E\n"      "ATD=$F653\n"       "ADCTST1=$F663\n"   "ADCTST3=$F669\n"
    "ADCERR=$F676\n"    "KEYPLUG=$F67B\n"   "RECON=$F686\n"     "BOOT=$F6A1\n"
    "GOBOOT=$F6BF\n"    "SEX=$F6C2\n"       "SEX1=$F6C4\n"      "SEX2=$F6CE\n"
    "SEX3=$F6D4\n"      "USRENTRY=$F6E6\n"  "RAMTST0=$F6F4\n"   "RAMTST1=$F6FD\n"
    "RAMTST4=$F70F\n"   "RAMTST6=$F72A\n"   "STRWT=$F738\n"     "RAM=$F748\n"
    "RAM0=$F76B\n"      "RAM00=$F772\n"     "RAM1=$F776\n"      "MESSERR=$F77B\n"
    "RAMSET=$F784\n"    "RAMSET1=$F78D\n"   "PTRINC=$F7A1\n"    "PINC2=$F7B6\n"
    "PINC1=$F7B8\n"     "RETS=$F7C3\n"      "RAMERR=$F7C9\n"    "RAMERR2=$F7D6\n"
    "RAMERR3=$F7DA\n"   "RAMERR4=$F7E9\n"   "RAMERR5=$F7F0\n"   "RAMWT=$F7F6\n"
    "RAMRD=$F7FA\n"
    "; Apple /// ROM: Monitor\n"
    "RET1=$F7FE\n"      "RET3=$F882\n"      "RET2=$F900\n"      "ENTRY=$F901\n"
    "MON=$F904\n"       "MONZ=$F908\n"      "SCAN=$F912\n"      "NXTINP=$F915\n"
    "CMDSRCH=$F91C\n"   "GETNUM=$F92C\n"    "NXTCHR=$F932\n"    "DIGIT=$F941\n"
    "NXTBIT=$F947\n"    "NXTBAS=$F94F\n"    "NXTBS2=$F959\n"    "TOSUB=$F95E\n"
    "ZSTATE=$F967\n"    "DIGRET=$F96B\n"    "CMDTAB=$F96C\n"    "CMDVEC=$F97D\n"
    "NXTA4=$F98E\n"     "NXTA1=$F994\n"     "TSTA1=$F99D\n"     "RETA1=$F9AD\n"
    "PRBYTE=$F9AE\n"    "PRHEX=$F9B7\n"     "PRHEXZ=$F9B9\n"    "PRHEX2=$F9C1\n"
    "PRBYCOL=$F9C4\n"   "PRCOLON=$F9C7\n"   "TST80WID=$F9CB\n"  "SVMASK=$F9D3\n"
    "A1PC=$F9D6\n"      "A1PC1=$F9D9\n"     "OLDPC=$F9E0\n"     "ASCII1=$F9E1\n"
    "ASCII2=$F9E3\n"    "ASCII3=$F9F4\n"    "CRCHK=$F9FD\n"     "ASCDONE=$FA08\n"
    "SEARCH=$FA09\n"    "SRCH1=$FA15\n"     "ASCII=$FA1B\n"     "ASCII0=$FA1D\n"
    "CKMDE=$FA1E\n"     "BITON=$FA25\n"     "BITOFF=$FA29\n"    "REPEAT=$FA2D\n"
    "REPEAT1=$FA35\n"   "LFA36=$FA36\n"     "CRMON=$FA3A\n"     "MOVE=$FA40\n"
    "MOVNXT=$FA45\n"    "VRFY=$FA4F\n"      "VRFY1=$FA54\n"     "VRFY2=$FA60\n"
    "MISMATCH=$FA66\n"  "PRINTA1=$FA75\n"   "PRA1BYTE=$FA82\n"  "PRBYTSP=$FA84\n"
    "PRSPC=$FA87\n"     "USER=$FA8C\n"      "JUMP=$FA8F\n"      "GO=$FA91\n"
    "RWERROR=$FA97\n"   "ERROR2=$FA9F\n"    "ERROR=$FAA2\n"     "DEST=$FAA5\n"
    "SEP=$FAAE\n"       "BL1=$FAB4\n"       "SPCE=$FAB8\n"      "STOR=$FABF\n"
    "STOR1=$FAC3\n"     "DUMMY=$FACB\n"     "SETMODE=$FACC\n"   "SETMDZ=$FAD1\n"
    "READ=$FAD4\n"      "WRTE=$FAD7\n"      "SAVCMD=$FAD9\n"    "RWLOOP=$FADB\n"
    "NOVER=$FAF3\n"     "DUMP8=$FAFD\n"     "TSTDUMP=$FB0A\n"   "ERROR1=$FB0B\n"
    "DUMP=$FB0D\n"      "DUMP0=$FB10\n"     "DUMP1=$FB1D\n"     "DUMP2=$FB20\n"
    "DUMP3=$FB30\n"     "DUMPASC=$FB35\n"   "ASC1=$FB40\n"      "ASC2=$FB4C\n"
    "ASC3=$FB5A\n"      "SET80=$FB67\n"     "SET80A=$FB6F\n"    "SET80B=$FB7B\n"
    "CLSCRN=$FB7D\n"    "CLEOP=$FB85\n"     "CLEOP1=$FB8E\n"    "CLEOL=$FBA2\n"
    "CONTROL=$FBA7\n"   "TSTCR=$FBAB\n"     "CARRAGE=$FBAF\n"   "CURUP=$FBB8\n"
    "CURUP1=$FBC2\n"    "SETCV=$FBC5\n"     "BASCALC=$FBC7\n"   "CURDN1=$FBC7\n"
    "CURIGHT=$FBCB\n"   "RIGHT1=$FBD1\n"    "SETCHZ=$FBD7\n"    "SETCVH=$FBDB\n"
    "CURDOWN=$FBDD\n"   "TSTBACK=$FBE9\n"   "CURLEFT=$FBED\n"   "LEFT80=$FBF3\n"
    "LEFTUP=$FBFD\n"    "COUT2=$FC06\n"     "DISPLAYX=$FC10\n"  "INCHORZ=$FC13\n"
    "NXTLIN=$FC16\n"    "BASCALC1=$FC19\n"  "BSCLC2=$FC2D\n"    "CTRLRET=$FC38\n"
    "COUT=$FC39\n"      "COUT1=$FC47\n"     "TSTBELL=$FC4A\n"   "BELL=$FC4E\n"
    "LNFD=$FC52\n"      "SCROLL=$FC5B\n"    "SCRL1=$FC61\n"     "SCRL2=$FC63\n"
    "SCRL3=$FC7A\n"     "LASTLN=$FC87\n"    "CLEOL1=$FC89\n"    "CLEOL2=$FC91\n"
    "DISPLAY=$FC9D\n"   "DSPBKGND=$FCAA\n"  "DSPL80=$FCAD\n"    "NOTCR=$FCB8\n"
    "CANCEL=$FCCD\n"    "GETLN=$FCD5\n"     "GETLNZ=$FCD5\n"    "BKSPCE=$FCDE\n"
    "NXTCHAR=$FCE4\n"   "CROUT=$FCEF\n"     "STOPLST=$FD02\n"   "NOSTOP=$FD07\n"
    "RDKEY=$FD0C\n"     "KEYIN=$FD0F\n"     "KEYIN1=$FD16\n"    "KEYIN2=$FD24\n"
    "KEYIN3=$FD2E\n"    "KEYIN4=$FD31\n"    "KEYWAIT=$FD35\n"   "KWAIT2=$FD42\n"
    "KEYRET=$FD47\n"    "ESC3=$FD48\n"      "ESCAPE=$FD4B\n"    "ESC1=$FD53\n"
    "ESC2=$FD58\n"      "RDCHAR=$FD60\n"    "GOESC=$FD77\n"     "ESCVECT=$FD7F\n"
    "PICK=$FD88\n"      "PICK40=$FD95\n"    "CLDSTRT=$FD98\n"   "SETUP=$FD9D\n"
    "SETUP1=$FDA2\n"    "GENENTR=$FDC6\n"   "ZIPTEMPS=$FDD5\n"  "GENASC=$FDE1\n"
    "GASCI1=$FDE3\n"    "GASCI2=$FDE5\n"    "GASCI3=$FDE7\n"    "GASCI4=$FDF4\n"
    "CBYTES=$FE01\n"    "CCOLMS=$FE05\n"    "CSHFT=$FE07\n"     "SHFTCNT=$FE1A\n"
    "STORCHRS=$FE28\n"  "DONE=$FE28\n"      "STORSET=$FE2A\n"   "STOROW=$FE2C\n"
    "GENDONE=$FE44\n"   "GEN1=$FE48\n"      "NXTASCI=$FE63\n"   "NXTASC2=$FE65\n"
    "GEN2=$FE75\n"      "UNDER=$FE79\n"     "ALTCHR=$FE88\n"    "ALTC1=$FE8A\n"
    "NXTPORT=$FE99\n"   "NOHIGH=$FEA3\n"    "PORTDN=$FEAD\n"    "VRETRCE=$FEAE\n"
    "VWAIT=$FEBF\n"     "CHRSET=$FEC5\n"    "HOOKS=$FFB4\n"     "VBOUNDS=$FFB8\n"
    "NMIRQ=$FFBC\n"     "ESCTABL=$FFF0\n";





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Symbols::GetMain
//
////////////////////////////////////////////////////////////////////////////////

const char * Apple3Symbols::GetMain()
{
    return s_kpszApple3Symbols;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Symbols::GetRom
//
////////////////////////////////////////////////////////////////////////////////

const char * Apple3Symbols::GetRom()
{
    return s_kpszApple3RomSymbols;
}
