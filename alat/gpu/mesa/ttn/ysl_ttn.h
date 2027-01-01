/* Tambahan untuk tgsi_to_nir.c: perintah shader Direct3D 10 yang belum dikenalnya. Tekstur dan sampler terpisah (SAMPLE*, SVIEWINFO), switch, return di tengah, dan tabel konstanta berindeks.
   Disertakan tepat sebelum ttn_emit_instruction. SPDX-License-Identifier: MIT */

static nir_def *
ttn_sample(struct ttn_compile *c, nir_def **src)
{
   nir_builder *b = &c->build;
   struct tgsi_full_instruction *inst = &c->token->FullInstruction;
   const unsigned op = inst->Instruction.Opcode, sview = inst->Src[1].Register.Index;
   const unsigned samp = op != TGSI_OPCODE_SAMPLE_I && op != TGSI_OPCODE_SAMPLE_I_MS ? inst->Src[2].Register.Index : c->txf_nomor_sama ? sview : 0;
   enum glsl_sampler_dim dim;
   bool bayang, susun, banding = false;
   nir_tex_src s[8];
   nir_texop t = nir_texop_tex;
   unsigned n = 0;

   get_texture_info(sview < ARRAY_SIZE(c->sview_target) && c->sview_target[sview] ? c->sview_target[sview] - 1 : TGSI_TEXTURE_2D, &dim, &bayang, &susun);
   const unsigned nt = glsl_get_sampler_dim_coordinate_components(dim);

   s[n++] = nir_tex_src_for_ssa(nir_tex_src_coord, nir_trim_vector(b, src[0], nt + susun));
   switch (op) {
   case TGSI_OPCODE_SAMPLE_B:
      t = nir_texop_txb;
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_bias, ttn_channel(b, src[3], X));
      break;
   case TGSI_OPCODE_SAMPLE_C_LZ:
      t = nir_texop_txl;
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_lod, nir_imm_float(b, 0));
      banding = true;
      break;
   case TGSI_OPCODE_SAMPLE_C:
      banding = true;
      break;
   case TGSI_OPCODE_SAMPLE_L:
      t = nir_texop_txl;
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_lod, ttn_channel(b, src[3], X));
      break;
   case TGSI_OPCODE_SAMPLE_D:
      t = nir_texop_txd;
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_ddx, nir_trim_vector(b, src[3], nt));
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_ddy, nir_trim_vector(b, src[4], nt));
      break;
   case TGSI_OPCODE_SAMPLE_I:
      t = dim == GLSL_SAMPLER_DIM_MS ? nir_texop_txf_ms : nir_texop_txf;
      if (dim == GLSL_SAMPLER_DIM_MS)
         s[n++] = nir_tex_src_for_ssa(nir_tex_src_ms_index, nir_imm_int(b, 0));
      else if (dim != GLSL_SAMPLER_DIM_BUF)
         s[n++] = nir_tex_src_for_ssa(nir_tex_src_lod, ttn_channel(b, src[0], W));
      break;
   }
   /* Direct3D 10.1 */
   switch (op) {
   case TGSI_OPCODE_SAMPLE_I_MS:
      t = nir_texop_txf_ms;
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_ms_index, ttn_channel(b, src[2], X));
      break;
   case TGSI_OPCODE_GATHER4:
      t = nir_texop_tg4;
      break;
   case TGSI_OPCODE_LOD:
      t = nir_texop_lod;
      s[0] = nir_tex_src_for_ssa(nir_tex_src_coord, nir_trim_vector(b, src[0], nt));      /* nomor lapisan tidak ikut */
      break;
   }
   if (banding)
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_comparator, ttn_channel(b, src[3], X));

   if (inst->Texture.NumOffsets) {
      struct tgsi_texture_offset *o = &inst->TexOffsets[0];
      nir_alu_src a;
      memset(&a, 0, sizeof(a));
      a.src = ttn_src_for_file_and_index(c, o->File, o->Index, NULL, NULL, NULL, true);
      a.swizzle[0] = o->SwizzleX;
      a.swizzle[1] = o->SwizzleY;
      a.swizzle[2] = o->SwizzleZ;
      s[n++] = nir_tex_src_for_ssa(nir_tex_src_offset, nir_mov_alu(b, a, nt));
   }

   nir_tex_instr *x = nir_tex_instr_create(b->shader, n);
   x->op = t;
   x->sampler_dim = dim;
   x->is_array = susun && t != nir_texop_lod;
   x->is_shadow = x->is_new_style_shadow = banding;
   x->coord_components = nt + x->is_array;
   x->texture_index = sview;
   x->sampler_index = samp;
   x->dest_type = sview < c->num_samp_types ? c->samp_types[sview] : nir_type_float32;
   for (unsigned i = 0; i < n; i++)
      x->src[i] = s[i];
   nir_def_init(&x->instr, &x->def, nir_tex_instr_dest_size(x), 32);
   nir_builder_instr_insert(b, &x->instr);
   c->num_samplers = MAX2(c->num_samplers, MAX2(sview, samp) + 1);

   /* urutan warna yang ditulis di belakang nama teksturnya berlaku untuk hasilnya */
   const struct tgsi_src_register *r = &inst->Src[1].Register;
   nir_def *h = banding ? nir_replicate(b, &x->def, 4) : nir_pad_vector_imm_int(b, &x->def, 0, 4);
   return nir_swizzle(b, h, (unsigned[4]){r->SwizzleX, r->SwizzleY, r->SwizzleZ, r->SwizzleW}, 4);
}

static nir_def *
ttn_sampleinfo(struct ttn_compile *c)      /* banyaknya sampel gambar MSAA */
{
   nir_builder *b = &c->build;
   const unsigned sview = c->token->FullInstruction.Src[1].Register.Index;
   enum glsl_sampler_dim dim;
   bool bayang, susun;

   get_texture_info(sview < ARRAY_SIZE(c->sview_target) && c->sview_target[sview] ? c->sview_target[sview] - 1 : TGSI_TEXTURE_2D, &dim, &bayang, &susun);
   if (dim != GLSL_SAMPLER_DIM_MS)
      return nir_imm_ivec4(b, 1, 0, 0, 0);
   nir_tex_instr *x = nir_tex_instr_create(b->shader, 0);
   x->op = nir_texop_texture_samples;
   x->dest_type = nir_type_uint32;
   x->sampler_dim = dim;
   x->is_array = susun;
   x->texture_index = x->sampler_index = sview;
   nir_def_init(&x->instr, &x->def, nir_tex_instr_dest_size(x), 32);
   nir_builder_instr_insert(b, &x->instr);
   c->num_samplers = MAX2(c->num_samplers, sview + 1);
   return nir_pad_vector_imm_int(b, &x->def, 0, 4);
}

static nir_def *
ttn_sviewinfo(struct ttn_compile *c, nir_def **src)
{
   nir_builder *b = &c->build;
   const unsigned sview = c->token->FullInstruction.Src[1].Register.Index;
   enum glsl_sampler_dim dim;
   bool bayang, susun;
   nir_def *h[2] = {0};

   get_texture_info(sview < ARRAY_SIZE(c->sview_target) && c->sview_target[sview] ? c->sview_target[sview] - 1 : TGSI_TEXTURE_2D, &dim, &bayang, &susun);
   const bool tingkat = dim != GLSL_SAMPLER_DIM_BUF && dim != GLSL_SAMPLER_DIM_MS && dim != GLSL_SAMPLER_DIM_RECT;
   for (unsigned i = 0; i < (tingkat ? 2 : 1); i++) {      /* ukuran, lalu jumlah tingkat */
      nir_tex_instr *x = nir_tex_instr_create(b->shader, !i && tingkat);
      x->op = i ? nir_texop_query_levels : nir_texop_txs;
      x->dest_type = nir_type_uint32;
      x->sampler_dim = dim;
      x->is_array = susun;
      x->texture_index = x->sampler_index = sview;
      if (!i && tingkat)
         x->src[0] = nir_tex_src_for_ssa(nir_tex_src_lod, ttn_channel(b, src[0], X));
      nir_def_init(&x->instr, &x->def, nir_tex_instr_dest_size(x), 32);
      nir_builder_instr_insert(b, &x->instr);
      h[i] = &x->def;
   }
   c->num_samplers = MAX2(c->num_samplers, sview + 1);
   return nir_vector_insert_imm(b, nir_pad_vector_imm_int(b, h[0], 0, 4), tingkat ? h[1] : nir_imm_int(b, 1), 3);
}

/* ---- switch: satu putaran loop; tiap kelompok CASE menjadi satu if, BRK keluar dari loop itu ---- */
static void
ttn_hitung_switch(struct ttn_compile *c, const void *tokens)      /* DEFAULT bisa berada di tengah, jadi semua nilai CASE dicatat lebih dulu */
{
   struct tgsi_parse_context p;
   unsigned tumpuk[TTN_SWITCH_DALAM], d = 0;

   if (tgsi_parse_init(&p, tokens) != TGSI_PARSE_OK)
      return;
   while (!tgsi_parse_end_of_tokens(&p)) {
      tgsi_parse_token(&p);
      if (p.FullToken.Token.Type != TGSI_TOKEN_TYPE_INSTRUCTION)
         continue;
      const struct tgsi_full_instruction *i = &p.FullToken.FullInstruction;
      if (i->Instruction.Opcode == TGSI_OPCODE_SWITCH) {
         if (d < TTN_SWITCH_DALAM)
            tumpuk[d] = c->n_switch;
         d++;
         c->n_switch++;
      } else if (i->Instruction.Opcode == TGSI_OPCODE_ENDSWITCH) {
         d -= d > 0;
      } else if (i->Instruction.Opcode == TGSI_OPCODE_CASE && d && d <= TTN_SWITCH_DALAM && tumpuk[d - 1] < TTN_SWITCH_N) {
         struct ttn_switch_info *s = &c->info_switch[tumpuk[d - 1]];
         if (s->n < TTN_KASUS_N) {
            s->kasus[s->n].index = i->Src[0].Register.Index;
            s->kasus[s->n].swz = i->Src[0].Register.SwizzleX;
            s->kasus[s->n].imm = i->Src[0].Register.File == TGSI_FILE_IMMEDIATE;
         }
         s->n++;
      }
   }
   tgsi_parse_free(&p);
   c->n_switch = 0;
}

static void
ttn_buka_kasus(struct ttn_compile *c)      /* perintah pertama sesudah CASE: badan kasusnya dimulai */
{
   nir_builder *b = &c->build;
   struct ttn_switch *s = &c->sw[c->d_switch - 1];
   nir_def *syarat = nir_ior(b, nir_load_var(b, s->masuk), s->tunggu);
   s->tunggu = NULL;
   nir_push_if(b, syarat);
   nir_store_var(b, s->masuk, nir_imm_true(b), 1);
   s->dalam_if = true;
}

static bool
ttn_kendali(struct ttn_compile *c, unsigned op)      /* true: sudah ditangani di sini */
{
   nir_builder *b = &c->build;
   struct tgsi_full_instruction *inst = &c->token->FullInstruction;
   struct ttn_switch *s = c->d_switch ? &c->sw[c->d_switch - 1] : NULL;

   if (c->selesai && op != TGSI_OPCODE_END)      /* sesudah RET di tingkat teratas tidak ada yang dijalankan */
      return true;
   if (s && s->tunggu && op != TGSI_OPCODE_CASE && op != TGSI_OPCODE_DEFAULT && op != TGSI_OPCODE_ENDSWITCH)
      ttn_buka_kasus(c);

   switch (op) {
   case TGSI_OPCODE_IF:
   case TGSI_OPCODE_UIF:
      c->dalam++;
      return false;
   case TGSI_OPCODE_ENDIF:
      c->dalam--;
      return false;
   case TGSI_OPCODE_BGNLOOP:
      c->dalam++;
      if (c->d_putar < ARRAY_SIZE(c->putar))
         c->putar[c->d_putar] = 'L';
      c->d_putar++;
      return false;
   case TGSI_OPCODE_ENDLOOP:
      c->dalam--;
      c->d_putar--;
      return false;
   case TGSI_OPCODE_CONT:
      if (c->d_putar && c->putar[c->d_putar - 1] == 'S') {      /* lanjut dari dalam switch: keluar dulu dari switch-nya */
         s->lanjut_dipakai = true;
         nir_store_var(b, s->lanjut, nir_imm_true(b), 1);
         nir_jump(b, nir_jump_break);
         return true;
      }
      return false;
   case TGSI_OPCODE_RET:
      if (c->dalam == 0) {
         c->selesai = true;
      } else {
         c->ada_ret = true;
         nir_jump(b, nir_jump_return);
      }
      return true;
   case TGSI_OPCODE_SWITCH:
      if (c->d_switch == TTN_SWITCH_DALAM) {
         c->gagal = true;
         return true;
      }
      s = &c->sw[c->d_switch++];
      memset(s, 0, sizeof(*s));
      s->sel = nir_channel(b, ttn_get_src(c, &inst->Src[0], 0), 0);
      s->masuk = nir_local_variable_create(b->impl, glsl_bool_type(), "masuk");
      s->lanjut = nir_local_variable_create(b->impl, glsl_bool_type(), "lanjut");
      s->info = c->n_switch < TTN_SWITCH_N ? &c->info_switch[c->n_switch] : NULL;
      c->n_switch++;
      nir_store_var(b, s->masuk, nir_imm_false(b), 1);
      nir_store_var(b, s->lanjut, nir_imm_false(b), 1);
      nir_push_loop(b);
      if (c->d_putar < ARRAY_SIZE(c->putar))
         c->putar[c->d_putar] = 'S';
      c->d_putar++;
      c->dalam++;
      return true;
   case TGSI_OPCODE_CASE:
   case TGSI_OPCODE_DEFAULT: {
      if (!s)
         return true;
      if (s->dalam_if)
         nir_pop_if(b, NULL);
      s->dalam_if = false;
      nir_def *cocok;
      if (op == TGSI_OPCODE_CASE) {
         cocok = nir_ieq(b, s->sel, nir_channel(b, ttn_get_src(c, &inst->Src[0], 0), 0));
      } else {
         cocok = nir_imm_true(b);
         for (unsigned i = 0; s->info && i < MIN2(s->info->n, TTN_KASUS_N); i++)
            if (s->info->kasus[i].imm)
               cocok = nir_iand(b, cocok, nir_ine(b, s->sel, nir_channel(b, c->imm_defs[s->info->kasus[i].index], s->info->kasus[i].swz)));
      }
      s->tunggu = s->tunggu ? nir_ior(b, s->tunggu, cocok) : cocok;
      return true;
   }
   case TGSI_OPCODE_ENDSWITCH:
      if (!s)
         return true;
      if (s->dalam_if)
         nir_pop_if(b, NULL);
      nir_jump(b, nir_jump_break);
      nir_pop_loop(b, NULL);
      c->dalam--;
      c->d_putar--;
      c->d_switch--;
      if (s->lanjut_dipakai) {
         nir_push_if(b, nir_load_var(b, s->lanjut));
         if (c->d_putar && c->putar[c->d_putar - 1] == 'S') {
            struct ttn_switch *luar = &c->sw[c->d_switch - 1];
            luar->lanjut_dipakai = true;
            nir_store_var(b, luar->lanjut, nir_imm_true(b), 1);
            nir_jump(b, nir_jump_break);
         } else {
            nir_jump(b, nir_jump_continue);
         }
         nir_pop_if(b, NULL);
      }
      return true;
   case TGSI_OPCODE_CAL:
   case TGSI_OPCODE_BGNSUB:
   case TGSI_OPCODE_ENDSUB:
   case TGSI_OPCODE_EMIT:
   case TGSI_OPCODE_ENDPRIM:      /* tidak didukung GPU ini atau penerjemahnya; shader-nya tetap jadi, hanya bagian itu yang hilang */
      if (!c->gagal)
         fprintf(stderr, "tgsi_to_nir: %s dilewati\n", tgsi_get_opcode_name(op));
      c->gagal = true;
      return true;
   default:
      return false;
   }
}
