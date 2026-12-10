/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef _NR_PDCP_UE_MANAGER_H_
#define _NR_PDCP_UE_MANAGER_H_

#include <pthread.h>
#include <stdbool.h>
#include "nr_pdcp_entity.h"
#include "common/platform_constants.h"
#include "common/platform_types.h"

typedef void nr_pdcp_ue_manager_t;

typedef struct nr_pdcp_ue_t {
  ue_id_t ue_id;
  nr_pdcp_entity_t *srb[3];
  nr_pdcp_entity_t *drb[MAX_DRBS_PER_UE];
  /* held while the UE's entities are used; recursive, as PDCP calls back
   * into itself through the upper layers */
  pthread_mutex_t lock;
  int refs; /* holders of a pointer to the UE, under the manager lock */
  bool removed; /* out of the manager's list, freed by the last holder */
} nr_pdcp_ue_t;

/***********************************************************************/
/* manager functions                                                   */
/***********************************************************************/

nr_pdcp_ue_manager_t *new_nr_pdcp_ue_manager(int enb_flag);

int nr_pdcp_manager_get_enb_flag(nr_pdcp_ue_manager_t *m);

void nr_pdcp_manager_lock(nr_pdcp_ue_manager_t *m);
void nr_pdcp_manager_unlock(nr_pdcp_ue_manager_t *m);

nr_pdcp_ue_t *nr_pdcp_manager_get_ue(nr_pdcp_ue_manager_t *m, ue_id_t UEid);
void nr_pdcp_manager_remove_ue(nr_pdcp_ue_manager_t *m, ue_id_t UEid);

/* the UE (created if absent) with its lock held, without the manager lock:
 * UEs are used in parallel. Release with nr_pdcp_manager_put_ue(). Never
 * call with the manager lock held. */
nr_pdcp_ue_t *nr_pdcp_manager_get_ue_locked(nr_pdcp_ue_manager_t *m, ue_id_t UEid);
void nr_pdcp_manager_put_ue(nr_pdcp_ue_manager_t *m, nr_pdcp_ue_t *ue);
/* all UEs of the manager into *ues (grown with realloc, *cap entries), each
 * held as by nr_pdcp_manager_get_ue_locked() but not locked; release each
 * with nr_pdcp_manager_release_ue(). Returns the number of UEs. */
int nr_pdcp_manager_hold_ues(nr_pdcp_ue_manager_t *m, nr_pdcp_ue_t ***ues, int *cap);
void nr_pdcp_manager_release_ue(nr_pdcp_ue_manager_t *m, nr_pdcp_ue_t *ue);

nr_pdcp_ue_t **nr_pdcp_manager_get_ue_list(nr_pdcp_ue_manager_t *_m);
int nr_pdcp_manager_get_ue_count(nr_pdcp_ue_manager_t *_m);

/***********************************************************************/
/* ue functions                                                        */
/***********************************************************************/

void nr_pdcp_ue_add_srb_pdcp_entity(nr_pdcp_ue_t *ue, int srb_id,
                                    nr_pdcp_entity_t *entity);
void nr_pdcp_ue_add_drb_pdcp_entity(nr_pdcp_ue_t *ue, int drb_id,
                                    nr_pdcp_entity_t *entity);

/***********************************************************************/
/* hacks                                                               */
/***********************************************************************/

/* returns 0 if no UE, 1 otherwise */
bool nr_pdcp_get_first_ue_id(nr_pdcp_ue_manager_t *m, ue_id_t *ret);

#endif /* _NR_PDCP_UE_MANAGER_H_ */
