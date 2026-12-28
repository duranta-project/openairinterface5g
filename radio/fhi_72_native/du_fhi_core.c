/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "du_fhi_core.h"
#include <string.h>
#include "common/utils/LOG/log.h"
#include "common/utils/nr/nr_common.h"


uint64_t du_fhi_absolute_slot_number(uint64_t hyper_frame, int frame, int slot, int slots_per_frame)
{
  return (hyper_frame * 1024ULL + (uint64_t)frame) * (uint64_t)slots_per_frame + (uint64_t)slot;
}

bool du_fhi_is_dl_symbol(const du_fh_config_t *cfg, int slot, int symbol)
{
  if (cfg->fdd_mode)
    return true;
  const fh_tdd_pattern_t *tdd = &cfg->tdd_pattern;
  int period_len = tdd->tdd_pattern_length_slots > 0 ? tdd->tdd_pattern_length_slots : 1;
  int slot_in_period = slot % period_len;
  if (slot_in_period < (int)tdd->num_dl_slots)
    return true;
  if (slot_in_period == (int)tdd->num_dl_slots)
    return symbol < (int)tdd->num_dl_symbols;
  return false;
}

bool du_fhi_is_ul_symbol(const du_fh_config_t *cfg, int slot, int symbol)
{
  if (cfg->fdd_mode)
    return true;
  const fh_tdd_pattern_t *tdd = &cfg->tdd_pattern;
  int period_len = tdd->tdd_pattern_length_slots > 0 ? tdd->tdd_pattern_length_slots : 1;
  int slot_in_period = slot % period_len;
  // The UL slots end the period, with the UL symbols just before them
  int first_ul_slot = period_len - (int)tdd->num_ul_slots;
  if (slot_in_period >= first_ul_slot)
    return true;
  if (slot_in_period == first_ul_slot - 1)
    return symbol >= (NR_SYMBOLS_PER_SLOT - (int)tdd->num_ul_symbols);
  return false;
}

int du_fhi_cplane_symbols(du_fhi_state_t *st, bool (*is_symbol)(const du_fh_config_t *, int, int), int slot, int symbol)
{
  if (!is_symbol(&st->cfg, slot, symbol))
    return 0;
  if (st->cfg.cplane_per_symbol)
    return 1;
  const uint16_t beam = du_fhi_beam(st, slot, symbol);
  int end = symbol + 1;
  while (end < NR_SYMBOLS_PER_SLOT && is_symbol(&st->cfg, slot, end) && du_fhi_beam(st, slot, end) == beam)
    end++;
  return end - symbol;
}

// The anchor may be a slot or two away from the caller's frame; near the 1023->0 wrap, move
// hyper_frame to the caller's side of it.
int du_fhi_hyper_frame_wrap_adjustment(uint32_t anchor_frame, int caller_frame)
{
  int diff = (int)anchor_frame - caller_frame;
  if (diff > 512)
    return 1;
  if (diff < -512)
    return -1;
  return 0;
}

uint64_t du_fhi_query_hyper_frame(void *du_fh_handle, int frame)
{
  uint64_t hyper_frame;
  uint32_t anchor_frame, anchor_slot;
  struct timespec ts;
  du_fh_get_utc_anchor_point(du_fh_handle, &hyper_frame, &anchor_frame, &anchor_slot, &ts);
  return hyper_frame + du_fhi_hyper_frame_wrap_adjustment(anchor_frame, frame);
}

uint64_t du_fhi_advance_ul_schedule_lookahead(du_fhi_state_t *st, uint64_t absolute_slot, int nb_rx, uint64_t *first_slot)
{
  int slots_per_frame = 10 << st->cfg.numerology;
  uint64_t target = absolute_slot + st->ul_lookahead_slots;

  // Already covered (the same slot again, or an earlier one): nothing to schedule
  if (st->have_scheduled && target <= st->last_scheduled_absolute_slot) {
    *first_slot = st->last_scheduled_absolute_slot + 1;
    return st->last_scheduled_absolute_slot;
  }
  uint64_t start = st->have_scheduled ? st->last_scheduled_absolute_slot + 1 : target;
  // After a delay, slots up to the current one are over: their grants could only be late
  if (start <= absolute_slot)
    start = absolute_slot + 1;
  *first_slot = start;

  du_tx_dl_section_t section = {.beam_id = 0, .start_prb = 0, .num_prb = st->cfg.num_prbs, .section_id = 0};

  for (uint64_t abs_slot = start; abs_slot <= target; abs_slot++) {
    int t_slot = (int)(abs_slot % (uint64_t)slots_per_frame);
    for (int symbol = 0, num_symbols; symbol < NR_SYMBOLS_PER_SLOT; symbol += num_symbols > 0 ? num_symbols : 1) {
      num_symbols = du_fhi_cplane_symbols(st, du_fhi_is_ul_symbol, t_slot, symbol);
      if (num_symbols == 0)
        continue;
      section.beam_id = du_fhi_beam(st, t_slot, symbol);
      for (int ant = 0; ant < nb_rx; ant++)
        du_fh_schedule_ul(st->du_fh_handle, abs_slot * NR_SYMBOLS_PER_SLOT + symbol, num_symbols, ant, &section, 1);
    }
  }

  st->last_scheduled_absolute_slot = target;
  st->have_scheduled = true;
  return target;
}

int du_fhi_count_ul_symbols_in_slot(const du_fh_config_t *cfg, int slot)
{
  int count = 0;
  for (int symbol = 0; symbol < NR_SYMBOLS_PER_SLOT; symbol++)
    if (du_fhi_is_ul_symbol(cfg, slot, symbol))
      count++;
  return count;
}

static bool slot_is_all(const symbol_direction_t *dirs, symbol_direction_t dir)
{
  for (int sym = 0; sym < NR_SYMBOLS_PER_SLOT; sym++)
    if (dirs[sym] != dir)
      return false;
  return true;
}

bool du_fhi_derive_tdd_pattern(int period_slots, const symbol_direction_t dirs[][NR_SYMBOLS_PER_SLOT], fh_tdd_pattern_t *tdd)
{
  memset(tdd, 0, sizeof(*tdd));
  tdd->tdd_pattern_length_slots = period_slots;
  while (tdd->num_dl_slots < period_slots && slot_is_all(dirs[tdd->num_dl_slots], SYMBOL_DIR_DL))
    tdd->num_dl_slots++;
  while (tdd->num_dl_slots + tdd->num_ul_slots < period_slots
         && slot_is_all(dirs[period_slots - 1 - tdd->num_ul_slots], SYMBOL_DIR_UL))
    tdd->num_ul_slots++;
  if (tdd->num_dl_slots + tdd->num_ul_slots < period_slots) {
    const symbol_direction_t *first = dirs[tdd->num_dl_slots];
    while (tdd->num_dl_symbols < NR_SYMBOLS_PER_SLOT && first[tdd->num_dl_symbols] == SYMBOL_DIR_DL)
      tdd->num_dl_symbols++;
    const symbol_direction_t *last = dirs[period_slots - 1 - tdd->num_ul_slots];
    while (tdd->num_ul_symbols < NR_SYMBOLS_PER_SLOT && last[NR_SYMBOLS_PER_SLOT - 1 - tdd->num_ul_symbols] == SYMBOL_DIR_UL)
      tdd->num_ul_symbols++;
  }

  du_fh_config_t cfg = {.fdd_mode = false, .tdd_pattern = *tdd};
  for (int slot = 0; slot < period_slots; slot++) {
    for (int sym = 0; sym < NR_SYMBOLS_PER_SLOT; sym++) {
      if (du_fhi_is_dl_symbol(&cfg, slot, sym) != (dirs[slot][sym] == SYMBOL_DIR_DL)
          || du_fhi_is_ul_symbol(&cfg, slot, sym) != (dirs[slot][sym] == SYMBOL_DIR_UL))
        return false;
    }
  }
  return true;
}

const char *du_fhi_compression_error(fh_comp_method_t comp_type, unsigned int iq_width, bool iq_width_set, bool comp_hdr_type_set)
{
  if (comp_type == FH_COMP_NONE)
    return iq_width == 16 ? NULL : "an iq_width other than 16 needs a comp_type";
  if (!iq_width_set || iq_width < 1 || iq_width > 16)
    return "comp_type needs an iq_width of 1 to 16";
  if (!comp_hdr_type_set)
    return "comp_type needs comp_hdr_type, \"static\" or \"dynamic\", as the O-RU is configured";
  return NULL;
}
