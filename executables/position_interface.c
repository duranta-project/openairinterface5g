/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include <math.h>
#include "position_interface.h"
#include "executables/nr-uesoftmodem.h"
#include "common/config/config_userapi.h"

bool get_position_coordinates(int Mod_id, position_t *position, ue_motion_t *motion)
{
  AssertFatal(Mod_id < NB_UE_INST, "Mod_id must be less than NB_UE_INST. Mod_id:%d NB_UE_INST:%d", Mod_id, NB_UE_INST);
  char sectionName[64];
  snprintf(sectionName, sizeof(sectionName), "position%d", Mod_id);
  int circular = 0;
  paramdef_t position_params[] = POSITION_CONFIG_PARAMS_DEF;
  if (config_get(config_get_if(), position_params, sizeofArray(position_params), sectionName) < 0) {
    LOG_E(PHY, "Cannot read %s\n", sectionName);
    return false;
  }

  const position_t v = motion->velocity;
  const position_t p = *position;
  const double radius = sqrt(p.X * p.X + p.Y * p.Y + p.Z * p.Z);
  const double speed = sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
  if (!isfinite(radius) || !(speed < SPEED_OF_LIGHT) || (speed > 0 && radius == 0) || !isfinite(motion->time)) {
    LOG_E(PHY, "Invalid UE position, velocity or reference time in %s\n", sectionName);
    return false;
  }
  if (circular) {
    const double dot = p.X * v.X + p.Y * v.Y + p.Z * v.Z;
    if (speed == 0 || fabs(dot) > 1e-5 * radius * speed) {
      LOG_E(PHY, "Circular motion requires a nonzero tangential velocity in %s\n", sectionName);
      return false;
    }
    motion->omega = speed / radius;
  }
  return true;
}
