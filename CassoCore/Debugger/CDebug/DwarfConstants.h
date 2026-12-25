#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  DWARF 5 constants
//
//  The values of the tags, attributes, forms, operations, and list entry kinds
//  the C debug info reader handles, from the DWARF 5 standard, section 7.
//
////////////////////////////////////////////////////////////////////////////////

enum DwarfTag : uint32_t
{
    DW_TAG_array_type             = 0x01,
    DW_TAG_enumeration_type       = 0x04,
    DW_TAG_formal_parameter       = 0x05,
    DW_TAG_label                  = 0x0a,
    DW_TAG_lexical_block          = 0x0b,
    DW_TAG_member                 = 0x0d,
    DW_TAG_pointer_type           = 0x0f,
    DW_TAG_compile_unit           = 0x11,
    DW_TAG_structure_type         = 0x13,
    DW_TAG_subroutine_type        = 0x15,
    DW_TAG_typedef                = 0x16,
    DW_TAG_union_type             = 0x17,
    DW_TAG_unspecified_parameters = 0x18,
    DW_TAG_inlined_subroutine     = 0x1d,
    DW_TAG_subrange_type          = 0x21,
    DW_TAG_base_type              = 0x24,
    DW_TAG_const_type             = 0x26,
    DW_TAG_enumerator             = 0x28,
    DW_TAG_subprogram             = 0x2e,
    DW_TAG_variable               = 0x34,
    DW_TAG_volatile_type          = 0x35,
    DW_TAG_restrict_type          = 0x37,
    DW_TAG_atomic_type            = 0x47,
    DW_TAG_call_site              = 0x48,
    DW_TAG_call_site_parameter    = 0x49,
};



enum DwarfAttribute : uint32_t
{
    DW_AT_location             = 0x02,
    DW_AT_name                 = 0x03,
    DW_AT_byte_size            = 0x0b,
    DW_AT_stmt_list            = 0x10,
    DW_AT_low_pc               = 0x11,
    DW_AT_high_pc              = 0x12,
    DW_AT_language             = 0x13,
    DW_AT_comp_dir             = 0x1b,
    DW_AT_const_value          = 0x1c,
    DW_AT_inline               = 0x20,
    DW_AT_producer             = 0x25,
    DW_AT_prototyped           = 0x27,
    DW_AT_count                = 0x37,
    DW_AT_upper_bound          = 0x2f,
    DW_AT_abstract_origin      = 0x31,
    DW_AT_bit_size             = 0x0d,
    DW_AT_data_member_location = 0x38,
    DW_AT_decl_file            = 0x3a,
    DW_AT_decl_line            = 0x3b,
    DW_AT_declaration          = 0x3c,
    DW_AT_encoding             = 0x3e,
    DW_AT_external             = 0x3f,
    DW_AT_frame_base           = 0x40,
    DW_AT_specification        = 0x47,
    DW_AT_type                 = 0x49,
    DW_AT_ranges               = 0x55,
    DW_AT_call_column          = 0x57,
    DW_AT_call_file            = 0x58,
    DW_AT_call_line            = 0x59,
    DW_AT_data_bit_offset      = 0x6b,
    DW_AT_str_offsets_base     = 0x72,
    DW_AT_addr_base            = 0x73,
    DW_AT_rnglists_base        = 0x74,
    DW_AT_loclists_base        = 0x8c,
};



enum DwarfForm : uint32_t
{
    DW_FORM_addr           = 0x01,
    DW_FORM_block2         = 0x03,
    DW_FORM_block4         = 0x04,
    DW_FORM_data2          = 0x05,
    DW_FORM_data4          = 0x06,
    DW_FORM_data8          = 0x07,
    DW_FORM_string         = 0x08,
    DW_FORM_block          = 0x09,
    DW_FORM_block1         = 0x0a,
    DW_FORM_data1          = 0x0b,
    DW_FORM_flag           = 0x0c,
    DW_FORM_sdata          = 0x0d,
    DW_FORM_strp           = 0x0e,
    DW_FORM_udata          = 0x0f,
    DW_FORM_ref_addr       = 0x10,
    DW_FORM_ref1           = 0x11,
    DW_FORM_ref2           = 0x12,
    DW_FORM_ref4           = 0x13,
    DW_FORM_ref8           = 0x14,
    DW_FORM_ref_udata      = 0x15,
    DW_FORM_indirect       = 0x16,
    DW_FORM_sec_offset     = 0x17,
    DW_FORM_exprloc        = 0x18,
    DW_FORM_flag_present   = 0x19,
    DW_FORM_strx           = 0x1a,
    DW_FORM_addrx          = 0x1b,
    DW_FORM_ref_sup4       = 0x1c,
    DW_FORM_strp_sup       = 0x1d,
    DW_FORM_data16         = 0x1e,
    DW_FORM_line_strp      = 0x1f,
    DW_FORM_implicit_const = 0x21,
    DW_FORM_loclistx       = 0x22,
    DW_FORM_rnglistx       = 0x23,
    DW_FORM_strx1          = 0x25,
    DW_FORM_strx2          = 0x26,
    DW_FORM_strx3          = 0x27,
    DW_FORM_strx4          = 0x28,
    DW_FORM_addrx1         = 0x29,
    DW_FORM_addrx2         = 0x2a,
    DW_FORM_addrx3         = 0x2b,
    DW_FORM_addrx4         = 0x2c,
};



enum DwarfOperation : uint8_t
{
    DW_OP_addr           = 0x03,
    DW_OP_deref          = 0x06,
    DW_OP_const1u        = 0x08,
    DW_OP_const1s        = 0x09,
    DW_OP_const2u        = 0x0a,
    DW_OP_const2s        = 0x0b,
    DW_OP_const4u        = 0x0c,
    DW_OP_const4s        = 0x0d,
    DW_OP_const8u        = 0x0e,
    DW_OP_const8s        = 0x0f,
    DW_OP_constu         = 0x10,
    DW_OP_consts         = 0x11,
    DW_OP_dup            = 0x12,
    DW_OP_drop           = 0x13,
    DW_OP_and            = 0x1a,
    DW_OP_minus          = 0x1c,
    DW_OP_neg            = 0x1f,
    DW_OP_not            = 0x20,
    DW_OP_or             = 0x21,
    DW_OP_plus           = 0x22,
    DW_OP_plus_uconst    = 0x23,
    DW_OP_shl            = 0x24,
    DW_OP_shr            = 0x25,
    DW_OP_xor            = 0x27,
    DW_OP_lit0           = 0x30,
    DW_OP_lit31          = 0x4f,
    DW_OP_reg0           = 0x50,
    DW_OP_reg1           = 0x51,
    DW_OP_reg2           = 0x52,
    DW_OP_reg31          = 0x6f,
    DW_OP_breg0          = 0x70,
    DW_OP_breg31         = 0x8f,
    DW_OP_regx           = 0x90,
    DW_OP_fbreg          = 0x91,
    DW_OP_bregx          = 0x92,
    DW_OP_piece          = 0x93,
    DW_OP_deref_size     = 0x94,
    DW_OP_nop            = 0x96,
    DW_OP_stack_value    = 0x9f,
    DW_OP_addrx          = 0xa1,
    DW_OP_constx         = 0xa2,
    DW_OP_convert        = 0xa8,
};



enum DwarfBaseEncoding : uint32_t
{
    DW_ATE_address       = 0x01,
    DW_ATE_boolean       = 0x02,
    DW_ATE_float         = 0x04,
    DW_ATE_signed        = 0x05,
    DW_ATE_signed_char   = 0x06,
    DW_ATE_unsigned      = 0x07,
    DW_ATE_unsigned_char = 0x08,
};



enum DwarfLocationListEntry : uint8_t
{
    DW_LLE_end_of_list      = 0x00,
    DW_LLE_base_addressx    = 0x01,
    DW_LLE_startx_endx      = 0x02,
    DW_LLE_startx_length    = 0x03,
    DW_LLE_offset_pair      = 0x04,
    DW_LLE_default_location = 0x05,
    DW_LLE_base_address     = 0x06,
    DW_LLE_start_end        = 0x07,
    DW_LLE_start_length     = 0x08,
};



enum DwarfRangeListEntry : uint8_t
{
    DW_RLE_end_of_list   = 0x00,
    DW_RLE_base_addressx = 0x01,
    DW_RLE_startx_endx   = 0x02,
    DW_RLE_startx_length = 0x03,
    DW_RLE_offset_pair   = 0x04,
    DW_RLE_base_address  = 0x05,
    DW_RLE_start_end     = 0x06,
    DW_RLE_start_length  = 0x07,
};



enum DwarfLineOpcode : uint8_t
{
    DW_LNS_extended_op        = 0x00,
    DW_LNS_copy               = 0x01,
    DW_LNS_advance_pc         = 0x02,
    DW_LNS_advance_line       = 0x03,
    DW_LNS_set_file           = 0x04,
    DW_LNS_set_column         = 0x05,
    DW_LNS_negate_stmt        = 0x06,
    DW_LNS_set_basic_block    = 0x07,
    DW_LNS_const_add_pc       = 0x08,
    DW_LNS_fixed_advance_pc   = 0x09,
    DW_LNS_set_prologue_end   = 0x0a,
    DW_LNS_set_epilogue_begin = 0x0b,
    DW_LNS_set_isa            = 0x0c,
};



enum DwarfLineExtendedOpcode : uint8_t
{
    DW_LNE_end_sequence      = 0x01,
    DW_LNE_set_address       = 0x02,
    DW_LNE_define_file       = 0x03,
    DW_LNE_set_discriminator = 0x04,
};



enum DwarfLineContentType : uint32_t
{
    DW_LNCT_path            = 0x1,
    DW_LNCT_directory_index = 0x2,
    DW_LNCT_timestamp       = 0x3,
    DW_LNCT_size            = 0x4,
    DW_LNCT_MD5             = 0x5,
};



enum DwarfUnitType : uint8_t
{
    DW_UT_compile = 0x01,
};
